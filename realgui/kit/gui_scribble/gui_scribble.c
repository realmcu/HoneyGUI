/*
 * Copyright (c) 2026, Realtek Semiconductor Corporation
 *
 * SPDX-License-Identifier: MIT
 */

/*============================================================================*
 *                        Header Files
 *============================================================================*/
#include <string.h>
#include <math.h>
#include "gui_scribble.h"
#include "gui_api.h"
#include "gui_fb.h"
#include "tp_algo.h"
#include "draw_img.h"

/*============================================================================*
 *                           Constants
 *============================================================================*/
#define SCRIBBLE_PITCH_MIN          4
#define SCRIBBLE_PITCH_MAX          32
#define SCRIBBLE_POINT_CAP          2048
#define SCRIBBLE_LEVEL_FLOOR        16      /* Levels below this stay dark. */
#define SCRIBBLE_DEFAULT_IDLE_MS    1200
#define SCRIBBLE_DEFAULT_FADE_MS    400

/*============================================================================*
 *                           Private Functions
 *============================================================================*/

static uint8_t *scribble_pixels(uint8_t *img_buf)
{
    return img_buf + sizeof(gui_rgb_data_head_t);
}

static uint8_t *scribble_alloc_a8(int16_t w, int16_t h)
{
    size_t size = sizeof(gui_rgb_data_head_t) + (size_t)w * (size_t)h;
    uint8_t *buf = gui_lower_malloc(size);
    GUI_ASSERT(buf != NULL);
    memset(buf, 0, size);

    gui_rgb_data_head_t *head = (gui_rgb_data_head_t *)buf;
    head->type = A8;
    head->w = w;
    head->h = h;
    return buf;
}

/* Anti-aliased disc coverage with a one-pixel ramp; radius and distance in 1/16 px. */
static uint8_t scribble_coverage(uint32_t r16, uint32_t d16)
{
    if (d16 + 8 <= r16)
    {
        return 255;
    }
    if (d16 >= r16 + 8)
    {
        return 0;
    }
    return (uint8_t)((r16 + 8 - d16) * 255 / 16);
}

static uint8_t *scribble_cell_origin(gui_scribble_t *s, uint8_t *img_buf, uint16_t cx, uint16_t cy)
{
    uint32_t w = (uint32_t)GUI_BASE(s)->w;
    uint32_t px = (uint32_t)s->origin_x + (uint32_t)cx * s->pitch;
    uint32_t py = (uint32_t)s->origin_y + (uint32_t)cy * s->pitch;
    return scribble_pixels(img_buf) + py * w + px;
}

static void scribble_render_cell(gui_scribble_t *s, uint8_t *img_buf, uint16_t cx, uint16_t cy,
                                 uint32_t r16, uint8_t intensity)
{
    uint32_t w = (uint32_t)GUI_BASE(s)->w;
    uint32_t pitch = s->pitch;
    uint8_t *row = scribble_cell_origin(s, img_buf, cx, cy);
    const uint16_t *dist = s->dist16;

    for (uint32_t py = 0; py < pitch; py++)
    {
        for (uint32_t px = 0; px < pitch; px++)
        {
            uint32_t cov = scribble_coverage(r16, *dist++);
            row[px] = (uint8_t)(cov * intensity / 255);
        }
        row += w;
    }
}

static void scribble_render_ink_cell(gui_scribble_t *s, uint16_t cx, uint16_t cy)
{
    uint8_t level = s->level[(uint32_t)cy * s->cols + cx];
    uint32_t r16 = s->ink_r_min16 +
                   (uint32_t)(s->ink_r_max16 - s->ink_r_min16) * level / 255;
    scribble_render_cell(s, s->ink_buf, cx, cy, r16, level);
}

static void scribble_build_tables(gui_scribble_t *s)
{
    uint32_t pitch = s->pitch;
    float center = (float)pitch * 0.5f;

    s->dist16 = gui_lower_malloc(pitch * pitch * sizeof(uint16_t));
    GUI_ASSERT(s->dist16 != NULL);
    for (uint32_t py = 0; py < pitch; py++)
    {
        for (uint32_t px = 0; px < pitch; px++)
        {
            float dx = (float)px + 0.5f - center;
            float dy = (float)py + 0.5f - center;
            s->dist16[py * pitch + px] = (uint16_t)(sqrtf(dx * dx + dy * dy) * 16.0f + 0.5f);
        }
    }

    s->grid_r16 = (uint16_t)(pitch * 16 * 16 / 100);       /* 0.16 * pitch */
    s->ink_r_min16 = (uint16_t)(pitch * 16 * 20 / 100);    /* 0.20 * pitch */
    s->ink_r_max16 = (uint16_t)(pitch * 16 * 44 / 100);    /* 0.44 * pitch */
}

