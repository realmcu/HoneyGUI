/*
 * Copyright (c) 2026, Realtek Semiconductor Corporation
 *
 * SPDX-License-Identifier: MIT
 */

/*============================================================================*
 *                        Header Files
 *============================================================================*/
#include <stddef.h>
#include "gui_text.h"
#include "gui_matrix.h"
#include "font_mem.h"
#include "font_ttf.h"
#include "font_stb.h"
#include "font_mem_img.h"
#include "font_mem_matrix.h"
#include "font_custom.h"
#include "tp_algo.h"
#include "gui_fb.h"
#include "gui_vfs.h"

/*============================================================================*
 *                           Types
 *============================================================================*/


/*============================================================================*
 *                           Constants
 *============================================================================*/


/*============================================================================*
 *                            Macros
 *============================================================================*/


/*============================================================================*
 *                            Variables
 *============================================================================*/
static gui_missing_glyph_mode_t font_missing_mode = GUI_MISSING_GLYPH_SKIP;

/* Run-time overrideable substitute chain (default FFFD, 25A1, space).
 * Rest of the array is zero-initialized, i.e. 0x0000-terminated. */
uint32_t gui_text_substitute_chain[GUI_TEXT_SUBSTITUTE_CHAIN_MAX + 1] = {0xFFFD, 0x25A1, 0x0020};


/*============================================================================*
 *                           Private Functions
 *============================================================================*/

static bool gui_text_matrix_is_identity(gui_matrix_t *matrix)
{
    if (matrix == NULL)
    {
        return false;
    }
    if (
        matrix->m[0][0] == 1.0f && \
        matrix->m[0][1] == 0.0f && \
        // matrix->m[0][2] == 0.0f &&
        matrix->m[1][0] == 0.0f && \
        matrix->m[1][1] == 1.0f && \
        // matrix->m[1][2] == 0.0f &&
        matrix->m[2][0] == 0.0f && \
        matrix->m[2][1] == 0.0f && \
        matrix->m[2][2] == 1.0f
    )
    {
        return true;
    }
    else
    {
        return false;
    }
}
static void gui_text_font_load(gui_text_t *text, gui_text_rect_t *rect)
{
    switch (text->font_type)
    {
    case GUI_FONT_SRC_BMP:
        {
            gui_font_mem_load(text, rect);
        }
        break;

    case GUI_FONT_SRC_STB:
        {
            gui_font_stb_load(text, rect);
        }
        break;

    case GUI_FONT_SRC_IMG:
        {

        }
        break;

    case GUI_FONT_SRC_MAT:
        {
            if (gui_text_matrix_is_identity(text->base.matrix))
            {
                gui_font_mem_load(text, rect);
            }
            else
            {
                gui_font_mat_load(text, rect);
            }
        }
        break;

    case GUI_FONT_SRC_TTF:
        {
            gui_font_ttf_load(text, rect);
        }
        break;

    case GUI_FONT_SRC_CUS:
        {
            gui_font_custom_load(text, rect);
        }
        break;

    default:
        break;
    }
}

static void gui_text_font_draw(gui_text_t *text, gui_text_rect_t *rect)
{
    switch (text->font_type)
    {
    case GUI_FONT_SRC_BMP:
        {
            gui_font_mem_draw(text, rect);
        }
        break;

    case GUI_FONT_SRC_STB:
        {
            gui_font_stb_draw(text, rect);
        }
        break;

    case GUI_FONT_SRC_IMG:
        {

        }
        break;

    case GUI_FONT_SRC_MAT:
        {
            if (gui_text_matrix_is_identity(text->base.matrix))
            {
                gui_font_mem_draw(text, rect);
            }
            else
            {
                gui_font_mat_draw(text, rect);
            }
        }
        break;

    case GUI_FONT_SRC_TTF:
        {
            gui_font_ttf_draw(text, rect);
        }
        break;

    case GUI_FONT_SRC_CUS:
        {
            gui_font_custom_draw(text, rect);
        }
        break;

    default:
        break;
    }
}

static void gui_text_font_unload(gui_text_t *text)
{
    switch (text->font_type)
    {
    case GUI_FONT_SRC_BMP:
        {
            // gui_font_mem_unload(text);
            gui_font_free_emoji_cache(text);
        }
        break;

    case GUI_FONT_SRC_STB:
        {
            gui_font_stb_unload(text);
        }
        break;

    case GUI_FONT_SRC_IMG:
        {

        }
        break;

    case GUI_FONT_SRC_MAT:
        {
            gui_font_mat_unload(text);
        }
        break;

    case GUI_FONT_SRC_TTF:
        {
            /* Before ttf_unload(), which returns early for a static or
             * non-RAMLESS cache and would leave the emoji cells allocated. */
            gui_font_free_emoji_cache(text);
            gui_font_ttf_unload(text);
        }
        break;

    case GUI_FONT_SRC_CUS:
        {
            gui_font_custom_unload(text);
        }
        break;

    default:
        break;
    }
}

