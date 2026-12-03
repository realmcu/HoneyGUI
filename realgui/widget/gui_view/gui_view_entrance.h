/*
 * Copyright (c) 2026, Realtek Semiconductor Corporation
 *
 * SPDX-License-Identifier: MIT
 */

/*============================================================================*
 *               Define to prevent recursive inclusion
 *============================================================================*/
#ifndef __GUI_VIEW_ENTRANCE_H__
#define __GUI_VIEW_ENTRANCE_H__
#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================*
 *                        Header Files
 *============================================================================*/
#include <stdint.h>
#include <stdbool.h>
#include "guidef.h"
#include "gui_obj.h"
#include "gui_view.h"

/*============================================================================*
 *                           Constants
 *============================================================================*/
#define GUI_VIEW_ENTRANCE_DURATION_MS       800     /* Default unit duration, ms, 1..65535. */
#define GUI_VIEW_ENTRANCE_STAGGER_MS        52      /* Default gap between units, ms, 0..65535. */
#define GUI_VIEW_ENTRANCE_BOUNCE            80      /* Default bounce strength, 0..100. */

/*============================================================================*
 *                         Types
 *============================================================================*/
/* gui_view_entrance_style_t enum start*/
/** @brief Entrance motion style of the children. */
typedef enum
{
    GUI_VIEW_ENTRANCE_FROM_BOTTOM = 0, ///< Cards rise from below, the bottom row first.
    GUI_VIEW_ENTRANCE_FROM_TOP,        ///< Cards drop from above, the top row first.
    GUI_VIEW_ENTRANCE_FROM_LEFT,       ///< Cards slide in from the left.
    GUI_VIEW_ENTRANCE_FROM_RIGHT,      ///< Cards slide in from the right.
    GUI_VIEW_ENTRANCE_FROM_CENTER,     ///< Cards fly out of the view center, delay by distance.
    GUI_VIEW_ENTRANCE_RISE,            ///< Small vertical rise, no bounce, no tilt.
    GUI_VIEW_ENTRANCE_POP,             ///< Scale pop in place, no translation.
    GUI_VIEW_ENTRANCE_SPIN,            ///< Short slide in while spinning about 55 degrees.
    GUI_VIEW_ENTRANCE_CASCADE,         ///< Drop from above in a diagonal wave (row + column).
} gui_view_entrance_style_t;
/* gui_view_entrance_style_t enum end*/

/* gui_view_entrance_options start*/
/**
 * @brief Tunables of one entrance, see gui_view_entrance_set_options().
 *
 * The struct carries the whole set. duration_ms and fade_ms fall back to their
 * default on 0, offset_ratio on a negative value; every other field is taken
 * as written, so stagger_ms 0 starts all units together and bounce 0 drops the
 * rebound and the tilt.
 *
 * Start from GUI_VIEW_ENTRANCE_OPTIONS_DEFAULT when only one or two fields
 * have to change.
 */
typedef struct
{
    uint16_t duration_ms;   /* One unit, 0: 800. */
    uint16_t stagger_ms;    /* Base gap, 0: all units start together. */
    uint16_t fade_ms;       /* 0: the default of the style. */
    float    offset_ratio;  /* < 0: the default of the style. */
    uint8_t  bounce;        /* Rebound strength 0..100, above 100 is clamped. */
    uint8_t  fade;          /* 0: no fade, the units only move. */
    uint8_t  auto_replay;   /* 0: play once, use restart() to replay. */
} gui_view_entrance_options_t;

/**
 * @brief Starter for a partial gui_view_entrance_options_t.
 *
 * @hideinitializer
 */
// *INDENT-OFF*
#define GUI_VIEW_ENTRANCE_OPTIONS_DEFAULT               \
    {                                                   \
        .duration_ms  = GUI_VIEW_ENTRANCE_DURATION_MS,  \
        .stagger_ms   = GUI_VIEW_ENTRANCE_STAGGER_MS,   \
        .fade_ms      = 0,                              \
        .offset_ratio = -1.0f,                          \
        .bounce       = GUI_VIEW_ENTRANCE_BOUNCE,       \
        .fade         = 1,                              \
        .auto_replay  = 1,                              \
    }