static void scribble_render_grid(gui_scribble_t *s)
{
    for (uint16_t cy = 0; cy < s->rows; cy++)
    {
        for (uint16_t cx = 0; cx < s->cols; cx++)
        {
            scribble_render_cell(s, s->grid_buf, cx, cy, s->grid_r16, 255);
        }
    }
}

static void scribble_mark_dirty(gui_scribble_t *s, uint16_t cx, uint16_t cy)
{
    if (!s->dirty)
    {
        s->dirty = true;
        s->dirty_x1 = cx;
        s->dirty_x2 = cx;
        s->dirty_y1 = cy;
        s->dirty_y2 = cy;
        return;
    }
    s->dirty_x1 = _UI_MIN(s->dirty_x1, cx);
    s->dirty_x2 = _UI_MAX(s->dirty_x2, cx);
    s->dirty_y1 = _UI_MIN(s->dirty_y1, cy);
    s->dirty_y2 = _UI_MAX(s->dirty_y2, cy);
}

static int32_t scribble_clamp(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* Raise the cells around (x, y) towards a quadratic falloff of the brush. */
static void scribble_stamp(gui_scribble_t *s, int32_t x, int32_t y)
{
    int32_t pitch = s->pitch;
    int32_t radius = s->brush_radius;
    int32_t cx1 = scribble_clamp((x - radius - s->origin_x) / pitch, 0, s->cols - 1);
    int32_t cx2 = scribble_clamp((x + radius - s->origin_x) / pitch, 0, s->cols - 1);
    int32_t cy1 = scribble_clamp((y - radius - s->origin_y) / pitch, 0, s->rows - 1);
    int32_t cy2 = scribble_clamp((y + radius - s->origin_y) / pitch, 0, s->rows - 1);

    /* Doubled coordinates keep cell and pixel centers integral. */
    int32_t r2 = 4 * radius * radius;
    int32_t px2 = 2 * x + 1;
    int32_t py2 = 2 * y + 1;

    for (int32_t cy = cy1; cy <= cy2; cy++)
    {
        int32_t dy = 2 * s->origin_y + (2 * cy + 1) * pitch - py2;
        for (int32_t cx = cx1; cx <= cx2; cx++)
        {
            int32_t dx = 2 * s->origin_x + (2 * cx + 1) * pitch - px2;
            int32_t d2 = dx * dx + dy * dy;
            if (d2 >= r2)
            {
                continue;
            }
            int32_t t = 255 - d2 * 255 / r2;
            int32_t value = t * t / 255;
            if (value < SCRIBBLE_LEVEL_FLOOR)
            {
                continue;
            }
            uint8_t *level = &s->level[cy * s->cols + cx];
            if (value > *level)
            {
                *level = (uint8_t)value;
                scribble_mark_dirty(s, (uint16_t)cx, (uint16_t)cy);
            }
        }
    }
}

static void scribble_stamp_segment(gui_scribble_t *s, int32_t x0, int32_t y0, int32_t x1,
                                   int32_t y1)
{
    int32_t dx = x1 - x0;
    int32_t dy = y1 - y0;
    int32_t len = _UI_MAX(dx < 0 ? -dx : dx, dy < 0 ? -dy : dy);
    int32_t step = _UI_MAX(s->pitch / 2, 1);
    int32_t n = len / step + 1;

    for (int32_t i = 1; i <= n; i++)
    {
        scribble_stamp(s, x0 + dx * i / n, y0 + dy * i / n);
    }
}

static void scribble_record(gui_scribble_t *s, int16_t x, int16_t y)
{
    if (s->point_count >= s->point_cap)
    {
        return;
    }
    gui_scribble_point_t *p = &s->points[s->point_count++];
    p->x = x;
    p->y = y;
    p->stroke = s->stroke_count;
    p->reserved = 0;
    p->t_ms = gui_ms_get();
}

static void scribble_flush_dirty(gui_scribble_t *s)
{
    if (!s->dirty)
    {
        return;
    }
    for (uint16_t cy = s->dirty_y1; cy <= s->dirty_y2; cy++)
    {
        for (uint16_t cx = s->dirty_x1; cx <= s->dirty_x2; cx++)
        {
            scribble_render_ink_cell(s, cx, cy);
        }
    }
    s->dirty = false;
    gui_fb_change();
}

static void scribble_reset_ink(gui_scribble_t *s)
{
    memset(s->level, 0, (size_t)s->cols * s->rows);
    memset(scribble_pixels(s->ink_buf), 0, (size_t)GUI_BASE(s)->w * GUI_BASE(s)->h);
    s->point_count = 0;
    s->stroke_count = 0;
    s->dirty = false;
    s->state = GUI_SCRIBBLE_IDLE;
    gui_img_set_opacity(s->ink_img, UINT8_MAX);
    gui_obj_hidden(GUI_BASE(s->ink_img), true);
    gui_fb_change();
}

static void scribble_begin_stroke(gui_scribble_t *s, int16_t x, int16_t y)
{
    if (s->state == GUI_SCRIBBLE_FADING)
    {
        scribble_reset_ink(s);
    }
    gui_obj_hidden(GUI_BASE(s->ink_img), false);
    s->state = GUI_SCRIBBLE_DRAWING;
    s->last_x = x;
    s->last_y = y;
    scribble_record(s, x, y);
    scribble_stamp(s, x, y);
}

static void scribble_extend_stroke(gui_scribble_t *s, int16_t x, int16_t y)
{
    if (x == s->last_x && y == s->last_y)
    {
        return;
    }
    scribble_stamp_segment(s, s->last_x, s->last_y, x, y);
    s->last_x = x;
    s->last_y = y;
    scribble_record(s, x, y);
}

static void scribble_handle_touch(gui_scribble_t *s)
{
    gui_obj_t *obj = GUI_BASE(s);
    touch_info_t *tp = tp_get_info();
    int abs_x = 0;
    int abs_y = 0;

    gui_obj_absolute_xy(obj, &abs_x, &abs_y);
    int32_t lx = (int32_t)tp->x + tp->deltaX - abs_x;
    int32_t ly = (int32_t)tp->y + tp->deltaY - abs_y;
    bool inside = lx >= 0 && ly >= 0 && lx < obj->w && ly < obj->h;
    int16_t cx = (int16_t)scribble_clamp(lx, 0, obj->w - 1);
    int16_t cy = (int16_t)scribble_clamp(ly, 0, obj->h - 1);

    if (tp->pressed)
    {
        /* A gesture that starts outside the pad (e.g. on a button) never draws. */
        if (inside)
        {
            scribble_begin_stroke(s, cx, cy);
        }
        return;
    }
    if (s->state != GUI_SCRIBBLE_DRAWING)
    {
        return;
    }
    if (tp->pressing)
    {
        scribble_extend_stroke(s, cx, cy);
    }
    else if (tp->released)
    {
        scribble_extend_stroke(s, cx, cy);
        s->stroke_count++;
        s->state = GUI_SCRIBBLE_WAITING;
        s->release_ms = gui_ms_get();
    }
}

static void scribble_handle_timing(gui_scribble_t *s)
{
    uint32_t now = gui_ms_get();

    if (s->state == GUI_SCRIBBLE_WAITING && s->commit_idle_ms != 0 &&
        now - s->release_ms >= s->commit_idle_ms)
    {
        if (s->commit_cb != NULL)
        {
            s->commit_cb(s, s->commit_user_data);
        }
        if (s->fade_ms == 0)
        {
            scribble_reset_ink(s);
            return;
        }
        s->state = GUI_SCRIBBLE_FADING;
        s->fade_start_ms = now;
    }

    if (s->state == GUI_SCRIBBLE_FADING)
    {
        uint32_t elapsed = now - s->fade_start_ms;
        if (elapsed >= s->fade_ms)
        {
            scribble_reset_ink(s);
            return;
        }
        gui_img_set_opacity(s->ink_img, (uint8_t)(255 - elapsed * 255 / s->fade_ms));
        gui_fb_change();
    }
}

static void scribble_prepare(gui_obj_t *obj)
{
    gui_scribble_t *s = (gui_scribble_t *)obj;

    if (obj->hidden)
    {
        return;
    }
    scribble_handle_touch(s);
    scribble_handle_timing(s);
    scribble_flush_dirty(s);
}

static void scribble_destroy(gui_obj_t *obj)
{
    gui_scribble_t *s = (gui_scribble_t *)obj;

    /* The child images only borrow these buffers and are freed with the tree. */
    gui_lower_free(s->grid_buf);
    gui_lower_free(s->ink_buf);
    gui_lower_free(s->level);
    gui_lower_free(s->dist16);
    gui_lower_free(s->points);
    s->grid_buf = NULL;
    s->ink_buf = NULL;
    s->level = NULL;
    s->dist16 = NULL;
    s->points = NULL;
}

static void scribble_cb(gui_obj_t *obj, T_OBJ_CB_TYPE cb_type)
{
    switch (cb_type)
    {
    case OBJ_PRE_PROCESS:
        scribble_prepare(obj);
        break;
    case OBJ_DESTROY:
        scribble_destroy(obj);
        break;
    default:
        break;
    }
}

static void scribble_ctor(gui_scribble_t *s, gui_obj_t *parent, const char *name,
                          int16_t x, int16_t y, int16_t w, int16_t h, uint8_t pitch)
{
    gui_obj_t *obj = GUI_BASE(s);

    gui_obj_ctor(obj, parent, name, x, y, w, h);
    obj->obj_cb = scribble_cb;
    obj->has_pre_process_cb = true;
    obj->has_destroy_cb = true;
    obj->type = GUI_VENDOR_TYPE;

    s->pitch = (uint8_t)scribble_clamp(pitch, SCRIBBLE_PITCH_MIN, SCRIBBLE_PITCH_MAX);
    s->cols = (uint16_t)(obj->w / s->pitch);
    s->rows = (uint16_t)(obj->h / s->pitch);
    GUI_ASSERT(s->cols > 0 && s->rows > 0);
    s->origin_x = (uint16_t)((obj->w - s->cols * s->pitch) / 2);
    s->origin_y = (uint16_t)((obj->h - s->rows * s->pitch) / 2);
    s->brush_radius = (uint8_t)_UI_MIN(255, s->pitch * 22 / 10);

    s->grid_buf = scribble_alloc_a8(obj->w, obj->h);
    s->ink_buf = scribble_alloc_a8(obj->w, obj->h);
    s->level = gui_lower_calloc((size_t)s->cols * s->rows, 1);
    GUI_ASSERT(s->level != NULL);
    s->point_cap = SCRIBBLE_POINT_CAP;
    s->points = gui_lower_malloc(sizeof(gui_scribble_point_t) * s->point_cap);
    GUI_ASSERT(s->points != NULL);

    scribble_build_tables(s);
    scribble_render_grid(s);

    s->commit_idle_ms = SCRIBBLE_DEFAULT_IDLE_MS;
    s->fade_ms = SCRIBBLE_DEFAULT_FADE_MS;
    s->state = GUI_SCRIBBLE_IDLE;
}

/*============================================================================*
 *                           Public Functions
 *============================================================================*/

gui_scribble_t *gui_scribble_create(void *parent, const char *name,
                                    int16_t x, int16_t y, int16_t w, int16_t h,
                                    uint8_t pitch)
{
    GUI_ASSERT(parent != NULL);
    GUI_ASSERT(w > 0 && h > 0);

    gui_scribble_t *s = gui_malloc(sizeof(gui_scribble_t));
    GUI_ASSERT(s != NULL);
    memset(s, 0, sizeof(gui_scribble_t));

    scribble_ctor(s, (gui_obj_t *)parent, name, x, y, w, h, pitch);

    gui_list_init(&(GET_BASE(s)->child_list));
    gui_list_insert_before(&(GET_BASE(s)->parent->child_list), &(GET_BASE(s)->brother_list));
    GET_BASE(s)->create_done = true;

    /* Children draw in creation order: grid first, ink on top. */
    s->grid_img = gui_img_create_from_mem(s, "scribble_grid", s->grid_buf, 0, 0, 0, 0);
    s->ink_img = gui_img_create_from_mem(s, "scribble_ink", s->ink_buf, 0, 0, 0, 0);
    gui_scribble_set_color(s, 0xFF3A3A3C, 0xFF0A84FF);
    gui_obj_hidden(GUI_BASE(s->ink_img), true);

    return s;
}

void gui_scribble_set_color(gui_scribble_t *scribble, uint32_t grid_argb, uint32_t ink_argb)
{
    GUI_ASSERT(scribble != NULL);
    gui_img_a8_recolor(scribble->grid_img, grid_argb);
    gui_img_a8_recolor(scribble->ink_img, ink_argb);
    gui_fb_change();
}

void gui_scribble_set_brush(gui_scribble_t *scribble, uint8_t radius)
{
    GUI_ASSERT(scribble != NULL);
    scribble->brush_radius = _UI_MAX(radius, scribble->pitch);
}

void gui_scribble_set_commit(gui_scribble_t *scribble, uint32_t idle_ms, uint32_t fade_ms,
                             gui_scribble_cb_t cb, void *user_data)
{
    GUI_ASSERT(scribble != NULL);
    scribble->commit_idle_ms = idle_ms;
    scribble->fade_ms = fade_ms;
    scribble->commit_cb = cb;
    scribble->commit_user_data = user_data;
}

void gui_scribble_clear(gui_scribble_t *scribble)
{
    GUI_ASSERT(scribble != NULL);
    scribble_reset_ink(scribble);
}

const gui_scribble_point_t *gui_scribble_get_points(gui_scribble_t *scribble, uint16_t *count)
{
    GUI_ASSERT(scribble != NULL);
    if (count != NULL)
    {
        *count = scribble->point_count;
    }
    return scribble->points;
}

uint16_t gui_scribble_get_stroke_count(gui_scribble_t *scribble)
{
    GUI_ASSERT(scribble != NULL);
    return scribble->stroke_count;
}

gui_scribble_state_t gui_scribble_get_state(gui_scribble_t *scribble)
{
    GUI_ASSERT(scribble != NULL);
    return scribble->state;
}
