/*
 * Copyright (c) 2026, Realtek Semiconductor Corporation
 *
 * SPDX-License-Identifier: MIT
 */

/*============================================================================*
 *               Define to prevent recursive inclusion
 *============================================================================*/
#ifndef __GUI_TEXT_H__
#define __GUI_TEXT_H__
#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================*
 *                        Header Files
 *============================================================================*/
#include <string.h>
#include "guidef.h"
#include "gui_obj.h"
#include "gui_img.h"
#include "draw_font.h"
#include "gui_win.h"
#include "font_types.h"
#include "font_rendering_utils.h"

/*============================================================================*
 *                         Types
 *============================================================================*/

#define GUI_TEXT_GRADIENT_MAX_STOPS  8
#define GUI_TEXT_GRADIENT_LUT_SIZE   256

/** @brief Gradient direction, matching the rect widget's directions. */
typedef enum
{
    GUI_TEXT_GRADIENT_HORIZONTAL = 0,   /**< Left to right. */
    GUI_TEXT_GRADIENT_VERTICAL,         /**< Top to bottom. */
    GUI_TEXT_GRADIENT_DIAGONAL_TL_BR,   /**< Top-left to bottom-right. */
    GUI_TEXT_GRADIENT_DIAGONAL_TR_BL,   /**< Top-right to bottom-left. */
} gui_text_gradient_dir_t;

/** @brief Box the gradient handles are normalized against. */
typedef enum
{
    GUI_TEXT_GRADIENT_BOX_INK = 0,  /**< Union of the glyph outlines. */
    GUI_TEXT_GRADIENT_BOX_LAYOUT,   /**< Pen advances x line boxes, like a Figma auto-size text. */
    GUI_TEXT_GRADIENT_BOX_WIDGET,   /**< Widget rectangle, like a Figma fixed-size text. */
} gui_text_gradient_box_t;

/** @brief Gradient color stop. */
typedef struct
{
    float position;         /**< Position from the start handle (0.0) to the end handle (1.0). */
    gui_color_t color;      /**< Color at this position, alpha included. */
} gui_text_gradient_stop_t;

/** @brief Text gradient state, allocated by gui_text_set_gradient(). */
typedef struct gui_text_gradient
{
    gui_text_gradient_dir_t dir;
    gui_text_gradient_box_t box;
    float handle_x0;                /**< Start handle, normalized to the box. */
    float handle_y0;
    float handle_x1;                /**< End handle, normalized to the box. */
    float handle_y1;
    font_gradient_t view;           /**< Rebound by the font draw each time. */
    bool bounds_valid;
    uint32_t bounds_frame;          /**< Frame the box was measured in. */
    int16_t bounds_x0;              /**< Box in screen coordinates, inclusive. */
    int16_t bounds_y0;
    int16_t bounds_x1;
    int16_t bounds_y1;
    int16_t shift_x;                /**< Offset of the copy being drawn from the measured box. */
    int16_t shift_y;                /**< Set by scroll text for its loop copy; 0 otherwise. */
    uint32_t lut[GUI_TEXT_GRADIENT_LUT_SIZE];   /**< ARGB8888 colors. */
} gui_text_gradient_t;

