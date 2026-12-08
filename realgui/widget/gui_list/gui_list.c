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
#include "guidef.h"
#include "def_list.h"
#include "gui_server.h"
#include "gui_obj.h"
#include "tp_algo.h"
#include "gui_list.h"
#include "gui_view.h"
#include "gui_canvas.h"


/*============================================================================*
 *                            Macros
 *============================================================================*/


/*============================================================================*
 *                            Variables
 *============================================================================*/
static bool g_Limit = false;
static int16_t g_Bar_Width = 0;
static int16_t g_Bar_Height = 0;
static gui_color_t g_Bar_Color = {0};
static int8_t g_offset_increase = 0;
static bool quick_slide = false;

/*============================================================================*
 *                           Private Functions
 *============================================================================*/
static gui_list_note_t *gui_list_add_note(gui_list_t *list, int16_t index);

static void gui_list_note_animate_timer_cb(void *obj)
{
    gui_list_note_t *_this = (gui_list_note_t *)obj;
    gui_obj_t *o = GUI_BASE(obj);

    _this->animate_cnt++;
    if (_this->animate_cnt > LIST_TAB_ANIMATE_MAX)
    {
        _this->animate_cnt = 0;
        gui_obj_delete_timer(o);
    }
    gui_fb_change();
}

static void gui_list_update_speed(gui_list_t *_this, int16_t tp_delta)
{
    int record_num = 4;

    for (int i = 0; i < record_num; i++)
    {
        _this->record[i] = _this->record[i + 1];
    }

    _this->record[record_num] = tp_delta;
    _this->speed = _this->record[record_num] - _this->record[0];
    int max_speed = GUI_MAX_SPEED;

    if (_this->speed > max_speed)
    {
        _this->speed = max_speed;
    }
    else if (_this->speed < -max_speed)
    {
        _this->speed = -max_speed;
    }
}

static void gui_list_update_bar_data_cb(NVGcontext *vg)
{
    nvgRoundedRect(vg, 0, 0, g_Bar_Width, g_Bar_Height, 2);
    nvgFillColor(vg, nvgRGBA(g_Bar_Color.color.rgba.r,
                             g_Bar_Color.color.rgba.g,
                             g_Bar_Color.color.rgba.b,
                             g_Bar_Color.color.rgba.a));
    nvgFill(vg);
}

static void gui_list_update_bar(gui_obj_t *obj)
{
    gui_list_t *_this = (gui_list_t *)obj;
    int16_t w = _this->bar->base.w;
    int16_t h = _this->bar->base.h;
    int total_length = _this->total_length + (!_this->area_display) * (_this->dir == HORIZONTAL ?
                                                                       obj->x : obj->y);
    if (_this->need_update_bar)
    {
        _this->need_update_bar = false;
        if (_this->dir == HORIZONTAL)
        {
            g_Bar_Width = w * w / total_length;
            g_Bar_Height = LIST_BAR_WIDTH;
            gui_obj_hidden(GUI_BASE(_this->bar), (total_length == w));
        }
        else
        {
            g_Bar_Width = LIST_BAR_WIDTH;
            g_Bar_Height = h * h / total_length;
            gui_obj_hidden(GUI_BASE(_this->bar), total_length == h);
        }
        g_Bar_Color = _this->bar_color;
        memset(_this->bar_data, 0, _this->bar->base.w * _this->bar->base.h * 4);
        gui_canvas_render_to_image_buffer(GUI_CANVAS_OUTPUT_RGBA, 0, _this->bar->base.w, _this->bar->base.h,
                                          gui_list_update_bar_data_cb,
                                          _this->bar_data);
    }

    float t_x = 0;
    float t_y = 0;
    float offset = (float)(_this->offset);
    offset = (offset > 0) ? 0 : offset;
    if (_this->dir == HORIZONTAL && total_length > w)
    {
        float range = (float)(w - g_Bar_Width);
        t_x = -offset * range / (total_length - w);
        t_x = (t_x > range) ? range : t_x;
    }
    else if (_this->dir == VERTICAL && total_length > h)
    {
        float range = (float)(h - g_Bar_Height);
        t_y = -offset * range / (total_length - h);
        t_y = (t_y > range) ? range : t_y;
    }
    gui_img_translate(_this->bar, t_x, t_y);
}

static void gui_list_wrap_loop_offset(gui_list_t *_this);

/**
 * @brief LIST_SAFE_ARC scroll range: every note, first to last, can reach the screen center.
 * @param center_offset Offset that centers note 0 on the screen; also the auto-align origin.
 * @return false for other styles.
 */
static bool gui_list_safe_arc_range(gui_list_t *_this, int *center_offset, int *offset_min,
                                    int *offset_max)
{
    if (_this->style != LIST_SAFE_ARC)
    {
        return false;
    }
    int abs_x = 0;
    int abs_y = 0;
    gui_obj_absolute_xy(GUI_BASE(_this), &abs_x, &abs_y);
    int screen_center = (_this->dir == HORIZONTAL) ? (int)gui_get_screen_width() / 2 - abs_x
                        : (int)gui_get_screen_height() / 2 - abs_y;
    int grid_size = _this->note_length + _this->space;
    int last_index = (_this->note_num > 0) ? (int)_this->note_num - 1 : 0;
    *center_offset = screen_center - _this->note_length / 2;
    *offset_max = *center_offset;
    *offset_min = *center_offset - last_index * grid_size;
    return true;
}