// *INDENT-ON*
/* gui_view_entrance_options end*/

/** @brief Entrance handle (opaque). */
typedef struct gui_view_entrance gui_view_entrance_t;

/*============================================================================*
 *                         Functions
 *============================================================================*/
/**
 * @brief Create an entrance container in a view.
 *
 * The container covers the whole view. Put the widgets of the page in groups
 * created by gui_view_entrance_group_create(); nothing else has to be
 * registered. The entrance plays by itself as soon as the view is shown.
 *
 * Every direct child of the container is one animation unit: it moves, turns,
 * scales and fades as a whole, together with everything created inside it.
 *
 * The fade goes through the opacity of the direct child, which a group passes
 * on to its children. A leaf widget used as a direct child (image, text,
 * rect...) moves but does not fade, so put it in a group.
 *
 * One card is one group: its texts and icons belong inside it, and a group
 * cannot be nested in another group.
 *
 * At most 16 direct children are animated (a build may lower the cap with
 * -DGUI_VIEW_ENTRANCE_MAX_UNITS), the others are shown without any motion. A
 * child created after the entrance has started joins the next restart /
 * replay. The container is released with the view, there is no destroy call.
 * Several containers can live in one view.
 *
 * @param view  Target view.
 * @param name  Object name of the container.
 * @param style Motion style.
 * @return Entrance container, NULL on failure.
 */
gui_view_entrance_t *gui_view_entrance_create(gui_view_t *view, const char *name,
                                              gui_view_entrance_style_t style);

/**
 * @brief Create one group in the container and return it.
 *
 * A group is one animation unit: it moves, turns, scales and fades as a whole,
 * together with everything created inside it. It is a plain object, it only
 * groups its children and forwards its opacity and matrix to them, it does not
 * paint anything itself. Touch events are enabled on it every frame, so
 * gui_obj_add_event_cb() on the returned object works like on a window.
 *
 * @param e    Entrance handle.
 * @param name Object name.
 * @param x    Left edge, relative to the container.
 * @param y    Top edge, relative to the container.
 * @param w    Width, the rotation pivot is the center of this box.
 * @param h    Height, see w.
 * @return Group object, NULL on failure.
 */
gui_obj_t *gui_view_entrance_group_create(gui_view_entrance_t *e, const char *name,
                                          int16_t x, int16_t y, int16_t w, int16_t h);

/**
 * @brief Give one group its own motion style, overriding the page style.
 *
 * Only the motion of this group changes. The play order and the stagger stay
 * with the page style, so a group set to fromCenter keeps the delay the page
 * style gives it, and a group set to fromBottom does not become the first one
 * to move.
 *
 * Duration, bounce, the fade switch, the stagger and the replay stay with the
 * page. A fade duration or an offset ratio only configured on the page applies
 * to every group; when they are left at their default, the effective style of
 * the group picks its own.
 *
 * The group has to come from gui_view_entrance_group_create() and still belong
 * to its container. The change applies from the next run, it never jumps while
 * the entrance is playing.
 *
 * @param group Group object.
 * @param style Motion style, cascade is not allowed here, it is a page level
 *              choreography.
 * @return true on success.
 */
bool gui_view_entrance_group_set_style(gui_obj_t *group, gui_view_entrance_style_t style);

/**
 * @brief Drop the style override of one group, it follows the page again.
 *
 * Setting the group to the page style is not the same: that freezes the style
 * the page has now, this makes the group follow later set_style() calls.
 *
 * @param group Group object.
 * @return true on success.
 */
bool gui_view_entrance_group_reset_style(gui_obj_t *group);

/**
 * @brief Change the motion style of the whole page.
 * @param e      Entrance container.
 * @param style  New style.
 * @return true on success. Applies from the next run, use restart() to replay
 *         the entrance right away.
 */