/* TEXT_MODE start */
typedef enum
{
    /* TOP */
    LEFT                 = 0x00,
    CENTER               = 0x01,
    RIGHT                = 0x02,
    MULTI_LEFT           = 0x03,
    MULTI_CENTER         = 0x04,
    MULTI_RIGHT          = 0x05,
    /* MID */
    MID_LEFT             = 0x10,
    MID_CENTER           = 0x11,
    MID_RIGHT            = 0x12,
    MULTI_MID_LEFT       = 0x13,
    MULTI_MID_CENTER     = 0x14,
    MULTI_MID_RIGHT      = 0x15,
    /* BOT */
    BOT_LEFT             = 0x20,
    BOT_CENTER           = 0x21,
    BOT_RIGHT            = 0x22,
    MULTI_BOT_LEFT       = 0x23,
    MULTI_BOT_CENTER     = 0x24,
    MULTI_BOT_RIGHT      = 0x25,
    /* SCROLL */
    SCROLL_X             = 0x30,
    SCROLL_X_REVERSE     = 0x31,
    SCROLL_X_MID         = 0X32,
    SCROLL_X_MID_REVERSE = 0x33,

    SCROLL_Y             = 0x38,
    SCROLL_Y_REVERSE     = 0x39,
    /* VERTICAL LEFT
    &  CLOCKWISE*/
    VERTICAL_LEFT_TOP    = 0x40,
    VERTICAL_LEFT_MID    = 0x41,
    VERTICAL_LEFT_BOT    = 0x42,
    /* VERTICAL RIGHT
    &  COUNTERCLOCKWISE*/
    VERTICAL_RIGHT_TOP   = 0x50,
    VERTICAL_RIGHT_MID   = 0x51,
    VERTICAL_RIGHT_BOT   = 0x52,
    /* RTL */
    RTL_RIGHT            = 0x60,
    RTL_CENTER           = 0x61,
    RTL_LEFT             = 0x62,
    RTL_MULTI_RIGHT      = 0x63,
    RTL_MULTI_CENTER     = 0x64,
    RTL_MULTI_LEFT       = 0x65,
} TEXT_MODE;
/* TEXT_MODE end */

/** @brief Text widget structure. */
typedef struct gui_text
{
    gui_obj_t base;
    gui_color_t color;
    gui_img_t *scale_img;
    uint8_t *emoji_path;
    float min_scale;
    void *content;
    void *data;
    void *path;
    gui_matrix_t *matrix;
    gui_text_gradient_t *gradient;  /**< Optional gradient fill, NULL = flat color. */

    uint16_t len;
    uint16_t font_len;
    uint16_t active_font_len;
    int16_t char_width_sum;
    int16_t char_height_sum;
    int16_t char_line_sum;
    int16_t offset_x;
    int16_t offset_y;
    uint16_t font_height;
    gui_rect_t scope_rect;  /**< self scope clip area (relative to text) */

    TEXT_MODE mode;
    TEXT_CHARSET charset;
    FONT_SRC_TYPE font_type;
    FONT_SRC_MODE font_mode;
    BLEND_MODE_TYPE font_blend_mode;    /**< blend mode for font rendering */
    uint8_t emoji_size;
    uint32_t checksum;
    int8_t extra_letter_spacing;
    int8_t extra_line_spacing;
    int16_t line_height;            /**< explicit line height (0 = use default) */
    uint16_t space_width;           /**< fallback space width (0 = use default) */
    uint8_t bold_weight;

    bool layout_refresh    : 1;
    bool content_refresh   : 1;
    bool use_img_blit      : 1;
    bool inputable         : 1;
    bool ispasswd          : 1;
    bool wordwrap          : 1;
    bool scope             : 1;
    bool scope_self        : 1;  /**< scope set by gui_text_set_scope */
    bool scope_absolute    : 1;  /**< 0=relative to text, 1=absolute screen coords */
    bool arabic            : 1;
    bool thai              : 1;
    bool hebrew            : 1;
    uint8_t rendermode     : 2;
    uint8_t bold_mode      : 1;  /**< 0=BOLD_HORIZONTAL (fast), 1=BOLD_FULL */
    bool font_cache_enable : 1; /**< cross-frame glyph bitmap cache (identity/translate only) */
    bool font_cache_static : 1; /**< internal: chr[].buf currently holds a cross-frame static cache */
    uint8_t missing_glyph_mode : 2; /**< gui_missing_glyph_mode_t, 0 = inherit global */

} gui_text_t;

/** @brief Text line structure. */
typedef struct gui_text_line
{
    int16_t index;
    int16_t offset;
} gui_text_line_t;

/*============================================================================*
 *                         Constants
 *============================================================================*/


/*============================================================================*
 *                         Macros
 *============================================================================*/