// Add inertia effect while tp released
static void gui_list_inertia_motion(gui_obj_t *obj)
{
    gui_list_t *_this = (gui_list_t *)obj;

    /* Programmatic scroll-to animation: exponential ease toward target */
    if (_this->scroll_to_active)
    {
        int distance = _this->scroll_target - _this->offset;
        if (distance == 0)
        {
            _this->scroll_to_active = false;
            gui_list_wrap_loop_offset(_this);
        }
        else
        {
            int delta = (int)(distance * 0.2f);
            if (delta == 0) { delta = (distance > 0) ? 1 : -1; }
            _this->offset += delta;
            _this->hold = _this->offset;
            gui_fb_change();
        }
        return;
    }

    g_Limit = false;
    int temp = _this->dir == HORIZONTAL ? obj->w : obj->h;
    int soft_offset_min = temp - _this->total_length -
                          _this->out_scope; //Range that can be slightly exceeded when scrolling
    int soft_offset_max = _this->out_scope;
    int hard_offset_min = temp -
                          _this->total_length; //The final range that the list must rebound when it is still
    int hard_offset_max = 0;
    if (_this->style == LIST_CARD)
    {
        soft_offset_min = temp - _this->total_length - _this->card_stack_location;
        soft_offset_max = temp - _this->note_length;
        hard_offset_min = soft_offset_min;
        hard_offset_max = soft_offset_max;
    }
    int align_origin = 0;
    if (gui_list_safe_arc_range(_this, &align_origin, &hard_offset_min, &hard_offset_max))
    {
        soft_offset_min = hard_offset_min - _this->out_scope;
        soft_offset_max = hard_offset_max + _this->out_scope;
    }
    if (!_this->inertia || _this->speed == 0)
    {
        if (!_this->loop && (_this->offset > hard_offset_max || _this->offset < hard_offset_min))
        {
            float e_factor = 0.2f;
            int16_t target = _this->offset > hard_offset_max ? hard_offset_max : hard_offset_min;
            int16_t distance = target - _this->offset;
            int delta = (int16_t)(distance * e_factor); //exponential decay
            if (delta == 0) { delta = (distance > 0) ? 1 : -1; }
            _this->offset += delta;
        }
        else if (_this->auto_align)
        {
            int16_t grid_size = _this->note_length + _this->space;
            if (grid_size == 0) { return; }

            int16_t remainder = (_this->offset - align_origin) % grid_size;
            if (remainder == 0) { return; }
            int16_t distance;
            int16_t half_grid = grid_size / 2;
            int16_t abs_remainder = abs(remainder);
            if (!_this->loop && _this->offset == hard_offset_min)
            {
                return;
            }
            else
            {
                if (quick_slide)
                {
                    distance = g_offset_increase * ((abs_remainder > half_grid) ? (grid_size - abs_remainder) :
                                                    abs_remainder);
                }
                else
                {
                    /* Flip threshold = how far the drag must leave the current note */
                    uint8_t flip_num = 1;
                    uint8_t flip_den = 2;
                    int16_t r0 = remainder;
                    if (r0 < 0) { r0 += grid_size; }
                    int16_t base = _this->offset - r0;
                    int16_t target;
                    if (g_offset_increase > 0)
                    {
                        target = (r0 * flip_den > grid_size * flip_num) ? (base + grid_size) : base;
                    }
                    else
                    {
                        target = (r0 * flip_den < grid_size * (flip_den - flip_num)) ? base :
                                 (base + grid_size);
                    }
                    distance = target - _this->offset;
                }
            }

            float e_factor = 0.2f;
            int delta = (int16_t)(distance * e_factor); //exponential decay
            if (delta == 0) { delta = (distance > 0) ? 1 : -1; }
            _this->offset += delta;
        }
        _this->hold = _this->offset;
    }
    else
    {
        _this->offset += _this->speed;
        _this->speed = (int16_t)((1 - _this->factor) * _this->speed);
        if (!_this->loop)
        {
            if (_this->offset > soft_offset_max)
            {
                _this->offset = soft_offset_max;
                _this->speed = 0;
            }
            else if (_this->offset < soft_offset_min)
            {
                _this->offset = soft_offset_min;
                _this->speed = 0;
            }
        }
        _this->hold = _this->offset;
    }

}

// Wrap loop offset to prevent drift from accumulated programmatic scrolls.
// Same logic as released_cb's loop handling.
static void gui_list_wrap_loop_offset(gui_list_t *_this)
{
    if (!_this->loop || _this->note_num == 0) { return; }

    int ring = _this->note_num * (_this->note_length + _this->space);
    if (ring == 0) { return; }
    if (abs(_this->offset) < ring) { return; }

    _this->offset %= ring;
    _this->hold = _this->offset;
    _this->max_created_note_index %= _this->note_num;
    _this->last_created_note_index %= _this->note_num;

    gui_node_list_t *node = NULL;
    gui_node_list_t *tmp = NULL;
    gui_list_for_each_safe(node, tmp, &(_this->base.child_list))
    {
        gui_obj_t *o = gui_list_entry(node, gui_obj_t, brother_list);
        gui_list_note_t *note = (gui_list_note_t *)o;
        uint16_t index = note->index;
        index %= _this->note_num;
        note->index = index;
        if (_this->dir == HORIZONTAL)
        {
            note->start_x = index * (_this->note_length + _this->space);
        }
        else
        {
            note->start_y = index * (_this->note_length + _this->space);
        }
    }
}

// Free notes that are out of the list
static void gui_list_free_notes(gui_obj_t *obj)
{
    gui_list_t *_this = (gui_list_t *)obj;
    gui_node_list_t *node = NULL;
    gui_node_list_t *tmp = NULL;
    gui_list_for_each_safe(node, tmp, &(_this->base.child_list))
    {
        gui_obj_t *o = gui_list_entry(node, gui_obj_t, brother_list);
        gui_list_note_t *note = (gui_list_note_t *)o;
        int16_t pos = 0;
        int16_t range = 0;
        int16_t temp = 0;
        if (_this->dir == HORIZONTAL)
        {
            pos = obj->x + note->start_x + _this->offset;
            range = obj->x + obj->w;
            temp = obj->x * _this->area_display;
        }
        else
        {
            pos = obj->y + note->start_y + _this->offset;
            range = obj->y + obj->h;
            temp = obj->y * _this->area_display;
        }
        if (_this->style == LIST_CARD)
        {
            range += (1.2 * _this->note_length); // scale_1 = 0.8f;
        }

        if (pos + _this->note_length <= temp)
        {
            // gui_log("free note %d\n", note->index);
            _this->last_created_note_index += (_this->last_created_note_index == note->index);
            gui_obj_tree_free(o);
        }
        else if (pos >= range)
        {
            // gui_log("free note %d\n", note->index);
            _this->last_created_note_index -= (_this->last_created_note_index == note->index);
            gui_obj_tree_free(o);
            _this->max_created_note_index -= 1;
        }
    }
}

static void gui_list_input_process(gui_obj_t *obj)
{
    gui_dispdev_t *dc = gui_get_dc();
    touch_info_t *tp = tp_get_info();
    gui_list_t *_this = (gui_list_t *)obj;
    GUI_UNUSED(dc);

    if (_this->note_num == 0)
    {
        g_Limit = true;
        return;
    }
    if (!(tp->pressing || tp->released))
    {
        gui_list_inertia_motion(obj);
    }

    if (_this->keep_note_alive == true)
    {
        if (obj->child_list.next == &obj->child_list)
        {
            for (int i = 0; i < _this->note_num; i++)
            {
                gui_list_add_note(_this, i);
            }
        }
        return;
    }

    gui_list_free_notes(obj);

    // create the first note when the list is empty
    if (obj->child_list.next == &obj->child_list)
    {
        gui_list_add_note(_this, abs(_this->offset) / (_this->note_length + _this->space));
    }

    // create note from the last note
    {
        gui_obj_t *o = gui_list_entry(_this->base.child_list.next, gui_obj_t, brother_list);
        gui_list_note_t *note = (gui_list_note_t *)o;
        int16_t index = note->index;
        _this->max_created_note_index = index;
        int16_t pos = 0;
        int16_t range = 0;
        if (_this->dir == HORIZONTAL)
        {
            pos = obj->x + note->start_x + _this->offset + _this->note_length;
            range = obj->w + obj->x;
        }
        else
        {
            pos = obj->y + note->start_y + _this->offset + _this->note_length;
            range = obj->h + obj->y;
        }
        if (_this->style == LIST_CARD)
        {
            range += (1.2 * _this->note_length); // scale_1 = 0.8f;
        }
        while (pos < range - _this->space)
        {
            if (++index >= _this->note_num * (_this->loop * 2 + 1)) {break;}
            gui_list_add_note(_this, index);
            pos += (_this->note_length + _this->space);
        }
    }
    // create note from the first note
    {
        gui_obj_t *o = gui_list_entry((&(_this->base.child_list))->prev, gui_obj_t, brother_list);
        gui_list_note_t *note = (gui_list_note_t *)o;
        int16_t index = note->index;
        int16_t pos = 0;
        int16_t temp = 0;
        if (_this->dir == HORIZONTAL)
        {
            pos = obj->x + note->start_x + _this->offset;
            temp = obj->x * _this->area_display;
        }
        else
        {
            pos = obj->y + note->start_y + _this->offset;
            temp = obj->y * _this->area_display;
        }
        while (pos > _this->space + temp)
        {
            if (--index < -((_this->loop ? 2 : 0) * _this->note_num)) {break;}
            gui_list_note_t *note = gui_list_add_note(_this, index);
            if (_this->dir == HORIZONTAL)
            {
                note->base.x = -_this->note_length * 2; // for judgement of creating entrance animation
            }
            else
            {
                note->base.y = -_this->note_length * 2; // for judgement of creating entrance animation
            }
            pos -= (_this->note_length + _this->space);
        }
    }
}