static void gui_text_font_destroy(gui_text_t *text)
{
    if (text->matrix)
    {
        gui_free(text->matrix);
    }

    switch (text->font_type)
    {
    case GUI_FONT_SRC_BMP:
        {
            gui_font_mem_destroy(text);
        }
        break;

    case GUI_FONT_SRC_STB:
        {

        }
        break;

    case GUI_FONT_SRC_IMG:
        {
            gui_font_scale_destroy(text);
        }
        break;

    case GUI_FONT_SRC_MAT:
        {
            gui_font_mat_destroy(text);
        }
        break;

    case GUI_FONT_SRC_TTF:
        {
            gui_font_ttf_destroy(text);
        }
        break;

    case GUI_FONT_SRC_CUS:
        {
            gui_font_custom_destroy(text);
        }
        break;

    default:
        break;
    }
}

static void gui_text_resize_rect(gui_text_t *text, gui_text_rect_t *rect)
{
    if (text->thai)
    {
        rect->y1 -= text->font_height / 2;
        rect->y2 += text->font_height / 2;
    }
}

static uint32_t gui_text_hash(uint32_t hash, const void *data, size_t len)
{
    const uint8_t *p = data;

    while (len--)
    {
        hash = (hash ^ *p++) * 16777619u; /* FNV-1a */
    }
    return hash;
}

/* Hash what decides the pixels: the final matrix (parents move the text) and
 * the text fields. Base fields the framework updates itself stay out, and so
 * does data: TTF text frees it at the end of every frame on DC_RAMLESS. */
static uint32_t gui_text_calc_checksum(gui_text_t *this, gui_obj_t *obj)
{
    const uint8_t *p = (const uint8_t *)this;
    const size_t head = offsetof(gui_text_t, color);
    const size_t data = offsetof(gui_text_t, data);
    const size_t tail = data + sizeof(this->data);
    uint32_t hash = 2166136261u;

    this->checksum = 0;
    hash = gui_text_hash(hash, obj->matrix, sizeof(gui_matrix_t));
    hash = gui_text_hash(hash, p + head, data - head);
    hash = gui_text_hash(hash, p + tail, sizeof(gui_text_t) - tail);
    return hash;
}

static void gui_text_render_rect(gui_obj_t *obj)
{
    gui_text_t *this = (gui_text_t *)obj;
    int16_t x, y, w, h;
    int32_t x1, y1, x2, y2;

    gui_obj_get_area(obj, &x, &y, &w, &h);
    x1 = x;
    y1 = y;
    x2 = x + w - 1;
    y2 = y + h - 1;
    /* Fonts that ignore the matrix draw their box at the translated origin. */
    if (obj->w > 0 && obj->h > 0)
    {
        x1 = _UI_MIN(x1, this->offset_x);
        y1 = _UI_MIN(y1, this->offset_y);
        x2 = _UI_MAX(x2, this->offset_x + obj->w - 1);
        y2 = _UI_MAX(y2, this->offset_y + obj->h - 1);
    }
    obj->last_render_rect.x1 = (int16_t)_UI_MAX(INT16_MIN, _UI_MIN(INT16_MAX, x1));
    obj->last_render_rect.y1 = (int16_t)_UI_MAX(INT16_MIN, _UI_MIN(INT16_MAX, y1));
    obj->last_render_rect.x2 = (int16_t)_UI_MAX(INT16_MIN, _UI_MIN(INT16_MAX, x2));
    obj->last_render_rect.y2 = (int16_t)_UI_MAX(INT16_MIN, _UI_MIN(INT16_MAX, y2));
}