/** @brief Maximum number of substitute code points in the chain. */
#define GUI_TEXT_SUBSTITUTE_CHAIN_MAX  4

/*============================================================================*
 *                         Variables
 *============================================================================*/

/**
 * @brief Substitute candidates for missing glyphs, 0x0000-terminated.
 *
 * Default order: U+FFFD replacement char, U+25A1 white square, U+0020 space.
 * The space is the last resort: nearly every font has it, so a missing
 * character degrades to a blank of the font's own width instead of vanishing.
 */
extern uint32_t gui_text_substitute_chain[GUI_TEXT_SUBSTITUTE_CHAIN_MAX + 1];

/*============================================================================*
 *                         Functions
 *============================================================================*/

/**
 * @brief Set textbox click event callback.
 *
 * @param this_widget Text widget.
 * @param event_cb Callback function.
 * @param parameter Callback parameter.
 */
void gui_text_click(gui_text_t *this_widget, gui_event_cb_t event_cb, void *parameter);

/**
 * @brief Set textbox password done event callback to handle password.
 *
 * @param this_widget Text widget.
 * @param event_cb Callback function.
 * @param parameter Callback parameter.
 */
void gui_text_pswd_done(gui_text_t *this_widget, gui_event_cb_t event_cb, void *parameter);

/**
 * @brief Set the string in a text box widget.
 * @note The font size must match the font file.
 * @param this_widget Text box widget pointer.
 * @param text Text string.
 * @param text_type Text type.
 * @param color Text's color.
 * @param length Text string's length.
 * @param font_size Text string's font size.
 */
void gui_text_set(gui_text_t    *this_widget,
                  void          *text,
                  FONT_SRC_TYPE  text_type,
                  gui_color_t    color,
                  uint16_t       length,
                  uint16_t       font_size);

/**
 * @brief Set text mode of this_widget text widget.
 * @note If text line count was more than one, it will display on the left even if it was set left or right.
 * @param this_widget Text widget pointer.
 * @param mode Text layout mode (e.g., LEFT, CENTER, RIGHT, MULTI_LEFT, BOT_LEFT, MULTI_BOT_CENTER,
 *             SCROLL_X, VERTICAL_LEFT_TOP, RTL_RIGHT, etc.).
 */
void gui_text_mode_set(gui_text_t *this_widget, TEXT_MODE mode);

/**
 * @brief Set inputable.
 *
 * @param this_widget Text box widget pointer.
 * @param inputable Inputable.
 */
void gui_text_input_set(gui_text_t *this_widget, bool inputable);

/**
 * @brief Set font color.
 *
 * @param this_widget Text box widget pointer.
 * @param color Font color.
 */
void gui_text_color_set(gui_text_t *this_widget, gui_color_t color);

/**
 * @brief By setting wordwrap to enable English word wrapping.
 *
 * @param this_widget Text box widget pointer.
 * @param wordwrap Wordwrap.
 */
void gui_text_wordwrap_set(gui_text_t *this_widget, bool wordwrap);

/**
 * @brief Set extra letter spacing.
 *
 * @param this_widget Text box widget pointer.
 * @param extra_letter_spacing Extra letter spacing.
 */
void gui_text_extra_letter_spacing_set(gui_text_t *this_widget, int8_t extra_letter_spacing);

/**
 * @brief Set extra line spacing.
 *
 * @param this_widget Text box widget pointer.
 * @param extra_line_spacing Extra line spacing.
 */
void gui_text_extra_line_spacing_set(gui_text_t *this_widget, int8_t extra_line_spacing);

/**
 * @brief Set explicit line height for multi-line layout (Figma "Line height" property).
 *
 * @param this_widget Text box widget pointer.
 * @param line_height Line height in pixels. 0 = use default calculated line height.
 */
void gui_text_set_line_height(gui_text_t *this_widget, int16_t line_height);

/**
 * @brief Set the fallback space width for legacy TTF fonts.
 *
 * @param this_widget Text box widget pointer.
 * @param space_width Space width in pixels. 0 = use the default approximation.
 */