static void gui_list_prepare(gui_obj_t *obj)
{
    gui_dispdev_t *dc = gui_get_dc();
    touch_info_t *tp = tp_get_info();
    gui_list_t *_this = (gui_list_t *)obj;
    GUI_UNUSED(dc);

    // ensure slide back when list moves to the limit position
    if (tp->left_moved || tp->right_moved ||
        tp->up_moved || tp->down_moved)
    {
        g_Limit = false;
    }

    if (_this->enable_scroll)
    {
        if (!g_Limit && (gui_view_t *)(obj->parent) != gui_view_get_next())
        {
            if (_this->dir == HORIZONTAL)
            {
                gui_obj_enable_event(obj, GUI_EVENT_TOUCH_SCROLL_HORIZONTAL, "touch");
            }
            else
            {
                gui_obj_enable_event(obj, GUI_EVENT_TOUCH_SCROLL_VERTICAL, "touch");
            }
        }
        gui_obj_enable_event(obj, GUI_EVENT_TOUCH_RELEASED, "touch");
    }

    if (_this->bar)
    {
        gui_list_update_bar(obj); // Update the scrollbar
    }

    uint8_t last = _this->checksum;
    _this->checksum = 0;
    _this->checksum = gui_obj_checksum(0, (uint8_t *)_this, sizeof(gui_list_t));
    if (last != _this->checksum)
    {
        gui_fb_change();
    }
}

static void gui_list_destroy(gui_obj_t *obj)
{
    touch_info_t *tp = tp_get_info();
    gui_list_t *_this = (gui_list_t *)obj;
    gui_dispdev_t *dc = gui_get_dc();

    GUI_UNUSED(_this);
    GUI_UNUSED(obj);
    GUI_UNUSED(tp);
    GUI_UNUSED(dc);

    if (_this->bar_data)
    {
        gui_free(_this->bar_data);
    }
}

static void gui_list_end(gui_obj_t *obj)
{
    touch_info_t *tp = tp_get_info();
    gui_list_t *_this = (gui_list_t *)obj;
    gui_dispdev_t *dc = gui_get_dc();

    GUI_UNUSED(_this);
    GUI_UNUSED(obj);
    GUI_UNUSED(tp);
    GUI_UNUSED(dc);
}

static void gui_list_cb(gui_obj_t *obj, T_OBJ_CB_TYPE cb_type)
{
    if (obj != NULL)
    {
        switch (cb_type)
        {
        case OBJ_INPUT_PROCESS:
            {
                gui_list_input_process(obj);
            }
            break;

        case OBJ_PRE_PROCESS:
            {
                gui_list_prepare(obj);
            }
            break;

        case OBJ_POST_PROCESS:
            {
                gui_list_end(obj);
            }
            break;

        case OBJ_DESTROY:
            {
                gui_list_destroy(obj);
            }
            break;

        default:
            break;
        }
    }
}

static inline void gui_list_note_start_anim(gui_list_note_t *note, gui_obj_t *o,
                                            bool speed_positive)
{
    note->is_speed_positive = speed_positive;
    gui_obj_create_timer(o, 10, true, gui_list_note_animate_timer_cb);
    gui_obj_start_timer(o);
    note->animate_cnt = 1;
}

static void gui_list_note_input_process(gui_obj_t *obj)
{
    gui_list_note_t *_this = (gui_list_note_t *)obj;
    gui_list_t *list = (gui_list_t *)obj->parent;

    if (list->dir == HORIZONTAL)
    {
        int16_t x_old = obj->x;
        obj->x = _this->start_x + list->offset;
        /* Only rotate styles; do not let appended enums (e.g. LIST_CIRCLE_ARC) inherit this. */
        if ((list->style >= LIST_FAN) && (list->style <= LIST_CURL) && list->speed)
        {
            if (x_old + obj->w <= 0 && obj->x + obj->w > 0)
            {
                gui_list_note_start_anim(_this, obj, true);
            }
            else if (x_old >= list->base.w && obj->x < list->base.w)
            {
                gui_list_note_start_anim(_this, obj, false);
            }
        }
    }
    else
    {
        int16_t y_old = obj->y;
        obj->y = _this->start_y + list->offset;
        if ((list->style >= LIST_FAN) && (list->style <= LIST_CURL) && list->speed)
        {
            if (y_old + obj->h <= 0 && obj->y + obj->h > 0)
            {
                gui_list_note_start_anim(_this, obj, true);
            }
            else if (y_old >= list->base.h && obj->y < list->base.h)
            {
                gui_list_note_start_anim(_this, obj, false);
            }
        }
    }
}

/**
 * @brief LIST_CIRCLE: sagitta offset toward circle center (upstream behavior).
 * @return signed distance from viewport mid to note mid (along scroll axis).
 */
static int32_t gui_list_note_circle_apply_offset(gui_obj_t *obj)
{
    gui_list_t *list = (gui_list_t *)obj->parent;
    matrix_translate(-obj->x, -obj->y, obj->matrix);

    int32_t r = list->circle_radius;
    int32_t diff = (list->dir == HORIZONTAL)
                   ? (list->base.w / 2 - (obj->x + list->note_length / 2))
                   : (list->base.h / 2 - (obj->y + list->note_length / 2));
    int32_t coord = abs(diff) >= r ? r : r - (int)sqrt(r * r - diff * diff);
    if (list->dir == HORIZONTAL)
    {
        obj->y = coord;
    }
    else
    {
        obj->x = coord;
    }
    return diff;
}

static void gui_list_note_circle(gui_obj_t *obj)
{
    (void)gui_list_note_circle_apply_offset(obj);
    matrix_translate(obj->x, obj->y, obj->matrix);
}

/**
 * @brief LIST_CIRCLE_ARC: circle sagitta offset + edge shrink/fade.
 *   n = |centerDelta| / step
 *   scale   = max(0.70, 1 - 0.14 * n)
 *   opacity = max(0.48, 1 - 0.20 * n)
 */