static void gui_text_input_process(gui_obj_t *obj)
{
    touch_info_t *tp = tp_get_info();
    gui_text_t *this = (gui_text_t *)obj;
    GUI_UNUSED(tp);
    GUI_UNUSED(this);

}
static void gui_text_prepare(gui_obj_t *obj)
{
    gui_text_t *this = (void *)obj;
    gui_point3f_t point = {0, 0, 1};
    uint32_t last;
    /* The bitmap of an image font is a child widget and the pixels of a custom
     * font come from a callback, so these types cannot report their area. */
    bool knows_area = this->font_type != GUI_FONT_SRC_IMG &&
                      this->font_type != GUI_FONT_SRC_CUS;

    if (knows_area && !obj->has_render_rect_cb)
    {
        gui_fb_change(); /* What the previous font type painted is unknown. */
    }
    obj->has_render_rect_cb = knows_area;

    if (this->font_type == GUI_FONT_SRC_IMG)
    {
        return;
    }

    /* --- Lightweight section: always runs (even when hidden) --- */
    if (this->matrix)
    {
        matrix_multiply(obj->matrix, this->matrix);
    }
    matrix_multiply_point(obj->matrix, &point);
    this->offset_x = point.x;
    this->offset_y = point.y;

    gui_obj_enable_event(obj, GUI_EVENT_TOUCH_PRESSED, "touch");
    gui_obj_enable_event(obj, GUI_EVENT_TOUCH_RELEASED, "touch");
    gui_obj_enable_event(obj, GUI_EVENT_TOUCH_CLICKED, "touch");

    last = this->checksum;
    this->checksum = gui_text_calc_checksum(this, obj);

    if (last != this->checksum || this->content_refresh)
    {
        gui_obj_set_dirty(obj);
    }

    /* --- Heavy section: skip when hidden to avoid wasted work --- */
    if (obj->hidden)
    {
        return;
    }

    if (this->len > 0)
    {
        gui_text_rect_t rect;
        rect.x1 = this->offset_x;
        rect.y1 = this->offset_y;
        rect.x2 = rect.x1 + obj->w - 1;
        rect.y2 = rect.y1 + obj->h - 1;
        gui_text_font_load(this, &rect);
        /* Loading clears refresh flags and fills layout fields; hash the state
         * that is left, so the next frame does not report another change. */
        this->checksum = gui_text_calc_checksum(this, obj);
    }
}

static void gui_text_read_scope(gui_text_t *text, gui_text_rect_t *rect)
{
    text->scope = 0;
    gui_obj_t *o = (gui_obj_t *)text;

    while (o->parent != NULL)
    {
        o = o->parent;
        if (o->type == WINDOW && GUI_TYPE(gui_win_t, o)->scope)
        {
            gui_win_t *win_scope = (void *)o;
            int scopex = win_scope->base.matrix->m[0][2];
            int scopey = win_scope->base.matrix->m[1][2];
            int scopew = win_scope->base.matrix->m[0][0] * win_scope->base.w;
            int scopeh = win_scope->base.matrix->m[1][1] * win_scope->base.h;

            text->scope = 1;
            rect->xboundleft = _UI_MAX(scopex, rect->xboundleft);
            rect->xboundright = _UI_MIN(scopex + scopew - 1, rect->xboundright);
            rect->yboundtop = _UI_MAX(scopey, rect->yboundtop);
            rect->yboundbottom = _UI_MIN(scopey + scopeh - 1, rect->yboundbottom);
        }
        else if (o->type == LIST || o->type == LIST_NOTE)
        {
            int scopex = o->matrix->m[0][2];
            int scopey = o->matrix->m[1][2];
            int scopew = o->matrix->m[0][0] * o->w;
            int scopeh = o->matrix->m[1][1] * o->h;

            text->scope = 1;
            rect->xboundleft = _UI_MAX(scopex, rect->xboundleft);
            rect->xboundright = _UI_MIN(scopex + scopew - 1, rect->xboundright);
            rect->yboundtop = _UI_MAX(scopey, rect->yboundtop);
            rect->yboundbottom = _UI_MIN(scopey + scopeh - 1, rect->yboundbottom);
        }
    }
}

static void gui_text_draw(gui_obj_t *obj)
{
    gui_text_t *text = (gui_text_t *)obj;
    struct gui_dispdev *dc;
    gui_text_rect_t draw_rect = {0};

    if (text->len == 0 || text->data == NULL)
    {
        text->content_refresh = false;
        text->layout_refresh = false;
        return;
    }

    dc = gui_get_dc();
    draw_rect.x1 = text->offset_x;
    draw_rect.y1 = text->offset_y;
    draw_rect.x2 = draw_rect.x1 + obj->w - 1;
    draw_rect.y2 = draw_rect.y1 + obj->h - 1;

    draw_rect.xboundleft = draw_rect.x1;
    draw_rect.xboundright = draw_rect.x2;
    draw_rect.yboundtop = draw_rect.y1;
    draw_rect.yboundbottom = draw_rect.y2;

    gui_text_resize_rect(text, &draw_rect);

    if (text->font_type == GUI_FONT_SRC_TTF ||
        (text->font_type == GUI_FONT_SRC_MAT && text->use_img_blit))
    {
        gui_font_ttf_adapt_rect(text, &draw_rect);
    }

    gui_text_read_scope(text, &draw_rect);
    if (text->scope_self)
    {
        int16_t ox = text->scope_absolute ? 0 : text->offset_x;
        int16_t oy = text->scope_absolute ? 0 : text->offset_y;
        draw_rect.xboundleft = _UI_MAX(ox + text->scope_rect.x1, draw_rect.xboundleft);
        draw_rect.xboundright = _UI_MIN(ox + text->scope_rect.x2, draw_rect.xboundright);
        draw_rect.yboundtop = _UI_MAX(oy + text->scope_rect.y1, draw_rect.yboundtop);
        draw_rect.yboundbottom = _UI_MIN(oy + text->scope_rect.y2, draw_rect.yboundbottom);
        text->scope = 1;
    }
    if (text->scope ?
        gui_text_scope_rect_hit(&draw_rect, &dc->section) :
        gui_text_rect_hit(&draw_rect, &dc->section))
    {
        gui_text_font_draw(text, &draw_rect);
    }
}

