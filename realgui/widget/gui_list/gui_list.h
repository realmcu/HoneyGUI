/*
 * Copyright (c) 2026, Realtek Semiconductor Corporation
 *
 * SPDX-License-Identifier: MIT
 */

/*============================================================================*
 *               Define to prevent recursive inclusion
 *============================================================================*/
#ifndef __GUI_LIST_H__
#define __GUI_LIST_H__
#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================*
 *                        Header Files
 *============================================================================*/
#include "guidef.h"
#include "gui_fb.h"
#include "gui_obj.h"
#include "gui_matrix.h"
#include "gui_img.h"

/*============================================================================*
 *                         Types
 *============================================================================*/
/* LIST_STYLE enum start*/
typedef enum
{
    LIST_CLASSIC = 0,      ///< Classic list.
    LIST_CIRCLE,           ///< Circle list (sagitta offset only).
    LIST_ZOOM,             ///< Zoom center list.
    LIST_CARD,             ///< Stack like card.
    LIST_FADE,             ///< Fade in.
    LIST_FAN,              ///< Rotate like fan.
    LIST_HELIX,            ///< Rotate like helix.
    LIST_CURL,             ///< Rotate curly.
    LIST_CIRCLE_ARC,       ///< Circle sagitta + edge scale/fade.
    LIST_ROUND_ARC,        ///< Round arc: quadratic lateral shift + edge scale/fade.
    LIST_SAFE_ARC,         ///< Geometric scale keeping each note box inside the round safe circle.
} LIST_STYLE;

/* LIST_STYLE enum end*/

typedef enum
{
    VERTICAL    = 0,
    HORIZONTAL  = 1,
} LIST_DIR;

/** @brief List Structure. */
typedef struct gui_list
{
    gui_obj_t base;
    uint32_t dir             : 1; // 0:vertical, 1:horizontal.
    uint32_t style           : 4; // List style.
    uint32_t auto_align      : 1; // Automatic alignment of notes.
    uint32_t inertia         : 1; // Enable inertia effect while tp released.
    uint32_t loop            : 1; // Enable loop effect.
    uint32_t need_update_bar : 1;
    uint32_t note_num        : 8; // number of whole notes.
    uint32_t space           : 8;
    uint32_t area_display    : 1; // 0:disable area display, 1:enable area display.
    uint32_t keep_note_alive  : 1;
    uint32_t scroll_to_active : 1; // Programmatic scroll-to animation active.
    uint32_t enable_scroll    : 1; // Whether to enable scroll, default is true.

    uint16_t circle_radius;    // Circle radius. Only support CIRCLE style.

    uint16_t note_length;        // List note length.
    int16_t speed;
    int16_t record[5];
    float factor;                // (0~1.0] Deceleration factor, defaults to 0.05.

    int offset;                  // offset = hold + tp_delta, when sliding.
    int hold;
    int scroll_target;           // Target offset for programmatic scroll-to animation.
    int total_length;
    int16_t out_scope;           // Out scope of list. Don't support CARD style.
    int16_t card_stack_location; // The distance from stack location to the screen bottom. Only support CARD style.

    int16_t max_created_note_index; // Max index of the created notes.
    int16_t last_created_note_index; // Index of the last created note.
    void (* note_design)(gui_obj_t *obj, void *param);
    void *design_param;

    gui_img_t *bar;
    void *bar_data;
    gui_color_t bar_color;

    uint8_t checksum;
    uint8_t safe_min_scale;    // Minimum scale in percent; below it notes fade out. Only support SAFE_ARC style.
    uint16_t safe_radius;      // Screen-centered safe circle radius. Only support SAFE_ARC style.
} gui_list_t;

/** @brief List Note Structure. */
typedef struct gui_list_note
{
    gui_obj_t base;
    int start_x;
    int start_y;
    int t_x;
    int t_y;
    uint16_t animate_cnt;
    bool is_speed_positive;   // To judge move direction.

    int16_t index;            // Index of the note in the list.
} gui_list_note_t;

/*============================================================================*
 *                         Constants
 *============================================================================*/


/*============================================================================*
 *                         Macros
 *============================================================================*/
#define GUI_MAX_SPEED 50
#define GUI_MIN_SPEED 10
#define LIST_TAB_ANIMATE_MAX 15
#define LIST_BAR_WIDTH 5
/*============================================================================*
 *                         Variables
 *============================================================================*/


/*============================================================================*
 *                         Functions
 *============================================================================*/

/**
 * @brief Create a list widget.
 * @param parent Father widget it nested in.
 * @param name Name of the widget.
 * @param x X-axis coordinate relative to parent widget.
 * @param y Y-axis coordinate relative to parent widget.
 * @param w Width.
 * @param h Height.
 * @param note_length Length of each note.
 * @param space Space of each note.
 * @param dir Direction of the list.
 * @param note_design Note design callback function.
 * @param design_param Design parameter.
 * @param create_bar Whether to create a bar.
 * @return Widget object pointer.
 */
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
                            bool        create_bar);

/**
 * @brief Set list moving style.
 * @param list Pointer to the list widget.
 * @param style Moving style of the list.
 */