void gui_text_set_space_width(gui_text_t *this_widget, uint16_t space_width);

/**
 * @brief Set the global behavior for code points with no glyph anywhere.
 *
 * @param mode GUI_MISSING_GLYPH_SKIP or GUI_MISSING_GLYPH_SUBSTITUTE.
 *             GUI_MISSING_GLYPH_INHERIT is ignored, it is per-widget only.
 */
void gui_text_set_missing_glyph_mode_global(gui_missing_glyph_mode_t mode);

/**
 * @brief Set this widget's behavior for characters missing from every font.
 *
 * Overrides the global mode set by gui_text_set_missing_glyph_mode_global().
 *
 * @param this_widget Text box widget pointer.
 * @param mode Missing-glyph mode; INHERIT follows the global mode.
 */
void gui_text_set_missing_glyph_mode(gui_text_t *this_widget, gui_missing_glyph_mode_t mode);

/**
 * @brief Whether a text widget should substitute glyphs for missing characters.
 *
 * @param text Text widget, may be NULL to query the global mode.
 * @return true if substitution is enabled.
 */
bool gui_text_substitute_enabled(const gui_text_t *text);

/**
 * @brief Override the substitute code point chain.
 *
 * Candidates are tried in order; the first one with a glyph wins. Takes effect
 * when glyphs are loaded, so set it during init rather than per frame.
 *
 * @param cps Candidate code points; ignored when NULL.
 * @param n Number of candidates, clamped to GUI_TEXT_SUBSTITUTE_CHAIN_MAX.
 */
void gui_text_substitute_chain_set(const uint32_t *cps, uint8_t n);

/**
 * @brief Enable/disable matrix-based image rendering for text.
 * @param this_widget Pointer to the text widget.
 * @param use_img_blit True = Use image matrix blitting (for complex transformations),
 *                     False = Use standard rendering.
 */
void gui_text_use_matrix_by_img(gui_text_t *this_widget, bool use_img_blit);

/**
 * @brief Set TTF raster render mode.
 *
 * @param this_widget Text box widget pointer.
 * @param rendermode Render mode. 1/2/4/8.
 */
void gui_text_rendermode_set(gui_text_t *this_widget, uint8_t rendermode);

/**
 * @brief Set text bold weight and mode (only effective for vector fonts).
 *
 * @param this_widget Text box widget pointer.
 * @param bold_weight Bold weight. 0 = normal, 1-8 = bold levels.
 * @param bold_mode Bold mode: BOLD_HORIZONTAL (fast) or BOLD_FULL.
 */
void gui_text_bold_set(gui_text_t *this_widget, uint8_t bold_weight, BOLD_MODE bold_mode);

/**
 * @brief Set text minimum scale.
 *
 * @param this_widget Text box widget pointer.
 * @param min_scale Minimum scale.
 */
void gui_text_set_min_scale(gui_text_t *this_widget, float min_scale);

/**
 * @brief Move the text widget.
 *
 * @param this_widget Text box widget pointer.
 * @param x X-axis coordinate of the text box.
 * @param y Y-axis coordinate of the text box.
 */
void gui_text_move(gui_text_t *this_widget, int16_t x, int16_t y);

/**
 * @brief Set font size or width and height.
 * @note If using FreeType, width and height are effective; otherwise, height will be applied as font size.
 * @param this_widget Text widget pointer.
 * @param height Font height or font size.
 * @param width Font width (only effective when FreeType is used).
 */
void gui_text_size_set(gui_text_t *this_widget, uint16_t height, uint16_t width);

/**
 * @brief Set text font mode.
 *
 * @param this_widget Text widget pointer.
 * @param font_mode Font source mode.
 */
void gui_text_font_mode_set(gui_text_t *this_widget, FONT_SRC_MODE font_mode);

