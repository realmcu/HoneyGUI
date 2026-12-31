/*
 * Copyright (c) 2026, Realtek Semiconductor Corporation
 *
 * SPDX-License-Identifier: MIT
 */

#include "gui_dirty_region.h"
#include "def_fb.h"
#include "gui_api.h"
#include "gui_fb.h"
#include "gui_obj.h"
#include <string.h>

/*============================================================================*
 *                         Private Variables
 *============================================================================*/

/** Global dirty region manager instance */
static gui_dirty_region_manager_t g_dirty_mgr =
{
    .count = 0,
    .full_refresh = false,
};

/** Dirty region optimization enable flag */
static bool s_dirty_region_enabled = true;

/*============================================================================*
 *                         Private Functions
 *============================================================================*/

/**
 * @brief Check if two rectangles overlap or are adjacent
 *
 * @param a Rectangle A
 * @param b Rectangle B
 * @return true if overlapping or adjacent, false if separated
 */
static bool rects_overlap_or_adjacent(const gui_rect_t *a, const gui_rect_t *b)
{
    // Return false if rectangles are completely separated (with gap)
    // Otherwise considered overlapping or adjacent
    return !(a->x2 < b->x1 - 1 ||
             a->x1 > b->x2 + 1 ||
             a->y2 < b->y1 - 1 ||
             a->y1 > b->y2 + 1);
}

static bool rect_is_valid(const gui_rect_t *rect)
{
    return (rect->x1 <= rect->x2) && (rect->y1 <= rect->y2);
}

/**
 * @brief Merge two rectangles (compute bounding box)
 *
 * @param a Rectangle A (result stored here)
 * @param b Rectangle B
 */
static void merge_rects(gui_rect_t *a, const gui_rect_t *b)
{
    a->x1 = _UI_MIN(a->x1, b->x1);
    a->y1 = _UI_MIN(a->y1, b->y1);
    a->x2 = _UI_MAX(a->x2, b->x2);
    a->y2 = _UI_MAX(a->y2, b->y2);
}

/**
 * @brief Clip rectangle to screen bounds
 *
 * @param rect Input/output rectangle
 * @param screen_width Screen width
 * @param screen_height Screen height
 * @return true if rectangle is valid, false if outside screen
 */
static bool clip_rect_to_screen(gui_rect_t *rect, int16_t screen_width, int16_t screen_height)
{
    rect->x1 = _UI_MAX(0, rect->x1);
    rect->y1 = _UI_MAX(0, rect->y1);
    rect->x2 = _UI_MIN(rect->x2, screen_width - 1);
    rect->y2 = _UI_MIN(rect->y2, screen_height - 1);

    // Check if still valid after clipping
    return (rect->x1 <= rect->x2) && (rect->y1 <= rect->y2);
}

/* FNV-1a. A byte sum would miss a turn that only swaps sine and cosine. */
static uint32_t matrix_hash(const gui_matrix_t *matrix)
{
    const uint8_t *p = (const uint8_t *)matrix;
    uint32_t hash = 2166136261u;

    for (size_t i = 0; i < sizeof(*matrix); i++)
    {
        hash = (hash ^ p[i]) * 16777619u;
    }
    return hash;
}

/*============================================================================*
 *                         Public Functions
 *============================================================================*/

void gui_dirty_region_enable(bool enable)
{
    s_dirty_region_enabled = enable;
    if (!enable)
    {
        /* When disabling, clear all dirty regions and force full refresh */
        g_dirty_mgr.count = 0;
        g_dirty_mgr.full_refresh = true;
    }
}

bool gui_dirty_region_is_enabled(void)
{
    return s_dirty_region_enabled;
}