static void gui_text_end(gui_obj_t *obj)
{
    gui_text_t *text = (gui_text_t *)obj;
    gui_text_font_unload(text);
}

static void gui_text_destroy(gui_obj_t *obj)
{
    gui_text_t *text = (gui_text_t *)obj;

    gui_text_set_gradient(text, GUI_TEXT_GRADIENT_HORIZONTAL, NULL, 0);
    gui_text_font_destroy(text);
}

static void gui_text_cb(gui_obj_t *obj, T_OBJ_CB_TYPE cb_type)
{
    if (obj != NULL)
    {
        switch (cb_type)
        {
        case OBJ_INPUT_PROCESS:
            gui_text_input_process(obj);
            break;
        case OBJ_PRE_PROCESS:
            gui_text_prepare(obj);
            break;

        case OBJ_PROCESS:
            gui_text_draw(obj);
            break;

        case OBJ_POST_PROCESS:
            gui_text_end(obj);
            break;

        case OBJ_DESTROY:
            gui_text_destroy(obj);
            break;

        case OBJ_RENDER_RECT:
            gui_text_render_rect(obj);
            break;

        default:
            break;
        }
    }
}

void gui_text_ctor(gui_text_t *this,
                   gui_obj_t  *parent,
                   const char *name,
                   int16_t     x,
                   int16_t     y,
                   int16_t     w,
                   int16_t     h)
{
    gui_obj_t *root = (gui_obj_t *)this;
    w = (w == 0 ? parent->w : w);
    h = (h == 0 ? parent->h : h);
    gui_obj_ctor(root, parent, name, x, y, w, h);

    root->type = TEXTBOX;
    root->obj_cb = gui_text_cb;
    root->has_input_process_cb = true;
    root->has_pre_process_cb = true;
    root->has_process_cb = true;
    root->has_post_process_cb = true;
    root->has_destroy_cb = true;
    root->has_render_rect_cb = true;
    //for self
    this->mode = LEFT;
    this->inputable = false;
    this->font_mode = FONT_SRC_MEMADDR;
    this->content_refresh = false;
    this->layout_refresh = false;
    this->rendermode = 2;
    this->use_img_blit = true;
    this->gradient = NULL;
}

static TEXT_MODE transfer_to_rtl_mode(TEXT_MODE mode)
{
    switch (mode)
    {
    case LEFT:
        return RTL_LEFT;
    case CENTER:
        return RTL_CENTER;
    case RIGHT:
        return RTL_RIGHT;
    case MULTI_LEFT:
        return RTL_MULTI_LEFT;
    case MULTI_CENTER:
        return RTL_MULTI_CENTER;
    case MULTI_RIGHT:
        return RTL_MULTI_RIGHT;
    default:
        return mode;
    }
}

static void gui_text_multilanguage_check(gui_text_t *this)
{
    uint32_t *unicode_buf = NULL;
    uint16_t unicode_len = 0;
    unicode_len = process_content_by_charset(this->charset, this->content, this->len, &unicode_buf);
    if (unicode_len == 0)
    {
        if (unicode_buf)
        {
            gui_free(unicode_buf);
        }
        return;
    }
    if (content_has_ap_unicode(unicode_buf, unicode_len))
    {
        this->arabic = true;
        this->mode = transfer_to_rtl_mode(this->mode);
    }
    else if (content_has_thai_unicode(unicode_buf, unicode_len))
    {
        this->thai = true;
    }
    else if (content_has_hebrew_unicode(unicode_buf, unicode_len))
    {
        this->hebrew = true;
        this->mode = transfer_to_rtl_mode(this->mode);
    }
    if (unicode_buf)
    {
        gui_free(unicode_buf);
    }
}
/*============================================================================*
 *                           Public Functions
 *============================================================================*/