static void gui_list_note_circle_arc(gui_obj_t *obj)
{
    gui_list_t *list = (gui_list_t *)obj->parent;
    int32_t diff = gui_list_note_circle_apply_offset(obj);

    float step = (float)list->note_length + (float)list->space;
    if (step < 1.0f)
    {
        step = 1.0f;
    }
    float n = fabsf((float)diff) / step;
    float scale = 1.0f - 0.14f * n;
    if (scale < 0.70f)
    {
        scale = 0.70f;
    }
    float opacity = 1.0f - 0.20f * n;
    if (opacity < 0.48f)
    {
        opacity = 0.48f;
    }
    obj->opacity_value = (uint8_t)(opacity * (float)UINT8_MAX + 0.5f);

    matrix_translate(obj->x, obj->y, obj->matrix);
    matrix_translate(obj->w / 2.0f, obj->h / 2.0f, obj->matrix);
    matrix_scale(scale, scale, obj->matrix);
    matrix_translate(-obj->w / 2.0f, -obj->h / 2.0f, obj->matrix);
}

/**
 * @brief LIST_ROUND_ARC: Watch preview round-lists.js mode=arc (unchanged CIRCLE_ARC kept).
 *   n = |centerDelta| / step
 *   scale   = max(0.70, 1 - 0.14 * n)
 *   opacity = max(0.48, 1 - 0.20 * n)
 *   shift   = min(24, 6 * n * n)   // quadratic inward translate, not circle sagitta
 */
static void gui_list_note_round_arc(gui_obj_t *obj)
{
    gui_list_t *list = (gui_list_t *)obj->parent;
    matrix_translate(-obj->x, -obj->y, obj->matrix);

    int32_t diff = (list->dir == HORIZONTAL)
                   ? (list->base.w / 2 - (obj->x + list->note_length / 2))
                   : (list->base.h / 2 - (obj->y + list->note_length / 2));

    float step = (float)list->note_length + (float)list->space;
    if (step < 1.0f)
    {
        step = 1.0f;
    }
    float n = fabsf((float)diff) / step;
    float scale = 1.0f - 0.14f * n;
    if (scale < 0.70f)
    {
        scale = 0.70f;
    }
    float opacity = 1.0f - 0.20f * n;
    if (opacity < 0.48f)
    {
        opacity = 0.48f;
    }
    float shift = 6.0f * n * n;
    if (shift > 24.0f)
    {
        shift = 24.0f;
    }
    obj->opacity_value = (uint8_t)(opacity * (float)UINT8_MAX + 0.5f);

    if (list->dir == HORIZONTAL)
    {
        matrix_translate(obj->x, (float)obj->y + shift, obj->matrix);
    }
    else
    {
        matrix_translate((float)obj->x + shift, obj->y, obj->matrix);
    }
    matrix_translate(obj->w / 2.0f, obj->h / 2.0f, obj->matrix);
    matrix_scale(scale, scale, obj->matrix);
    matrix_translate(-obj->w / 2.0f, -obj->h / 2.0f, obj->matrix);
}

/**
 * @brief LIST_SAFE_ARC: largest center-anchored scale s whose note box fits the safe circle.
 *   (dx + s * w / 2)^2 + (dy + s * h / 2)^2 <= R^2, dx/dy = |note center - screen center|
 *   s >= min_scale: scale only; otherwise keep min_scale and fade by (s / min_scale)^2.
 */
static void gui_list_note_safe_arc(gui_obj_t *obj)
{
    gui_list_t *list = (gui_list_t *)obj->parent;
    int list_x = 0;
    int list_y = 0;
    gui_obj_absolute_xy(GUI_BASE(list), &list_x, &list_y);

    float half_w = obj->w / 2.0f;
    float half_h = obj->h / 2.0f;
    float dx = fabsf((float)(list_x + obj->x) + half_w - (float)gui_get_screen_width() / 2.0f);
    float dy = fabsf((float)(list_y + obj->y) + half_h - (float)gui_get_screen_height() / 2.0f);
    float r = (float)list->safe_radius;

    float a = half_w * half_w + half_h * half_h;
    float b = 2.0f * (dx * half_w + dy * half_h);
    float c = dx * dx + dy * dy - r * r;
    float scale = 0.0f;
    if (c < 0.0f && a > 0.0f)
    {
        scale = (-b + sqrtf(b * b - 4.0f * a * c)) / (2.0f * a);
    }
    if (scale > 1.0f)
    {
        scale = 1.0f;
    }

    float min_scale = (float)list->safe_min_scale / 100.0f;
    float opacity = 1.0f;
    if (scale < min_scale)
    {
        opacity = (min_scale > 0.0f) ? scale / min_scale : 0.0f;
        opacity *= opacity;
        scale = min_scale;
    }
    obj->opacity_value = (uint8_t)(opacity * (float)UINT8_MAX + 0.5f);

    /* Text converted to an image blends with the text widget's opacity, not the note's. */
    gui_node_list_t *node = NULL;
    gui_list_for_each(node, &obj->child_list)
    {
        gui_obj_t *child = gui_list_entry(node, gui_obj_t, brother_list);
        if (child->type == TEXTBOX)
        {
            child->opacity_value = obj->opacity_value;
        }
    }

    matrix_translate(half_w, half_h, obj->matrix);
    matrix_scale(scale, scale, obj->matrix);
    matrix_translate(-half_w, -half_h, obj->matrix);
}

static void gui_list_note_zoom(gui_obj_t *obj)
{
    gui_list_t *list = (gui_list_t *)obj->parent;

    matrix_translate(-obj->x, -obj->y, obj->matrix);

    // =========================================================================
    // Style: Zoom + Spacing Compensation (Cylinder Style)
    // =========================================================================

    float view_size = (list->dir == HORIZONTAL) ? list->base.w : list->base.h;
    float list_center_coord = view_size / 2.0f;

    float item_pos = (list->dir == HORIZONTAL) ? obj->x : obj->y;
    float item_len = list->note_length;
    float item_center = item_pos + item_len / 2.0f;

    float diff = item_center - list_center_coord;
    float normalized_dist = fabsf(diff) / (view_size / 2.0f);
    if (normalized_dist > 1.0f) { normalized_dist = 1.0f; }

    // =========================================================================
    // Core Algorithm: Zoom + Precise Spacing Compensation
    // =========================================================================

    // 1. Calculate scale factor
    float min_scale = 0.7f;
    float scale_factor = cosf(normalized_dist * 1.57f);
    float scale = min_scale + (1.0f - min_scale) * scale_factor;

    // 2. Spacing Compensation: Eliminate visual gaps caused by scaling
    //    When items shrink, they need to move toward the center to fill gaps
    //    Compensation amount = (item_length * (1 - scale)) / 2 * direction
    float size_loss = item_len * (1.0f - scale);
    float compensation = size_loss * 0.5f;  // Compensate half on each side

    // Determine movement direction based on which side of the center the item is on
    float final_pos = item_pos;
    if (diff > 0)
    {
        // Right/bottom of center: move left/up
        final_pos -= compensation;
    }
    else
    {
        // Left/top of center: move right/down
        final_pos += compensation;
    }
    if (list->dir == HORIZONTAL)
    {
        matrix_translate(final_pos, obj->y, obj->matrix);
    }
    else
    {
        matrix_translate(obj->x, final_pos, obj->matrix);
    }

    // Scale in place (using item center as scaling center)
    matrix_translate(obj->w / 2.0f, obj->h / 2.0f, obj->matrix);
    matrix_scale(scale, scale, obj->matrix);
    matrix_translate(-obj->w / 2.0f, -obj->h / 2.0f, obj->matrix);
}


