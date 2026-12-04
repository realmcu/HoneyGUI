/*
 * Copyright (c) 2026, Realtek Semiconductor Corporation
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file gui_scribble.h
 * @brief Dot-matrix handwriting pad in the style of Apple Watch Scribble.
 *
 * The pad shows a static grid of dim dots. Touch strokes light up nearby
 * dots with a soft falloff, brightest under the finger. Stroke points are
 * recorded so a recognizer can consume them when the input is committed.
 */

#ifndef __GUI_SCRIBBLE_H__
#define __GUI_SCRIBBLE_H__

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================*
 *                        Header Files
 *============================================================================*/
#include "guidef.h"
#include "gui_obj.h"
#include "gui_img.h"

/*============================================================================*
 *                         Types
 *============================================================================*/

/** One recorded touch sample, in widget-local pixels. */
typedef struct gui_scribble_point
{
    int16_t  x;
    int16_t  y;
    uint16_t stroke;    /**< 0-based stroke index within the current input. */
    uint16_t reserved;
    uint32_t t_ms;      /**< gui_ms_get() timestamp of the sample. */
} gui_scribble_point_t;

typedef struct gui_scribble gui_scribble_t;

/** Called once when the input is committed, before the ink fades out. */
typedef void (*gui_scribble_cb_t)(gui_scribble_t *scribble, void *user_data);

typedef enum
{
    GUI_SCRIBBLE_IDLE,      /**< No ink on the pad. */
    GUI_SCRIBBLE_DRAWING,   /**< A stroke is in progress. */
    GUI_SCRIBBLE_WAITING,   /**< Ink present, waiting for more strokes. */
    GUI_SCRIBBLE_FADING,    /**< Input committed, ink fading out. */
} gui_scribble_state_t;

struct gui_scribble
{
    gui_obj_t base;

    gui_img_t *grid_img;
    gui_img_t *ink_img;
    uint8_t *grid_buf;          /**< A8 image (header + pixels), lower heap. */
    uint8_t *ink_buf;           /**< A8 image (header + pixels), lower heap. */
    uint8_t *level;             /**< Per-cell ink brightness, cols * rows. */
    uint16_t *dist16;           /**< Pixel distance to cell center, 1/16 px. */

    gui_scribble_point_t *points;
    uint16_t point_count;
    uint16_t point_cap;
    uint16_t stroke_count;

    uint16_t cols;
    uint16_t rows;
    uint16_t origin_x;          /**< Grid offset that centers the cells. */
    uint16_t origin_y;
    uint8_t pitch;              /**< Cell size in pixels. */
    uint8_t brush_radius;       /**< Falloff radius in pixels. */
    uint16_t grid_r16;          /**< Grid dot radius, 1/16 px. */
    uint16_t ink_r_min16;       /**< Ink dot radius at the lowest level. */
    uint16_t ink_r_max16;       /**< Ink dot radius at full level. */

    gui_scribble_state_t state;
    int16_t last_x;
    int16_t last_y;
    uint32_t release_ms;
    uint32_t fade_start_ms;
    uint32_t commit_idle_ms;    /**< 0 keeps the ink until cleared. */
    uint32_t fade_ms;
    gui_scribble_cb_t commit_cb;
    void *commit_user_data;

    bool dirty;
    uint16_t dirty_x1;
    uint16_t dirty_y1;
    uint16_t dirty_x2;
    uint16_t dirty_y2;
};

/*============================================================================*
 *                         Functions
 *============================================================================*/

/**
 * @brief Create a scribble pad.
 *
 * Both A8 layers (w * h bytes each) and the point log come from the lower
 * heap (PSRAM); allocation failure asserts.
 *
 * @param parent Parent widget.
 * @param name Widget name.
 * @param x X position relative to the parent.
 * @param y Y position relative to the parent.
 * @param w Width in pixels, must be positive.
 * @param h Height in pixels, must be positive.
 * @param pitch Dot spacing in pixels, clamped to 4..32.
 * @return The new widget.
 */
gui_scribble_t *gui_scribble_create(void *parent, const char *name,
                                    int16_t x, int16_t y, int16_t w, int16_t h,
                                    uint8_t pitch);

/**
 * @brief Set the grid and ink colors.
 *
 * @param grid_argb Color of the idle dots, 0xAARRGGBB.
 * @param ink_argb Color of lit dots, 0xAARRGGBB. Keep alpha at 0xFF: the
 *                 RGB565 fast path ignores it while other formats apply it.
 */
void gui_scribble_set_color(gui_scribble_t *scribble, uint32_t grid_argb, uint32_t ink_argb);

/**
 * @brief Set the brush falloff radius; affects strokes drawn afterwards.
 *
 * @param radius Radius in pixels, at least the dot pitch.
 */
void gui_scribble_set_brush(gui_scribble_t *scribble, uint8_t radius);

/**
 * @brief Configure automatic commit after the user stops writing.
 *
 * @param idle_ms Time after the last release before committing; 0 disables.
 * @param fade_ms Fade-out duration after commit; 0 clears immediately.
 * @param cb Optional commit callback; the point log is still valid inside it.
 * @param user_data Passed to cb.
 */
void gui_scribble_set_commit(gui_scribble_t *scribble, uint32_t idle_ms, uint32_t fade_ms,
                             gui_scribble_cb_t cb, void *user_data);

/**
 * @brief Remove all ink and recorded points.
 */
void gui_scribble_clear(gui_scribble_t *scribble);

/**
 * @brief Get the recorded points of the current input.
 *
 * @param count Receives the number of points.
 * @return Point array, valid until the next clear or commit fade end.
 */
const gui_scribble_point_t *gui_scribble_get_points(gui_scribble_t *scribble, uint16_t *count);

/**
 * @brief Get the number of strokes in the current input.
 */
uint16_t gui_scribble_get_stroke_count(gui_scribble_t *scribble);

/**
 * @brief Get the current input state.
 */
gui_scribble_state_t gui_scribble_get_state(gui_scribble_t *scribble);

#ifdef __cplusplus
}
#endif

#endif /* __GUI_SCRIBBLE_H__ */