/**
 * @brief Set font type.
 * @note The type must match the font size.
 * @note With FONT_SRC_FILESYS on an XIP-capable VFS backend (romfs, ramfs) the
 *       font is read in place and the widget switches to FONT_SRC_MEMADDR. The
 *       file must stay mounted and unmodified while any widget uses the font.
 * @param this_widget Text widget pointer.
 * @param font_source Address of .ttf or .bin.
 * @param font_mode Font source mode.
 */
void gui_text_type_set(gui_text_t *this_widget, void *font_source, FONT_SRC_MODE font_mode);

/**
 * @brief Set emoji file path and emoji size.
 * @note Requires ROMFS.
 * @note Example of a full emoji image file path: 'font/emoji/emoji_u1f30d.bin'.
 * @param this_widget Text widget pointer.
 * @param path Path containing folder path and file name prefix. Path example: 'font/emoji/emoji_u'.
 * Folder path is the emoji image file folder path, e.g., 'font/emoji/'.
 * File name prefix is the prefix before the filename for Unicode sorting, e.g., 'emoji_u'.
 * @param size Emoji image file size, e.g., 32.
 */
void gui_text_emoji_set(gui_text_t *this_widget, uint8_t *path, uint8_t size);

/**
 * @brief Set font encoding.
 * @note UTF-8 or Unicode.
 * @param this_widget Text widget pointer.
 * @param charset Encoding type.
 */
void gui_text_encoding_set(gui_text_t *this_widget, TEXT_CHARSET charset);

/**
 * @brief Set text matrix.
 * @note
 * @param this_widget Text widget pointer.
 * @param matrix Matrix pointer.
 */
void gui_text_set_matrix(gui_text_t *this_widget, gui_matrix_t *matrix);

/**
 * @brief Enable cross-frame glyph bitmap cache for TTF text.
 *
 * When enabled, rasterized glyph bitmaps are kept alive across frames instead
 * of being freed each frame, eliminating re-rasterization for static or purely
 * translating/scrolling text. Only effective for identity / pure-translate
 * transforms; scale/rotate always re-rasterizes per frame. Trades memory
 * (resident glyph bitmaps until content change or destroy) for CPU.
 *
 * @param this_widget Text widget pointer.
 * @param enable true to keep glyph bitmaps across frames, false (default) to
 *               free them each frame.
 */
void gui_text_set_cache(gui_text_t *this_widget, bool enable);

/**
 * @brief Set text content.
 *
 * @param this_widget Text widget pointer.
 * @param text Text string.
 * @param length Text string's length.
 */
void gui_text_content_set(gui_text_t *this_widget, void *text, uint16_t length);

/**
 * @brief Draw text by image so that text can be scaled.
 *
 * @param this_widget Text widget pointer.
 * @param font_img_type Color format.
 */
void gui_text_convert_to_img(gui_text_t *this_widget, GUI_FormatType font_img_type);

/**
 * @brief Create a text box widget.
 * @note The area of the text box should be larger than that of the string to be shown; otherwise, part of the text will be hidden.
 * @param parent Parent widget in which the text is nested.
 * @param name Widget's name.
 * @param x X-axis coordinate of the text box.
 * @param y Y-axis coordinate of the text box.
 * @param w Width of the text box.
 * @param h Height of the text box.
 * @return Widget object pointer.
 */
gui_text_t *gui_text_create(void       *parent,
                            const char *name,
                            int16_t     x,
                            int16_t     y,
                            int16_t     w,
                            int16_t     h);

/**
 * @brief Perform text layout measurement without rendering.
 *
 * Triggers the full font loading and layout pipeline using the widget's
 * current properties, then writes results back to the widget's fields:
 * char_width_sum, char_height_sum, char_line_sum, active_font_len, font_len.
 *
 * Can be called right after gui_text_set() / gui_text_mode_set() etc.,
 * before any draw cycle.
 *
 * @param this_widget Text widget pointer (must have content and font set).
 */
void gui_text_layout_measure(gui_text_t *this_widget);