static void gui_list_note_card(gui_obj_t *obj)
{
    gui_list_t *list = (gui_list_t *)obj->parent;
    int16_t index = ((gui_list_note_t *)obj)->index;
    matrix_translate(-obj->x, -obj->y, obj->matrix);

    const float scale_0 = 1.0f;
    const float scale_1 = 0.8f;
    int obj_location;
    int16_t temp = 0;
    if (list->dir == HORIZONTAL)
    {
        temp = (int16_t)(list->base.x + list->base.w - list->card_stack_location);
        int16_t limit = 0;
        if (index <= 1)
        {
            limit = temp - (int16_t)(list->note_length * (2 - scale_1 - 0.2f * index));
            if (obj->x > limit)
            {
                obj->x = limit;
            }
        }
        else
        {
            limit = temp - (int16_t)(list->note_length * scale_1);
            if (obj->x > limit)
            {
                obj->x = limit;
            }
        }
        obj_location = obj->x;
    }
    else
    {
        temp = (int16_t)(list->base.y + list->base.h - list->card_stack_location);
        int16_t limit = 0;
        if (index <= 1)
        {
            limit = temp - (int16_t)(list->note_length * (2 - scale_1 - 0.2f * index));
            if (obj->y > limit)
            {
                obj->y = limit;
            }
        }
        else
        {
            limit = temp - (int16_t)(list->note_length * scale_1);
            if (obj->y > limit)
            {
                obj->y = limit;
            }
        }
        obj_location = obj->y;
    }
    int location_1 = temp - (int16_t)(list->note_length * scale_1);
    int location_0 = temp - (int16_t)(list->note_length * (2 - scale_1));

    if (obj_location >= location_0 && obj_location <= location_1)
    {
        float scale = scale_0 - (scale_0 - scale_1) * (obj_location - location_0) /
                      (location_1 - location_0);
        matrix_translate(obj->x, obj->y, obj->matrix); //prevent bottom space of screen

        int w = 0;
        int h = 0;
        if (list->dir == HORIZONTAL)
        {
            h = obj->h / 2;
        }
        else
        {
            w = obj->w / 2;
        }
        matrix_translate(w, h, obj->matrix);
        matrix_scale(scale, scale, obj->matrix);
        matrix_translate(-w, -h, obj->matrix);
    }
    else
    {
        matrix_translate(obj->x, obj->y, obj->matrix);
    }
}

static void gui_list_note_fan(gui_obj_t *obj)
{
    gui_list_t *list = (gui_list_t *)obj->parent;
    gui_list_note_t *_this = (gui_list_note_t *)obj;
    if (obj->timer)
    {
        float start;
        if (list->dir == HORIZONTAL)
        {
            start = _this->is_speed_positive ? 30.0f : -30.0f;
        }
        else
        {
            start = _this->is_speed_positive ? -30.0f : 30.0f;
        }
        float angle = start * (1.0f - (float)_this->animate_cnt / LIST_TAB_ANIMATE_MAX);
        matrix_rotate(angle, obj->matrix);
    }
}

static void gui_list_note_helix(gui_obj_t *obj)
{
    gui_list_note_t *_this = (gui_list_note_t *)obj;
    extern void gui_list_rotate_helix(gui_list_note_t *_this, float degree);
    if (obj->timer)
    {
        float start = _this->is_speed_positive ? -180.0f : 180.0f;
        float degree = start * (1.0f - (float)_this->animate_cnt / LIST_TAB_ANIMATE_MAX);
        gui_list_rotate_helix(_this, degree);
    }
}

static void gui_list_note_curl(gui_obj_t *obj)
{
    gui_list_note_t *_this = (gui_list_note_t *)obj;
    extern void gui_list_rotate_curl(gui_list_note_t *_this, float degree);
    if (obj->timer)
    {
        float degree = 90.0f * (1.0f - (float)_this->animate_cnt / LIST_TAB_ANIMATE_MAX);
        gui_list_rotate_curl(_this, degree);
    }
}

static void gui_list_note_fade(gui_obj_t *obj)
{
    touch_info_t *tp = tp_get_info();
    gui_list_note_t *_this = (gui_list_note_t *)obj;
    gui_list_t *list = (gui_list_t *)obj->parent;
    static bool flag = true;
    if (_this->index == list->last_created_note_index)
    {
        if (list->dir == HORIZONTAL)
        {
            obj->opacity_value = UINT8_MAX - UINT8_MAX * abs(obj->x) / obj->w;
            obj->matrix->m[0][2] = list->base.x;
            obj->x = list->base.x;
        }
        else
        {
            obj->opacity_value = UINT8_MAX - UINT8_MAX * abs(obj->y) / obj->h;
            obj->matrix->m[1][2] = list->base.y;
            obj->y = list->base.y;
        }
        flag = obj->opacity_value > UINT8_MAX / 2;
    }
    else
    {
        if (tp->pressing)
        {
            obj->opacity_value = 0;
        }
        else
        {
            if (flag)
            {
                obj->opacity_value = 0;
            }
            else
            {
                obj->opacity_value = UINT8_MAX;
                obj->matrix->m[0][2] = list->base.x;
                obj->matrix->m[1][2] = list->base.y;
            }
        }
    }
}

static void gui_list_note_transform(gui_obj_t *obj)
{
    gui_list_t *list = (gui_list_t *)obj->parent;
    switch (list->style)
    {
    case LIST_CIRCLE:
        gui_list_note_circle(obj);
        break;
    case LIST_CIRCLE_ARC:
        gui_list_note_circle_arc(obj);
        break;
    case LIST_ROUND_ARC:
        gui_list_note_round_arc(obj);
        break;
    case LIST_SAFE_ARC:
        gui_list_note_safe_arc(obj);
        break;
    case LIST_ZOOM:
        gui_list_note_zoom(obj);
        break;
    case LIST_CARD:
        gui_list_note_card(obj);
        break;
    case LIST_FAN:
        gui_list_note_fan(obj);
        break;
    case LIST_HELIX:
        gui_list_note_helix(obj);
        break;
    case LIST_CURL:
        gui_list_note_curl(obj);
        break;
    case LIST_FADE:
        gui_list_note_fade(obj);
        break;
    case LIST_CLASSIC:
    default:
        break;
    }
}