void gui_text_click(gui_text_t *this, gui_event_cb_t event_cb, void *parameter)
{
    (void)this;
    (void)event_cb;
    (void)parameter;
    //gui_obj_add_event_cb(this, event_cb, (gui_event_code_t)TXT_EVENT_CLICK, parameter);
    GUI_ASSERT(0);
}
void gui_text_pswd_done(gui_text_t *this, gui_event_cb_t event_cb, void *parameter)
{
    (void)this;
    (void)event_cb;
    (void)parameter;
    //gui_obj_add_event_cb(this, event_cb, (gui_event_code_t)TXT_EVENT_PSWD_DONE, parameter);
    GUI_ASSERT(0);
}

void gui_text_set(gui_text_t    *this,
                  void          *text,
                  FONT_SRC_TYPE  text_type,
                  gui_color_t    color,
                  uint16_t       length,
                  uint16_t       font_size)
{
    this->font_type = text_type;
    this->color = color;
    this->font_height = font_size;
    gui_text_content_set(this, text, length);
}


void gui_text_mode_set(gui_text_t *this, TEXT_MODE mode)
{
    this->mode = mode;
    this->layout_refresh = true;
}

void gui_text_input_set(gui_text_t *this, bool inputable)
{
    this->inputable = inputable;
}

void gui_text_color_set(gui_text_t *this, gui_color_t color)
{
    this->color = color;
}

void gui_text_wordwrap_set(gui_text_t *this, bool wordwrap)
{
    this->wordwrap = wordwrap;
}

void gui_text_extra_letter_spacing_set(gui_text_t *this, int8_t extra_letter_spacing)
{
    this->extra_letter_spacing = extra_letter_spacing;
}
void gui_text_extra_line_spacing_set(gui_text_t *this, int8_t extra_line_spacing)
{
    this->extra_line_spacing = extra_line_spacing;
}

void gui_text_set_line_height(gui_text_t *this, int16_t line_height)
{
    this->line_height = line_height;
}

void gui_text_set_space_width(gui_text_t *this, uint16_t space_width)
{
    GUI_ASSERT(this != NULL);
    this->space_width = space_width;
    this->layout_refresh = true;
}

void gui_text_set_missing_glyph_mode_global(gui_missing_glyph_mode_t mode)
{
    if (mode != GUI_MISSING_GLYPH_INHERIT)
    {
        font_missing_mode = mode;
    }
}

void gui_text_set_missing_glyph_mode(gui_text_t *this, gui_missing_glyph_mode_t mode)
{
    GUI_ASSERT(this != NULL);
    if (this->missing_glyph_mode != (uint8_t)mode)
    {
        /* Substitution changes which cells exist, so chr[] needs a rebuild. */
        this->content_refresh = true;
    }
    this->missing_glyph_mode = (uint8_t)mode;
}

bool gui_text_substitute_enabled(const gui_text_t *text)
{
    gui_missing_glyph_mode_t mode = (text != NULL && text->missing_glyph_mode != 0)
                                    ? (gui_missing_glyph_mode_t)text->missing_glyph_mode
                                    : font_missing_mode;
    return mode == GUI_MISSING_GLYPH_SUBSTITUTE;
}

void gui_text_substitute_chain_set(const uint32_t *cps, uint8_t n)
{
    if (cps == NULL || n == 0)
    {
        return;
    }
    if (n > GUI_TEXT_SUBSTITUTE_CHAIN_MAX)
    {
        n = GUI_TEXT_SUBSTITUTE_CHAIN_MAX;
    }
    memcpy(gui_text_substitute_chain, cps, n * sizeof(uint32_t));
    gui_text_substitute_chain[n] = 0x0000;
}

void gui_text_use_matrix_by_img(gui_text_t *this, bool use_img_blit)
{
    this->use_img_blit = use_img_blit;
}

void gui_text_rendermode_set(gui_text_t *this, uint8_t rendermode)
{
    uint8_t mode = this->rendermode;

    switch (rendermode)
    {
    case 1:
        mode = 0;
        break;
    case 2:
        mode = 1;
        break;
    case 4:
        mode = 2;
        break;
    case 8:
        mode = 3;
        break;

    default:
        break;
    };

    if (this->rendermode != mode)
    {
        /* raster_prec drives the glyph bitmap size, so a resident cross-frame
         * cache would be read back at the wrong dimensions. Force a rebuild. */
        this->content_refresh = true;
    }
    this->rendermode = mode;
}

