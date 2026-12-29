/*
 * Copyright (c) 2026, Realtek Semiconductor Corporation
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef __GUI_DIRTY_REGION_H__
#define __GUI_DIRTY_REGION_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>
#include "def_type.h"

/*============================================================================*
 *                         Constants
 *============================================================================*/

/** Maximum number of dirty regions */
#define GUI_MAX_DIRTY_REGIONS 16

/*============================================================================*
 *                         Types
 *============================================================================*/

/**
 * @brief Dirty region manager structure
 */
typedef struct
{
    gui_rect_t regions[GUI_MAX_DIRTY_REGIONS];  ///< Array of dirty rectangles
    uint16_t count;                              ///< Current number of dirty regions
    bool full_refresh;                           ///< Whether full screen refresh is needed
    bool backdrop;                               ///< A visible object reads the pixels below it (blur)
    bool drawing;                                ///< A frame is being drawn, refresh requests are dropped
} gui_dirty_region_manager_t;

/*============================================================================*
 *                         Functions
 *============================================================================*/

/**
 * @brief Enable or disable dirty region optimization
 *
 * When disabled, forces full screen refresh every frame.
 * When enabled, only dirty regions are re-rendered.
 *
 * @param enable true to enable dirty region optimization, false to force full refresh
 */
void gui_dirty_region_enable(bool enable);

/**
 * @brief Check if dirty region optimization is enabled
 *
 * @return true if enabled, false if disabled (full refresh mode)
 */
bool gui_dirty_region_is_enabled(void);

/**
 * @brief Mark a rectangular area as dirty (needs redraw)
 *
 * @param rect Rectangle area to redraw (in screen coordinates), ignored when empty
 * @note Automatically clips to screen bounds
 * @note Overlapping or adjacent rectangles are automatically merged
 * @note Falls back to full screen refresh when exceeding max dirty regions
 */
void gui_dirty_set_region(const gui_rect_t *rect);

/**
 * @brief Get the dirty region manager instance
 *
 * @return Pointer to dirty region manager
 */
gui_dirty_region_manager_t *gui_dirty_region_get_manager(void);

/**
 * @brief Clear all dirty regions (typically called at frame end)
 */
void gui_dirty_region_clear(void);

/**
 * @brief Mark an object as dirty (its pixels changed)
 *
 * Replaces direct gui_fb_change() calls in widgets. gui_obj_track_dirty_region() turns the
 * flag into regions once per frame, after every prepare callback and timer has run.
 * Ignored while a frame is being drawn, like gui_fb_change().
 *
 * @param obj Object pointer (gui_obj_t *), typed as void * to avoid header cycle
 * @note Has no effect on a pure container, which paints no pixels itself. Call
 *       gui_fb_change() when a container changes how its children are drawn.
 */
void gui_obj_set_dirty(void *obj);

/**
 * @brief Compare an object with what it painted last frame and register the difference
 *
 * Objects that do not report their painted area fall back to a full refresh.
 *
 * @param obj Object pointer (gui_obj_t *), typed as void * to avoid header cycle
 */
void gui_obj_track_dirty_region(void *obj);

/**
 * @brief Declare that a visible object reads the pixels below it (blur)
 *
 * Such an object cannot be redrawn in part, so the frame is refreshed in full.
 */
void gui_dirty_region_use_backdrop(void);

/**
 * @brief Request a full-screen refresh on next frame
 *
 * For system paths that have no specific widget context (display on, server
 * init, etc.). Sets full_refresh=true, which also makes the next frame draw.
 */
void gui_request_full_refresh(void);

#ifdef __cplusplus
}
#endif

#endif /* __GUI_DIRTY_REGION_H__ */