static void gui_list_note_prepare(gui_obj_t *obj)
{
    gui_list_note_t *_this = (gui_list_note_t *)obj;
    // touch_info_t *tp = tp_get_info();
    gui_list_t *list = (gui_list_t *)obj->parent;

    // matrix_translate(-list->base.x, -list->base.y,
    //                  obj->matrix); //eliminate list offsets if x\y is not 0

    gui_obj_enable_event(obj, GUI_EVENT_TOUCH_CLICKED, "touch");
    gui_obj_enable_event(obj, GUI_EVENT_TOUCH_RELEASED, "touch");
    if (list->dir == VERTICAL)
    {
        gui_obj_enable_event(obj, GUI_EVENT_TOUCH_SCROLL_HORIZONTAL, "touch");
    }
    else
    {
        gui_obj_enable_event(obj, GUI_EVENT_TOUCH_SCROLL_VERTICAL, "touch");
    }

    gui_list_note_transform(obj);

    matrix_translate(_this->t_x, _this->t_y,
                     obj->matrix); //_this way to move note in order not to lose tp
}

static void gui_list_note_cb(gui_obj_t *obj, T_OBJ_CB_TYPE cb_type)
{
    if (obj != NULL)
    {
        switch (cb_type)
        {
        case OBJ_INPUT_PROCESS:
            {
                gui_list_note_input_process(obj);
            }
            break;

        case OBJ_PRE_PROCESS:
            {
                gui_list_note_prepare(obj);
            }
            break;

        default:
            break;
        }
    }
}

static void gui_list_pressing_cb(void *object, gui_event_t *e)
{
    (void)e;
    touch_info_t *tp = tp_get_info();
    gui_obj_t *obj = (gui_obj_t *)object;
    gui_list_t *_this = (gui_list_t *)object;
    _this->scroll_to_active = false;
    g_Limit = false;

    int offset_min = 0;
    int offset_max = 0;

    int temp_view_size = (_this->dir == HORIZONTAL) ? obj->w : obj->h;
    int16_t center_padding = 0;

    if (_this->style == LIST_ZOOM)
    {
        center_padding = (temp_view_size - _this->note_length) / 2;
    }
    switch (_this->dir)
    {
    case HORIZONTAL:
        {
            gui_list_update_speed(_this, tp->deltaX);
            g_offset_increase = tp->deltaX > 0 ? 1 : -1;
            _this->offset = _this->hold + tp->deltaX;
            offset_min = obj->w - _this->total_length - _this->out_scope;
            offset_max = _this->out_scope;
            if (_this->style == LIST_CARD)
            {
                offset_max = obj->w - _this->note_length;
                offset_min -= _this->card_stack_location;
            }
            else if (_this->style == LIST_ZOOM)
            {
                offset_max = center_padding + _this->out_scope;
                offset_min = center_padding - (_this->total_length - _this->note_length) - _this->out_scope;
            }
        }
        break;
    case VERTICAL:
        {
            gui_list_update_speed(_this, tp->deltaY);
            g_offset_increase = tp->deltaY > 0 ? 1 : -1;
            _this->offset = _this->hold + tp->deltaY;
            offset_min = obj->h - _this->total_length - _this->out_scope;
            offset_max = _this->out_scope;
            if (_this->style == LIST_CARD)
            {
                offset_max = obj->h - _this->note_length;
                offset_min -= _this->card_stack_location;
            }
            else if (_this->style == LIST_ZOOM)
            {
                offset_max = center_padding + _this->out_scope;
                offset_min = center_padding - (_this->total_length - _this->note_length) - _this->out_scope;
            }
        }
        break;

    default:
        break;
    }
    int center_offset = 0;
    int safe_min = 0;
    int safe_max = 0;
    if (gui_list_safe_arc_range(_this, &center_offset, &safe_min, &safe_max))
    {
        offset_min = safe_min - _this->out_scope;
        offset_max = safe_max + _this->out_scope;
    }
    // Limiting the range of movement
    if (!_this->loop)
    {
        bool limited = false;
        if (_this->offset > offset_max)
        {
            _this->offset = offset_max;
            limited = true;
        }
        else if (_this->offset < offset_min)
        {
            _this->offset = offset_min;
            limited = true;
        }

        if (limited)
        {
            int tp_delta = (_this->dir == HORIZONTAL) ? tp->deltaX : tp->deltaY;
            _this->hold = _this->offset - tp_delta;
            if (gui_view_get_next() != NULL)
            {
                g_Limit = true;
            }
        }
    }

    // gui_log("_this->offset = %d\n", _this->offset);
}

static void gui_list_released_cb(void *obj, gui_event_t *e)
{
    (void)e;
    gui_list_t *_this = (gui_list_t *)obj;
    if (_this->loop && abs(_this->offset) >= _this->total_length)
    {
        // gui_log("loop offset %d\n", _this->offset);
        _this->offset %= _this->total_length;
        _this->max_created_note_index %= _this->note_num;
        _this->last_created_note_index %= _this->note_num;

        gui_node_list_t *node = NULL;
        gui_node_list_t *tmp = NULL;
        gui_list_for_each_safe(node, tmp, &(_this->base.child_list))
        {
            gui_obj_t *o = gui_list_entry(node, gui_obj_t, brother_list);
            gui_list_note_t *note = (gui_list_note_t *)o;
            int16_t index = note->index;
            index %= _this->note_num;
            index += _this->note_num;
            index %= _this->note_num;
            // gui_log("index %d to %d\n", note->index, index);
            note->index = index;
            if (_this->dir == HORIZONTAL)
            {
                note->start_x = index * (_this->note_length + _this->space);
            }
            else
            {
                note->start_y = index * (_this->note_length + _this->space);
            }
        }
    }
    _this->hold = _this->offset;
    if (abs(_this->speed) >= GUI_MIN_SPEED)
    {
        quick_slide = true;
    }
    else
    {
        quick_slide = false;
    }

    memset(_this->record, 0, sizeof(_this->record));
}

static void gui_list_create_bar(gui_list_t *_this,
                                int16_t     x,
                                int16_t     y,
                                int16_t     w,
                                int16_t     h)
{
    gui_dispdev_t *dc = gui_get_dc();
    int bar_x = x;
    int bar_y = y;
    int bar_w = 0;
    int bar_h = 0;
    if (_this->dir == HORIZONTAL)
    {
        bar_x = x * _this->area_display;
        bar_y = y;
        bar_w = _this->area_display ? w : dc->screen_width;
        bar_h = LIST_BAR_WIDTH;
    }
    else
    {
        bar_x = w - LIST_BAR_WIDTH;
        bar_y = y * _this->area_display;
        bar_w = LIST_BAR_WIDTH;
        bar_h = _this->area_display ? h : dc->screen_height;
    }
    int pixel_bytes = 4;
    size_t buffer_size = bar_h * bar_w * pixel_bytes + sizeof(gui_rgb_data_head_t);
    _this->bar_data = gui_malloc(buffer_size);
    GUI_ASSERT(_this->bar_data != NULL);
    memset(_this->bar_data, 0, buffer_size);
    _this->bar = gui_img_create_from_mem(_this->base.parent, "list_bar", _this->bar_data, bar_x, bar_y,
                                         bar_w, bar_h);
    gui_img_set_mode(_this->bar, IMG_SRC_OVER_MODE);
    _this->bar->base.w = bar_w;
    _this->bar->base.h = bar_h;
    _this->need_update_bar = true;
    _this->bar_color = APP_COLOR_WHITE;
}