void gui_text_bold_set(gui_text_t *this, uint8_t bold_weight, BOLD_MODE bold_mode)
{
    GUI_ASSERT(this != NULL);
    if (this->bold_weight != bold_weight || this->bold_mode != bold_mode)
    {
        /* Dilation margin grows the glyph bitmap, so a resident cross-frame cache
         * would be read back at the wrong dimensions. Force a rebuild. */
        this->content_refresh = true;
    }
    this->bold_weight = bold_weight;
    this->bold_mode = bold_mode;
    this->layout_refresh = true;
}

void gui_text_set_min_scale(gui_text_t *this, float min_scale)
{
    this->min_scale = min_scale;
}

void gui_text_move(gui_text_t *this, int16_t x, int16_t y)
{
    this->base.x = x;
    this->base.y = y;
    this->layout_refresh = true;
}

void gui_text_size_set(gui_text_t *this, uint16_t height, uint16_t width)
{
    (void)width;
    this->font_height = height;
    this->content_refresh = true;
    this->layout_refresh = true;
}

void gui_text_font_mode_set(gui_text_t *this, FONT_SRC_MODE font_mode)
{
    this->font_mode = font_mode;
}

void gui_text_type_set(gui_text_t *this, void *font_source, FONT_SRC_MODE font_mode)
{
    if (font_mode == FONT_SRC_MEMADDR)
    {
        uint8_t flag = *((uint8_t *)font_source + 1);
        if (flag == FONT_FILE_BMP_FLAG)
        {
            gui_font_mem_init_mem(font_source);
        }
        else if (flag == FONT_FILE_TTF_FLAG)
        {
            gui_font_ttf_init_mem(font_source);
        }
    }
    else if (font_mode == FONT_SRC_FTL)
    {
        uint8_t flag = 0;
        gui_ftl_read((uintptr_t)(uint8_t *)font_source + 1, &flag, sizeof(uint8_t));
        if (flag == FONT_FILE_BMP_FLAG)
        {
            gui_font_mem_init_ftl(font_source);
        }
        else if (flag == FONT_FILE_TTF_FLAG)
        {
            gui_font_ttf_init_ftl(font_source);
        }
    }
    else if (font_mode == FONT_SRC_FILESYS)
    {
        /* Auto-initialize FS font (lazy loading with ref counting) */
        /* Try BMP first, then TTF */
        gui_vfs_file_t *file = gui_vfs_open((const char *)font_source, GUI_VFS_READ);
        if (file != NULL)
        {
            uint8_t header[2];
            gui_vfs_read(file, header, 2);
            gui_vfs_close(file);

            if (header[1] == FONT_FILE_BMP_FLAG)
            {
                gui_font_mem_init_fs(font_source);
            }
            else if (header[1] == FONT_FILE_TTF_FLAG)
            {
                gui_font_ttf_init_fs(font_source);
            }
        }

        /* An XIP-mapped font is registered by address; render it as MEMADDR. */
        FONT_LIB_NODE *node = gui_font_lib_find((uint8_t *)font_source);
        if (node != NULL && node->src_mode == FONT_SRC_MEMADDR)
        {
            font_source = node->font_file;
            font_mode = FONT_SRC_MEMADDR;
        }
    }
    this->path = font_source;
    this->font_mode = font_mode;
}

void gui_text_emoji_set(gui_text_t *this, uint8_t *path, uint8_t size)
{
    this->emoji_path = path;
    this->emoji_size = size;
}

void gui_text_encoding_set(gui_text_t *this, TEXT_CHARSET charset)
{
    this->charset = charset;
}

void gui_text_set_matrix(gui_text_t *this, gui_matrix_t *matrix)
{
    if (this->matrix == NULL)
    {
        this->matrix = gui_malloc(sizeof(struct gui_matrix));
        GUI_ASSERT(this->matrix != NULL);
    }
    memcpy(this->matrix, matrix, sizeof(gui_matrix_t));
}

void gui_text_set_cache(gui_text_t *this, bool enable)
{
    this->font_cache_enable = enable;
    /* Force a full rebuild (-> gui_font_ttf_destroy) so the policy applies next
     * frame; it frees any resident static cache and nulls chr[].buf, so
     * font_cache_static self-heals (NULL buf short-circuits the hit path). */
    this->content_refresh = true;
}

void gui_text_content_set(gui_text_t *this, void *text, uint16_t length)
{
    this->content = (uint8_t *)text;
    this->len = length;
    this->char_width_sum = 0;
    this->char_line_sum = 0;
    this->content_refresh = true;
    this->layout_refresh = true;
    this->arabic = false;
    this->thai = false;
    this->hebrew = false;
    gui_text_multilanguage_check(this);
}