bool gui_view_entrance_set_style(gui_view_entrance_t *e, gui_view_entrance_style_t style);

/**
 * @brief Replace the tunables of an entrance.
 *
 * The struct is written by the caller as a whole, so pick the current set and
 * change the fields you need:
 *
 *     gui_view_entrance_options_t opt = GUI_VIEW_ENTRANCE_OPTIONS_DEFAULT;
 *     opt.duration_ms = 600;
 *     gui_view_entrance_set_options(e, &opt);
 *
 * The stagger is a base value, not always the exact gap: the styles scale it
 * (rise and pop use 0.6x, fromCenter scales it by the distance the child
 * travels, cascade multiplies it by the row + column index of the child).
 *
 * The bounce is how far a unit goes past its final pose before it settles: 0
 * lands without any rebound, 100 plays the full amount of the style, in
 * between scales it. The amount belongs to the style, not to this struct: a
 * short travel still rebounds by pixels and a card pops on its own size. The
 * landing takes less of the duration as the bounce grows, the rest of the run
 * is the rebound, so a unit always ends where it belongs, with no jump on the
 * last frame. The four directions, fromCenter and pop derive their start tilt
 * from it as well. 0 drops both the rebound and every start tilt or rotation,
 * so pop degenerates into a plain scale in and spin into a plain slide.
 *
 * The offset ratio is how far a child starts from its final position:
 *
 *     start_center = final_center + (origin - final_center) * ratio
 *
 * ratio 0 starts exactly at the final position, 1 exactly at the origin, and
 * values above 1 start further away (the child may begin off screen). The
 * origin of each style, in view coordinates:
 *
 *     fromBottom   (W/2, 1.3H)      fromTop    (W/2, -0.3H)
 *     fromLeft     (-0.3W, H/2)     fromRight  (1.3W, H/2)
 *     fromCenter   (W/2, H/2)
 *     spin         0.15 W outside the nearer side edge, same y as the child
 *
 * rise, pop and cascade have no origin and ignore this value. The resulting
 * offset is clamped to 4 * (W + H).
 *
 * auto_replay is read when the view is shown, so it takes effect immediately;
 * every other field applies from the next run.
 *
 * @param e   Entrance container.
 * @param opt New set, NULL to restore every default.
 * @return true on success. A non-finite offset ratio, or one above 8, is
 *         rejected and nothing is changed.
 */
bool gui_view_entrance_set_options(gui_view_entrance_t *e,
                                   const gui_view_entrance_options_t *opt);

/**
 * @brief Read the tunables of an entrance, to change one field of them.
 *
 *     gui_view_entrance_options_t opt;
 *     gui_view_entrance_get_options(e, &opt);
 *     opt.duration_ms = 600;
 *     gui_view_entrance_set_options(e, &opt);
 *
 * @param e   Entrance container.
 * @param opt Receives the set currently in use, untouched on failure.
 * @return true on success.
 */
bool gui_view_entrance_get_options(const gui_view_entrance_t *e,
                                   gui_view_entrance_options_t *opt);

/**
 * @brief Jump to the end of the animation.
 *
 * Called before the first frame (for example in on_switch_in) it skips the
 * entrance of this switch-in.
 *
 * @param e Entrance container.
 */
void gui_view_entrance_finish(gui_view_entrance_t *e);

/**
 * @brief Replay the animation from its start pose with the current settings.
 *
 * The direct children are collected again, so a child added since the last run
 * joins this one.
 *
 * @param e Entrance container.
 * @return true on success.
 */
bool gui_view_entrance_restart(gui_view_entrance_t *e);

/**
 * @brief Tell whether the entrance still owes a run: created but not started
 *        yet, waiting for the switch to finish, or currently playing.
 * @param e Entrance container.
 * @return false only once the run is over.
 */
bool gui_view_entrance_is_running(const gui_view_entrance_t *e);

#ifdef __cplusplus
}
#endif
#endif /* __GUI_VIEW_ENTRANCE_H__ */