static gui_list_note_t *gui_list_add_note(gui_list_t *list, int16_t index)
{
    list->last_created_note_index = index;
    // gui_log("add note %d\n", index);

    gui_list_note_t *_this = gui_malloc(sizeof(gui_list_note_t));
    GUI_ASSERT(_this != NULL);
    memset(_this, 0, sizeof(gui_list_note_t));

    bool add_at_head = 0;
    if (list->max_created_note_index < index)
    {
        add_at_head = true;
        list->max_created_note_index = index;
    }

    int16_t x, y, w, h;
    if (list->dir == HORIZONTAL)
    {
        x = index * (list->note_length + list->space);
        y = 0;
        w = list->note_length;
        h = list->base.h;
    }
    else
    {
        x = 0;
        y = index * (list->note_length + list->space);
        w = list->base.w;
        h = list->note_length;
    }
    _this->start_x = x;
    _this->start_y = y;
    _this->index = index;

    gui_obj_ctor(&_this->base, &list->base, "list_note", x, y, w, h);
    GET_BASE(_this)->obj_cb = gui_list_note_cb;
    GET_BASE(_this)->has_input_process_cb = true;
    GET_BASE(_this)->has_pre_process_cb = true;
    GET_BASE(_this)->has_post_process_cb = false;
    GET_BASE(_this)->has_destroy_cb  = false;
    GET_BASE(_this)->type = LIST_NOTE;
    GET_BASE(_this)->create_done = true;
    gui_list_init(&(GET_BASE(_this)->child_list));

    if (add_at_head == false)
    {
        // insert to the end of the list
        gui_list_insert_before(&((GET_BASE(_this)->parent)->child_list),
                               &(GET_BASE(_this)->brother_list));
    }
    else
    {
        // insert to the begin of the list
        gui_list_insert(&((GET_BASE(_this)->parent)->child_list),
                        &(GET_BASE(_this)->brother_list));
    }

    if (list->note_design != NULL)
    {
        list->note_design(GUI_BASE(_this), list->design_param);
    }
    return _this;
}
/*============================================================================*
 *                           Public Functions
 *============================================================================*/
gui_list_t *gui_list_create(void       *parent,
                            const char *name,
                            int16_t     x,
                            int16_t     y,
                            int16_t     w,
                            int16_t     h,
                            uint16_t    note_length,
                            uint8_t     space,
                            LIST_DIR    dir,
                            void (* note_design)(gui_obj_t *obj, void *param),
                            void        *design_param,
                            bool        create_bar)
{
    gui_list_t *_this = gui_malloc(sizeof(gui_list_t));
    GUI_ASSERT(_this != NULL);
    memset(_this, 0, sizeof(gui_list_t));
    if (w == 0)
    {
        w = (int)gui_get_screen_width() - x;
    }

    if (h == 0)
    {
        h = (int)gui_get_screen_height() - y;
    }
    gui_obj_ctor(&_this->base, parent, name, x, y, w, h);

    _this->note_length = note_length;
    _this->space = space;
    _this->dir = dir;
    _this->factor = 0.05;
    _this->note_design = note_design;
    _this->design_param = design_param;
    _this->inertia = true;
    _this->enable_scroll = true;
    if (dir == HORIZONTAL)
    {
        _this->total_length = w;
        _this->circle_radius = _this->base.h;
    }
    else
    {
        _this->total_length = h;
        _this->circle_radius = _this->base.w;
    }
    {
        uint32_t screen_w = gui_get_screen_width();
        uint32_t screen_h = gui_get_screen_height();
        uint32_t short_side = (screen_w < screen_h) ? screen_w : screen_h;
        _this->safe_radius = (uint16_t)((short_side > 24u) ? (short_side / 2u - 12u) : (short_side / 2u));
        _this->safe_min_scale = 70;
    }
    GET_BASE(_this)->obj_cb = gui_list_cb;
    GET_BASE(_this)->has_input_process_cb = true;
    GET_BASE(_this)->has_pre_process_cb = true;
    GET_BASE(_this)->has_post_process_cb = true;
    GET_BASE(_this)->has_destroy_cb  = true;
    GET_BASE(_this)->type = LIST;
    GET_BASE(_this)->create_done = true;
    gui_list_init(&(GET_BASE(_this)->child_list));

    if ((GET_BASE(_this)->parent) != NULL)
    {
        gui_list_insert_before(&((GET_BASE(_this)->parent)->child_list), &(GET_BASE(_this)->brother_list));
    }

    if (_this->dir == HORIZONTAL)
    {
        gui_obj_add_event_cb(_this, gui_list_pressing_cb, GUI_EVENT_TOUCH_SCROLL_HORIZONTAL, NULL);
    }
    else
    {
        gui_obj_add_event_cb(_this, gui_list_pressing_cb, GUI_EVENT_TOUCH_SCROLL_VERTICAL, NULL);
    }
    gui_obj_add_event_cb(_this, gui_list_released_cb, GUI_EVENT_TOUCH_RELEASED, NULL);

    if (create_bar)
    {
        gui_list_create_bar(_this, x, y, w, h);
    }
    return _this;
}

void gui_list_set_note_num(gui_list_t *list, uint16_t num)
{
    list->note_num = num;
    list->max_created_note_index = 0;
    list->last_created_note_index = 0;

    if (list->dir == HORIZONTAL)
    {
        list->total_length = list->note_num * (list->note_length + list->space) - list->space;
        list->total_length = (list->total_length < list->base.w) ? list->base.w : list->total_length;
    }
    else
    {
        list->total_length = list->note_num * (list->note_length + list->space) - list->space;
        list->total_length = (list->total_length < list->base.h) ? list->base.h : list->total_length;
    }

    if (list->bar)
    {
        list->need_update_bar = true;
    }

    gui_obj_t *obj = GET_BASE(list);
    if (obj->child_list.next != &obj->child_list)
    {
        gui_obj_child_free(obj);
    }
}

void gui_list_set_style(gui_list_t *list, LIST_STYLE style)
{
    list->style = style;
}

void gui_list_set_out_scope(gui_list_t *list, int16_t out_scope)
{
    list->out_scope = out_scope;
}

void gui_list_set_factor(gui_list_t *list, float factor)
{
    list->factor = factor;
}

void gui_list_set_auto_align(gui_list_t *list, bool auto_align)
{
    list->auto_align = auto_align;
}

void gui_list_set_inertia(gui_list_t *list, bool inertia)
{
    list->inertia = inertia;
}