void gui_text_set_scope(gui_text_t *this, int16_t x, int16_t y, int16_t w, int16_t h)
{
    this->scope_self = true;
    this->scope_absolute = false;
    this->scope_rect.x1 = x;
    this->scope_rect.y1 = y;
    this->scope_rect.x2 = x + w - 1;
    this->scope_rect.y2 = y + h - 1;
}

void gui_text_set_scope_absolute(gui_text_t *this, int16_t x, int16_t y, int16_t w, int16_t h)
{
    this->scope_self = true;
    this->scope_absolute = true;
    this->scope_rect.x1 = x;
    this->scope_rect.y1 = y;
    this->scope_rect.x2 = x + w - 1;
    this->scope_rect.y2 = y + h - 1;
}

void gui_text_set_font_blend_mode(gui_text_t *this, BLEND_MODE_TYPE blend_mode)
{
    this->font_blend_mode = blend_mode;
}

static uint32_t gradient_color_at(const gui_text_gradient_stop_t *stops, uint8_t count, float t)
{
    if (t <= stops[0].position)
    {
        return stops[0].color.color.argb_full;
    }

    for (uint8_t i = 0; i + 1 < count; i++)
    {
        if (t > stops[i + 1].position)
        {
            continue;
        }

        float span = stops[i + 1].position - stops[i].position;
        float f = (span > 0.0f) ? (t - stops[i].position) / span : 1.0f;
        uint32_t c0 = stops[i].color.color.argb_full;
        uint32_t c1 = stops[i + 1].color.color.argb_full;
        uint32_t out = 0;
        for (int shift = 0; shift <= 24; shift += 8)
        {
            float v0 = (float)((c0 >> shift) & 0xff);
            float v1 = (float)((c1 >> shift) & 0xff);
            out |= (uint32_t)(v0 + (v1 - v0) * f + 0.5f) << shift;
        }
        return out;
    }

    return stops[count - 1].color.color.argb_full;
}

static void gradient_preset_handles(gui_text_gradient_t *grad, gui_text_gradient_dir_t dir)
{
    static const float presets[][4] =
    {
        [GUI_TEXT_GRADIENT_HORIZONTAL]     = {0.0f, 0.5f, 1.0f, 0.5f},
        [GUI_TEXT_GRADIENT_VERTICAL]       = {0.5f, 0.0f, 0.5f, 1.0f},
        [GUI_TEXT_GRADIENT_DIAGONAL_TL_BR] = {0.0f, 0.0f, 1.0f, 1.0f},
        [GUI_TEXT_GRADIENT_DIAGONAL_TR_BL] = {1.0f, 0.0f, 0.0f, 1.0f},
    };
    const float *p = presets[(dir <= GUI_TEXT_GRADIENT_DIAGONAL_TR_BL) ? dir : 0];

    grad->handle_x0 = p[0];
    grad->handle_y0 = p[1];
    grad->handle_x1 = p[2];
    grad->handle_y1 = p[3];
}

static float gradient_clamp_handle(float v)
{
    /* Also rejects NaN, which fails both comparisons. */
    if (!(v >= -1.0f))
    {
        return -1.0f;
    }
    return (v > 2.0f) ? 2.0f : v;
}

void gui_text_set_gradient_box(gui_text_t *this, gui_text_gradient_box_t box)
{
    GUI_ASSERT(this != NULL);

    if (this->gradient == NULL || this->gradient->box == box)
    {
        return;
    }
    this->gradient->box = box;
    this->gradient->bounds_valid = false;
    gui_obj_set_dirty(this);
}

void gui_text_set_gradient_handles(gui_text_t *this, float x0, float y0, float x1, float y1)
{
    GUI_ASSERT(this != NULL);

    if (this->gradient == NULL)
    {
        return;
    }
    this->gradient->handle_x0 = gradient_clamp_handle(x0);
    this->gradient->handle_y0 = gradient_clamp_handle(y0);
    this->gradient->handle_x1 = gradient_clamp_handle(x1);
    this->gradient->handle_y1 = gradient_clamp_handle(y1);
    gui_obj_set_dirty(this);
}