void gui_list_set_style(gui_list_t *list, LIST_STYLE style);

/**
 * @brief Set list deceleration factor, which defaults to 0.05.
 * @param list Pointer to the list widget.
 * @param factor Deceleration factor.
 */
void gui_list_set_factor(gui_list_t *list, float factor);

/**
 * @brief Set list offset, can be used to change list initial position.
 * @param list Pointer to the list widget.
 * @param offset List offset.
 */
void gui_list_set_offset(gui_list_t *list, int16_t offset);

/**
 * @brief Set list bar color.
 * @param list Pointer to the list widget.
 * @param color List bar color.
 */
void gui_list_set_bar_color(gui_list_t *list, gui_color_t color);

/**
 * @brief Set note number of list.
 * @param list Pointer to the list widget.
 * @param num Specific number, must be a nonnegative number.
 */
void gui_list_set_note_num(gui_list_t *list, uint16_t num);

/**
 * @brief Set card stack location, only valid when list style is LIST_CARD.
 * @param list Pointer to the list widget.
 * @param location Distance from stack location to the screen bottom of right.
 */
void gui_list_set_card_stack_location(gui_list_t *list, int16_t location);

/**
 * @brief Set circle radius, valid for LIST_CIRCLE / LIST_CIRCLE_ARC; default is half of list width or height.
 * @param list Pointer to the list widget.
 * @param radius Circle radius.
 */
void gui_list_set_circle_radius(gui_list_t *list, uint16_t radius);

/**
 * @brief Set the safe circle used by LIST_SAFE_ARC; default radius is half of the shorter screen side minus 12, min scale 70%.
 * @param list Pointer to the list widget.
 * @param radius Safe circle radius around the screen center.
 * @param min_scale_percent Smallest note scale in percent; notes needing less fade out instead.
 */
void gui_list_set_safe_area(gui_list_t *list, uint16_t radius, uint8_t min_scale_percent);

/**
 * @brief Set out scope of list, which is the distance that can be slightly exceeded when scrolling.
 * @param list Pointer to the list widget.
 * @param out_scope Out scope of list.
 */
void gui_list_set_out_scope(gui_list_t *list, int16_t out_scope);

/**
 * @brief Set auto align of list, which is used to automatically align notes when the list stops moving.
 * @param list Pointer to the list widget.
 * @param auto_align True: enable auto align, false: disable auto align.
 */
void gui_list_set_auto_align(gui_list_t *list, bool auto_align);

/**
 * @brief Set inertia of list, which is used to enable inertia effect while tp released.
 * @param list Pointer to the list widget.
 * @param inertia Default is true. True: enable inertia, false: disable inertia.
 */
void gui_list_set_inertia(gui_list_t *list, bool inertia);

/**
 * @brief Set loop of list, which is used to enable loop effect. Only valid when list total length is greater than list width or height. Don't enable loop when list style is LIST_CARD.
 * @param list Pointer to the list widget.
 * @param loop Default is false. True: enable loop, false: disable loop.
 */
void gui_list_enable_loop(gui_list_t *list, bool loop);

/**
 * @brief Enable area display of list, which is used to decide note auto-creation range.
 * @param list Pointer to the list widget.
 * @param enable True: enable area display, false: disable area display. Default is false.
 */
void gui_list_enable_area_display(gui_list_t *list, bool enable);

/**
 * @brief Set keep note alive, which is used to keep notes alive in memory when the list is scrolled. Can't enable keep note alive when list enables loop.
 * @param list Pointer to the list widget.
 * @param enable True: enable keep note alive, false: disable keep note alive. Default is false.
 */
void gui_list_keep_note_alive(gui_list_t *list, bool enable);

/**
 * @brief Scroll to a specific note with smooth animation.
 *        Uses exponential ease to smoothly animate the list offset
 *        until the target note is in view position. For loop mode,
 *        automatically picks the shortest path around the ring.
 * @param list Pointer to the list widget.
 * @param note_index Index of the target note (0-based, must be < note_num).
 */
void gui_list_scroll_to_note(gui_list_t *list, uint16_t note_index);

/**
 * @brief Jump to a specific note instantly without animation.
 *        Sets the list offset directly so the target note is in view position.
 *        For loop mode, picks the shortest path and wraps offset if needed.
 * @param list Pointer to the list widget.
 * @param note_index Index of the target note (0-based, must be < note_num).
 */
void gui_list_jump_to_note(gui_list_t *list, uint16_t note_index);

/**
 * @brief Get the index of the note currently in view position.
 *        Returns the note index closest to the primary display position
 *        (top for Default, center for ZOOM_CYLINDER, bottom for CARD).
 * @param list Pointer to the list widget.
 * @return Current note index (0 to note_num-1).
 */
uint16_t gui_list_get_current_note_index(gui_list_t *list);

/**
 * @brief Enable scroll of list.
 * @param list Pointer to the list widget.
 * @param enable True: enable scroll, false: disable scroll. Default is true.
 */
void gui_list_enable_scroll(gui_list_t *list, bool enable);

#ifdef __cplusplus
}
#endif
#endif