void gui_list_set_offset(gui_list_t *list, int16_t offset)
{
    int temp = list->dir == HORIZONTAL ? list->base.w : list->base.h;
    int offset_min = temp - list->total_length - list->out_scope;
    int offset_max = list->out_scope;
    if (list->style == LIST_CARD)
    {
        offset_max = temp - list->note_length;
        offset_min -= list->card_stack_location;
    }
    else if (list->style == LIST_ZOOM)
    {
        int16_t center_padding = (temp - list->note_length) / 2;
        offset_max = center_padding + list->out_scope;
        offset_min = center_padding - (list->total_length - list->note_length) - list->out_scope;
    }
    int center_offset = 0;
    int safe_min = 0;
    int safe_max = 0;
    if (gui_list_safe_arc_range(list, &center_offset, &safe_min, &safe_max))
    {
        offset_min = safe_min;
        offset_max = safe_max;
    }
    if (!list->loop)
    {
        if (offset > offset_max)
        {
            offset = offset_max;
        }
        else if (offset < offset_min)
        {
            offset = offset_min;
        }
    }

    list->offset = offset;
    list->hold = offset;
}

void gui_list_set_bar_color(gui_list_t *list, gui_color_t color)
{
    list->bar_color = color;
}

void gui_list_set_card_stack_location(gui_list_t *list, int16_t location)
{
    list->card_stack_location = location;
}
void gui_list_set_circle_radius(gui_list_t *list, uint16_t radius)
{
    list->circle_radius = radius;
}

void gui_list_set_safe_area(gui_list_t *list, uint16_t radius, uint8_t min_scale_percent)
{
    list->safe_radius = radius;
    list->safe_min_scale = (min_scale_percent > 100u) ? 100u : min_scale_percent;
}

void gui_list_enable_loop(gui_list_t *list, bool loop)
{
    int16_t temp = list->dir == HORIZONTAL ? list->base.w : list->base.h;
    if (list->total_length <= temp || list->style == LIST_CARD || list->keep_note_alive)
    {
        gui_log("warning: list loop is disabled!!!\n");
        list->loop = false;
        return;
    }
    if (list->out_scope > 0)
    {
        list->out_scope = 0;
    }
    list->loop = loop;
}

void gui_list_enable_area_display(gui_list_t *list, bool enable)
{
    list->area_display = enable;
    if (list->bar)
    {
        gui_free(list->bar_data);
        gui_obj_tree_free(list->bar);
        gui_list_create_bar(list, list->base.x, list->base.y, list->base.w, list->base.h);
    }
}

void gui_list_keep_note_alive(gui_list_t *list, bool enable)
{
    if (list->loop)
    {
        gui_log("warning: keep note alive is disabled when list enables loop!!!\n");
        list->keep_note_alive = false;
        return;
    }
    list->keep_note_alive = enable;
}

/**
 * @brief Calculate the target offset for a given note index, considering style and boundaries.
 * @return The scroll distance to reach the target, or 0 if already at target.
 */
static int gui_list_calc_scroll_distance(gui_list_t *list, uint16_t note_index)
{
    int16_t grid_size = list->note_length + list->space;
    if (grid_size == 0) { return 0; }

    int16_t view_size = (list->dir == HORIZONTAL) ? list->base.w : list->base.h;

    /* Calculate target offset to bring the note into view */
    int target_offset = -(note_index * grid_size);

    if (list->style == LIST_ZOOM)
    {
        int16_t center_padding = (view_size - list->note_length) / 2;
        target_offset = center_padding - (note_index * grid_size);
    }
    else if (list->style == LIST_CARD)
    {
        target_offset = view_size - list->note_length - (note_index * grid_size);
    }

    if (list->loop)
    {
        /* Loop mode: pick the shortest path around the ring.
         * Ring circumference = note_num * grid_size (includes consistent spacing
         * between all adjacent notes, including the last-to-first gap).
         * This differs from total_length which omits the trailing space. */
        int ring = list->note_num * grid_size;
        int direct = target_offset - list->offset;
        int alt = (direct > 0) ? (direct - ring) : (direct + ring);
        return (abs(alt) < abs(direct)) ? alt : direct;
    }
    else
    {
        /* Non-loop: clamp target to valid scroll boundaries */
        int hard_min, hard_max;
        if (list->style == LIST_ZOOM)
        {
            int16_t center_padding = (view_size - list->note_length) / 2;
            hard_max = center_padding;
            hard_min = center_padding - (list->total_length - list->note_length);
        }
        else if (list->style == LIST_CARD)
        {
            hard_min = view_size - list->total_length - list->card_stack_location;
            hard_max = view_size - list->note_length;
        }
        else
        {
            hard_min = view_size - list->total_length;
            hard_max = 0;
        }
        if (target_offset > hard_max) { target_offset = hard_max; }
        if (target_offset < hard_min) { target_offset = hard_min; }
        return target_offset - list->offset;
    }
}

void gui_list_scroll_to_note(gui_list_t *list, uint16_t note_index)
{
    if (note_index >= list->note_num) { return; }

    /* Normalize loop offset before distance calculation to prevent drift */
    gui_list_wrap_loop_offset(list);

    int distance = gui_list_calc_scroll_distance(list, note_index);
    if (distance == 0) { return; }

    /* Timer approach: animate directly toward exact target offset.*/
    /* No inertia or auto_align needed: exponential ease in inertia_motion*/
    /* drives offset to scroll_target pixel-perfectly. */
    list->scroll_target = list->offset + distance;
    list->scroll_to_active = true;
    list->inertia = false;
    list->speed = 0;
    gui_fb_change();
}

void gui_list_jump_to_note(gui_list_t *list, uint16_t note_index)
{
    if (note_index >= list->note_num) { return; }

    /* Normalize loop offset before calculation to prevent drift */
    gui_list_wrap_loop_offset(list);

    int distance = gui_list_calc_scroll_distance(list, note_index);
    if (distance == 0) { return; }

    /* Set offset directly: no animation */
    list->offset += distance;
    list->hold = list->offset;
    list->scroll_to_active = false;
    list->inertia = false;
    list->speed = 0;

    /* Normalize loop offset after jump (also updates hold) */
    gui_list_wrap_loop_offset(list);

    gui_fb_change();
}

uint16_t gui_list_get_current_note_index(gui_list_t *list)
{
    int16_t grid_size = list->note_length + list->space;
    if (grid_size == 0) { return 0; }

    int16_t view_size = (list->dir == HORIZONTAL) ? list->base.w : list->base.h;

    /* Reverse the target_offset formula: offset = style_base - index * grid_size
     * => index = (style_base - offset) / grid_size */
    int style_base = 0;
    if (list->style == LIST_ZOOM)
    {
        style_base = (view_size - list->note_length) / 2;
    }
    else if (list->style == LIST_CARD)
    {
        style_base = view_size - list->note_length;
    }

    /* Round to nearest note index using floor division.
     * C integer division truncates toward zero; we need floor for correct
     * rounding when offset is positive (negative raw_pos). */
    int shifted = style_base - list->offset + grid_size / 2;
    int index = shifted / grid_size;
    if (shifted < 0 && (shifted % grid_size) != 0)
    {
        index--;
    }

    if (list->loop)
    {
        index = index % list->note_num;
        if (index < 0) { index += list->note_num; }
    }
    else
    {
        if (index < 0) { index = 0; }
        if (index >= list->note_num) { index = list->note_num - 1; }
    }

    return (uint16_t)index;
}

void gui_list_enable_scroll(gui_list_t *list, bool enable)
{
    list->enable_scroll = enable;
}