void gui_text_set_gradient(gui_text_t *this, gui_text_gradient_dir_t dir,
                           const gui_text_gradient_stop_t *stops, uint8_t count)
{
    GUI_ASSERT(this != NULL);

    if (stops == NULL || count < 2)
    {
        if (this->gradient != NULL)
        {
            gui_free(this->gradient);
            this->gradient = NULL;
            gui_obj_set_dirty(this);
        }
        return;
    }

    if (count > GUI_TEXT_GRADIENT_MAX_STOPS)
    {
        count = GUI_TEXT_GRADIENT_MAX_STOPS;
    }

    gui_text_gradient_box_t box = GUI_TEXT_GRADIENT_BOX_INK;
    if (this->gradient == NULL)
    {
        this->gradient = gui_malloc(sizeof(gui_text_gradient_t));
        if (this->gradient == NULL)
        {
            return;
        }
    }
    else
    {
        box = this->gradient->box;
    }
    memset(this->gradient, 0, sizeof(gui_text_gradient_t));
    this->gradient->dir = dir;
    this->gradient->box = box;
    gradient_preset_handles(this->gradient, dir);

    gui_text_gradient_stop_t sorted[GUI_TEXT_GRADIENT_MAX_STOPS];
    memset(sorted, 0, sizeof(sorted));
    for (uint8_t i = 0; i < count; i++)
    {
        uint8_t j = i;
        while (j > 0 && sorted[j - 1].position > stops[i].position)
        {
            sorted[j] = sorted[j - 1];
            j--;
        }
        sorted[j] = stops[i];
    }

    for (int i = 0; i < GUI_TEXT_GRADIENT_LUT_SIZE; i++)
    {
        this->gradient->lut[i] = gradient_color_at(sorted, count,
                                                   (float)i / (GUI_TEXT_GRADIENT_LUT_SIZE - 1));
    }

    gui_obj_set_dirty(this);
}


void gui_text_convert_to_img(gui_text_t *this, GUI_FormatType font_img_type)
{
    if (this->len == 0 || this->font_height == 0)
    {
        return;
    }
    void *img;
    gui_img_t *text_img;
    int16_t img_x = 0, img_y = 0;

    gui_font_scale_destroy(this);
    img = gui_text_bmp2img(this, font_img_type, &img_x, &img_y);

    if (this->scale_img == NULL)
    {
        text_img = gui_img_create_from_mem(this, "text_img", img, img_x, img_y, 0, 0);
    }
    else
    {
        text_img = this->scale_img;
        gui_img_set_pos(text_img, img_x, img_y);
        gui_img_set_src(text_img, img, text_img->storage_type);
        text_img->base.w = gui_img_get_width(text_img);
        text_img->base.h = gui_img_get_height(text_img);
        gui_obj_set_dirty(text_img);
    }

    switch (font_img_type)
    {
    case RGB565:
    case RGB888:
        {
            text_img->blend_mode = IMG_FILTER_BLACK;
        }
        break;

    case ARGB8565:
    case ARGB8888:
        {
            text_img->blend_mode = IMG_SRC_OVER_MODE;
        }
        break;

    default:
        break;
    }

    this->scale_img = text_img;
    this->font_type = GUI_FONT_SRC_IMG;
}

void gui_text_layout_measure(gui_text_t *this_widget)
{
    if (this_widget == NULL || this_widget->len == 0)
    {
        return;
    }

    gui_text_rect_t rect = {0};
    rect.x1 = 0;
    rect.y1 = 0;
    rect.x2 = this_widget->base.w - 1;
    rect.y2 = this_widget->base.h - 1;
    rect.xboundleft = 0;
    rect.xboundright = 32767;
    rect.yboundtop = 0;
    rect.yboundbottom = 32767;

    this_widget->content_refresh = true;
    this_widget->layout_refresh = true;

    gui_text_font_load(this_widget, &rect);
    gui_text_font_unload(this_widget);

    this_widget->content_refresh = true;
    this_widget->layout_refresh = true;
}

gui_text_t *gui_text_create(void       *parent,
                            const char *name,
                            int16_t     x,
                            int16_t     y,
                            int16_t     w,
                            int16_t     h)
{
    gui_text_t *text;

    GUI_ASSERT(parent != NULL);
    if (name == NULL)
    {
        name = "DEFAULT_TEXT";
    }

    text = gui_malloc(sizeof(gui_text_t));
    GUI_ASSERT(text != NULL);
    memset(text, 0, sizeof(gui_text_t));

    gui_text_ctor(text, parent, name, x, y, w, h);
    text->font_blend_mode = IMG_SRC_OVER_MODE;
    gui_list_init(&(GET_BASE(text)->child_list));
    if ((GET_BASE(text)->parent) != NULL)
    {
        gui_list_insert_before(&((GET_BASE(text)->parent)->child_list), &(GET_BASE(text)->brother_list));
    }
    GET_BASE(text)->create_done = true;

    return text;
}