void gui_dirty_set_region(const gui_rect_t *rect)
{
    if (rect == NULL || g_dirty_mgr.drawing)
    {
        return;
    }

    /* When dirty region optimization is disabled, force full refresh */
    if (!s_dirty_region_enabled)
    {
        g_dirty_mgr.full_refresh = true;
        return;
    }

    // Get screen dimensions
    gui_dispdev_t *dc = gui_get_dc();
    if (dc == NULL)
    {
        return;
    }

    // 1. Clip to screen bounds, on a copy: callers pass last_render_rect
    gui_rect_t clip = *rect;
    if (!clip_rect_to_screen(&clip, dc->screen_width, dc->screen_height))
    {
        // Rectangle is empty or completely outside screen, ignore
        return;
    }

    // 2. Try to merge with existing dirty regions
    for (uint16_t i = 0; i < g_dirty_mgr.count; i++)
    {
        if (rects_overlap_or_adjacent(&clip, &g_dirty_mgr.regions[i]))
        {
            merge_rects(&g_dirty_mgr.regions[i], &clip);
            return;
        }
    }

    // 3. Cannot merge, check for overflow
    if (g_dirty_mgr.count >= GUI_MAX_DIRTY_REGIONS)
    {
        // Exceeds maximum count, fall back to full screen refresh
        g_dirty_mgr.full_refresh = true;
        return;
    }

    // 4. Add as new dirty region
    g_dirty_mgr.regions[g_dirty_mgr.count] = clip;
    g_dirty_mgr.count++;
}

gui_dirty_region_manager_t *gui_dirty_region_get_manager(void)
{
    return &g_dirty_mgr;
}

void gui_dirty_region_clear(void)
{
    g_dirty_mgr.count = 0;
    g_dirty_mgr.full_refresh = false;
    g_dirty_mgr.backdrop = false;
    g_dirty_mgr.drawing = false;
}

void gui_obj_set_dirty(void *obj)
{
    /* Some widgets edit a child while drawing, gui_stream swaps its image source
     * there. This frame already shows the edit, asking for another would go on
     * forever. */
    if (obj == NULL || g_dirty_mgr.drawing)
    {
        return;
    }
    ((gui_obj_t *)obj)->dirty = 1;
}

void gui_obj_track_dirty_region(void *o)
{
    gui_obj_t *obj = (gui_obj_t *)o;
    gui_rect_t last = obj->last_render_rect;
    gui_rect_t *now = &obj->last_render_rect;
    /* Not every widget notices that a parent has faded. */
    bool dirty = obj->dirty || obj->last_opacity != obj->opacity_value;

    obj->dirty = 0;
    obj->last_opacity = obj->opacity_value;
    if (!obj->active)
    {
        *now = (gui_rect_t) {0, 0, -1, -1};
    }
    else if (obj->has_render_rect_cb)
    {
        obj->obj_cb(obj, OBJ_RENDER_RECT);
    }
    else
    {
        int16_t x, y, w, h;
        gui_obj_get_area(obj, &x, &y, &w, &h);
        *now = (gui_rect_t) {x, y, x + w - 1, y + h - 1};
        if (obj->has_process_cb)
        {
            /* A turn or a flip can leave the bounding box as it was. */
            uint32_t matrix = matrix_hash(obj->matrix);
            dirty = dirty || matrix != obj->last_matrix;
            obj->last_matrix = matrix;
        }
    }

    if (obj->active && obj->extension_process_enabled)
    {
        gui_dirty_region_use_backdrop();
    }

    bool same = memcmp(&last, now, sizeof(last)) == 0;
    if (same && (!dirty || !rect_is_valid(now)))
    {
        return;
    }

    if (obj->has_render_rect_cb)
    {
        gui_dirty_set_region(&last);
        gui_dirty_set_region(now);
    }
    else if (obj->has_process_cb || obj->extension_process_enabled)
    {
        gui_request_full_refresh(); /* Not migrated: what it paints is unknown. */
    }
    else if (rect_is_valid(&last) && rect_is_valid(now) &&
             ((last.x2 - last.x1) != (now->x2 - now->x1) || (last.y2 - last.y1) != (now->y2 - now->y1)))
    {
        /* A pure container paints nothing and its children are tracked one by
         * one, but its size may clip them. */
        gui_request_full_refresh();
    }
}

void gui_dirty_region_use_backdrop(void)
{
    g_dirty_mgr.backdrop = true;
}

void gui_request_full_refresh(void)
{
    if (!g_dirty_mgr.drawing)
    {
        g_dirty_mgr.full_refresh = true;
    }
}