/**
 * @brief Set a clip scope on the text widget (relative to text position).
 *
 * Only the portion of text inside the scope rectangle will be drawn.
 * Coordinates are relative to the text widget's own top-left corner.
 *
 * @param this_widget Text widget pointer.
 * @param x X offset of the visible area relative to text.
 * @param y Y offset of the visible area relative to text.
 * @param w Width of the visible area.
 * @param h Height of the visible area.
 */
void gui_text_set_scope(gui_text_t *this_widget, int16_t x, int16_t y, int16_t w, int16_t h);

/**
 * @brief Set an absolute clip scope on the text widget (screen coordinates).
 *
 * @param this_widget Text widget pointer.
 * @param x X coordinate on screen.
 * @param y Y coordinate on screen.
 * @param w Width of the visible area.
 * @param h Height of the visible area.
 */
void gui_text_set_scope_absolute(gui_text_t *this_widget, int16_t x, int16_t y, int16_t w,
                                 int16_t h);

/**
 * @brief Set font blend mode for text rendering.
 *
 * @param this_widget Text widget pointer.
 * @param blend_mode Blend mode (e.g., IMG_PLUS_DARKER for darken blend).
 */
void gui_text_set_font_blend_mode(gui_text_t *this_widget, BLEND_MODE_TYPE blend_mode);

/**
 * @brief Fill the text with a linear gradient.
 *
 * Replaces the text color's RGB; its alpha and the widget opacity still apply.
 * Only vector (TTF) text drawn without scale or rotation on an RGB565 or
 * ARGB8888 display shows the gradient; other cases keep the flat color.
 * Resets the handles to the preset of dir; the box mode is kept.
 *
 * @param this_widget Text widget pointer.
 * @param dir Gradient direction preset.
 * @param stops Color stops, positions in 0.0 to 1.0; at most
 *              GUI_TEXT_GRADIENT_MAX_STOPS are used.
 * @param count Number of stops. NULL stops or count < 2 clears the gradient.
 */
void gui_text_set_gradient(gui_text_t *this_widget, gui_text_gradient_dir_t dir,
                           const gui_text_gradient_stop_t *stops, uint8_t count);

/**
 * @brief Select the box the gradient handles are normalized against.
 *
 * Default is GUI_TEXT_GRADIENT_BOX_INK. No effect before gui_text_set_gradient().
 *
 * @param this_widget Text widget pointer.
 * @param box Box mode.
 */
void gui_text_set_gradient_box(gui_text_t *this_widget, gui_text_gradient_box_t box);

/**
 * @brief Place the gradient start and end handles, overriding the dir preset.
 *
 * Coordinates are normalized to the box: (0, 0) top-left, (1, 1) bottom-right,
 * matching Figma's gradientHandlePositions. Each value is clamped to -1.0..2.0.
 * Handles closer than 1/16 of the box draw the first stop's color.
 * No effect before gui_text_set_gradient().
 *
 * @param this_widget Text widget pointer.
 * @param x0 Start handle X, stop position 0.0.
 * @param y0 Start handle Y.
 * @param x1 End handle X, stop position 1.0.
 * @param y1 End handle Y.
 */
void gui_text_set_gradient_handles(gui_text_t *this_widget, float x0, float y0,
                                   float x1, float y1);

gui_inline bool gui_text_rect_hit(gui_text_rect_t *a, gui_rect_t *b)
{
    if (a->x2 < b->x1) { return false; }
    if (b->x2 < a->x1) { return false; }
    if (a->y2 < b->y1) { return false; }
    if (b->y2 < a->y1) { return false; }
    return true;
}
gui_inline bool gui_text_scope_rect_hit(gui_text_rect_t *a, gui_rect_t *b)
{
    if (a->xboundright < b->x1) { return false; }
    if (b->x2 < a->xboundleft) { return false; }
    if (a->yboundbottom < b->y1) { return false; }
    if (b->y2 < a->yboundtop) { return false; }
    return true;
}

#ifdef __cplusplus
}
#endif

#endif
