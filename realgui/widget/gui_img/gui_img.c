/*
 * Copyright (c) 2026, Realtek Semiconductor Corporation
 *
 * SPDX-License-Identifier: MIT
 */

/*============================================================================*
 *                        Header Files
 *============================================================================*/
#include <string.h>
#include "gui_img.h"
#include "gui_obj.h"
#include "acc_api.h"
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


/*============================================================================*
 *                           Private Functions
 *============================================================================*/


/**
 * @brief Prepares the GUI image associated with the specified object.
 *
 * This function performs necessary initialization and setup for an image
 * within a GUI object. It may involve configuring settings to ensure the
 * image is ready for display.
 *
 * @param[in] obj A pointer to the `gui_obj_t` object for which the image
 *                preparation is conducted. This object must be properly
 *                initialized before passing to this function.
 */
static void gui_img_release_decoded_cache(gui_img_t *img)
{
    if (img->decoded_cache != NULL)
    {
        draw_img_release_data(img->decoded_cache);
        img->decoded_cache = NULL;
        img->decoded_cache_w = 0;
        img->decoded_cache_h = 0;
    }
}

/* Free what gui_img_draw_cb() decoded for the current frame only. */
static void gui_img_release_frame_decode(gui_img_t *img)
{
    draw_img_t *draw_img = img->draw_img;

    if (draw_img != NULL && draw_img->data != NULL && draw_img->data != img->src_data &&
        draw_img->data != img->decoded_cache)
    {
        draw_img_decode_free(draw_img, (IMG_SOURCE_MODE_TYPE)img->storage_type, img->src_data);
        draw_img->data = img->src_data;
    }
}

static uint32_t gui_img_hash(uint32_t hash, const void *data, size_t len)
{
    const uint8_t *p = data;

    while (len--)
    {
        hash = (hash ^ *p++) * 16777619u; /* FNV-1a */
    }
    return hash;
}

/* Hash what the blit reads instead of the whole struct: the final matrix also
 * carries the moves of every parent, and pointers renewed each frame stay out. */
static uint32_t gui_img_calc_checksum(gui_img_t *_this)
{
    const draw_img_t *img = _this->draw_img;
    uintptr_t src = (uintptr_t)_this->src_data;
    uint32_t attr[] =
    {
        img->opacity_value, _this->blend_mode, _this->high_quality,
        _this->fg_color_set, _this->bg_color_fix, _this->storage_type,
    };
    uint32_t hash = 2166136261u;

    hash = gui_img_hash(hash, &img->matrix, sizeof(img->matrix));
    hash = gui_img_hash(hash, attr, sizeof(attr));
    hash = gui_img_hash(hash, &src, sizeof(src));
    if (_this->need_clip)
    {
        gui_rect_t clip = {0};
        gui_obj_get_clip_rect(GUI_BASE(_this)->parent, &clip);
        hash = gui_img_hash(hash, &clip, sizeof(clip));
    }
    return hash;
}

static void gui_img_render_rect(gui_obj_t *obj)
{
    const draw_img_t *img = ((gui_img_t *)obj)->draw_img;

    if (img == NULL)
    {
        /* Off screen in prepare, then the widget's own timer resized it into
         * view: gui_img_draw_cb() paints nothing this frame. */
        obj->last_render_rect = (gui_rect_t) {0, 0, -1, -1};
        return;
    }

    obj->last_render_rect.x1 = img->img_target_x;
    obj->last_render_rect.y1 = img->img_target_y;
    obj->last_render_rect.x2 = _UI_MIN(img->img_target_x + img->img_target_w - 1, INT16_MAX);
    obj->last_render_rect.y2 = _UI_MIN(img->img_target_y + img->img_target_h - 1, INT16_MAX);
}

static void gui_img_prepare(gui_obj_t *obj)
{
    gui_img_t *_this;
    touch_info_t *tp;
    GUI_UNUSED(tp);

    GUI_ASSERT(obj != NULL);

    _this = (gui_img_t *)obj;
    tp = tp_get_info();

    matrix_translate(_this->t_x, _this->t_y, obj->matrix);
    matrix_rotate(_this->degrees, obj->matrix);
    matrix_scale(_this->scale_x, _this->scale_y, obj->matrix);
    matrix_translate(-_this->f_x, -_this->f_y, obj->matrix);

    if (gui_obj_out_screen(obj))
    {
        return;
    }

    _this->draw_img = gui_malloc(sizeof(draw_img_t));
    GUI_ASSERT(_this->draw_img != NULL);
    memset(_this->draw_img, 0x00, sizeof(draw_img_t));

    _this->draw_img->data = (_this->decoded_cache != NULL) ?
                            _this->decoded_cache : _this->src_data;
    _this->draw_img->blend_mode = _this->blend_mode;
    _this->draw_img->high_quality = _this->high_quality;
    _this->draw_img->opacity_value = obj->parent->opacity_value * _this->opacity_value / UINT8_MAX;
    _this->draw_img->fg_color_set = _this->fg_color_set;
    _this->draw_img->bg_color_fix = _this->bg_color_fix;


    gui_obj_enable_event(obj, GUI_EVENT_TOUCH_PRESSED, "touch");
    gui_obj_enable_event(obj, GUI_EVENT_TOUCH_RELEASED, "touch");
    gui_obj_enable_event(obj, GUI_EVENT_TOUCH_CLICKED, "touch");
    gui_obj_enable_event(obj, GUI_EVENT_TOUCH_DOUBLE_CLICKED, "touch");
    gui_obj_enable_event(obj, GUI_EVENT_TOUCH_TRIPLE_CLICKED, "touch");
    gui_obj_enable_event(obj, GUI_EVENT_TOUCH_LONG, "touch");
    gui_obj_enable_event(obj, GUI_EVENT_TOUCH_MOVE_LEFT, "touch");
    gui_obj_enable_event(obj, GUI_EVENT_TOUCH_MOVE_RIGHT, "touch");

    memcpy(&_this->draw_img->matrix, obj->matrix, sizeof(struct gui_matrix));
    memcpy(&_this->draw_img->inverse, obj->matrix, sizeof(struct gui_matrix));

    matrix_inverse(&_this->draw_img->inverse);
    draw_img_load_scale(_this->draw_img, (IMG_SOURCE_MODE_TYPE)_this->storage_type);

    if (_this->decoded_cache != NULL)
    {
        /* The decoded buffer header is not guaranteed to carry the decoded
         * dimensions (JPEG/PNG loaders return them separately), so restore the
         * width/height saved together with the cache. */
        _this->draw_img->img_w = _this->decoded_cache_w;
        _this->draw_img->img_h = _this->decoded_cache_h;
    }

    draw_img_new_area(_this->draw_img, NULL);


    uint32_t checksum = gui_img_calc_checksum(_this);
    if (checksum != _this->checksum)
    {
        _this->checksum = checksum;
        gui_obj_set_dirty(obj);
    }

    /* Prepare runs for hidden objects too, but those read no backdrop. */
    if (_this->blend_mode == IMG_A8_BLUR && !obj->hidden)
    {
        gui_dirty_region_use_backdrop();
    }
}


/**
 * @brief Callback function for drawing the GUI image.
 *
 * This function is called to render the image within the specified GUI object.
 * It handles all the necessary operations to display the image.
 *
 * @param[in] obj A pointer to the `gui_obj_t` object that contains the image
 *                to be drawn. The image should be prepared in advance using
 *                `gui_img_prepare`.
 */
static void gui_img_draw_cb(gui_obj_t *obj)
{
    GUI_ASSERT(obj != NULL);

    gui_img_t *_this = (gui_img_t *)obj;
    struct gui_dispdev *dc = gui_get_dc();

    if (_this->draw_img == NULL || _this->draw_img->opacity_value == 0)
    {
        return;
    }

    gui_rect_t clip = {0};
    gui_rect_t *clip_rect = NULL;
    int32_t x_start, x_end, y_start, y_end;

    if (_this->need_clip)
    {
        gui_obj_get_clip_rect(obj->parent, &clip);
        clip_rect = &clip;
    }
    if (!draw_img_target_area(_this->draw_img, dc, clip_rect, &x_start, &x_end, &y_start, &y_end))
    {
        return; /* Not in this section, so do not decode for it either. */
    }

    /* Decode once and keep the result across frames (MEMADDR, uncompressed).
     * Other images are decoded in the first section they appear in and freed by
     * gui_img_end(). */
    if (_this->decoded_cache != NULL &&
        _this->draw_img->data != _this->decoded_cache)
    {
        /* The caller changed draw_img->data after prepare (for example
         * gui_img_refresh_draw_data()); the cached copy no longer matches the
         * source, so drop it and decode the new source below. */
        gui_img_release_decoded_cache(_this);
    }
    if (_this->draw_img->data == NULL)
    {
        return; /* Decoding already failed in an earlier section. */
    }
    if (_this->decoded_cache == NULL && _this->draw_img->data == _this->src_data)
    {
        draw_img_decode(_this->draw_img, (IMG_SOURCE_MODE_TYPE)_this->storage_type,
                        _this->src_data);
        if (_this->draw_img->data == NULL)
        {
            /* Decoder failed (gui_acc_jpeg_load/gui_acc_png_load returned
             * NULL). Skip this frame instead of dereferencing NULL in the
             * cacheable test below. */
            return;
        }
#if defined(CONFIG_GUI_IMG_DECODE_CACHE)
        if (_this->draw_img->data != _this->src_data)
        {
            /* JPEG/PNG loaders return the decoded width/height through out
             * parameters and their buffers do not carry a reliable header, so
             * only cache the raw/IDU-decoded output. */
            gui_rgb_data_head_t *src_head = (gui_rgb_data_head_t *)_this->src_data;
            gui_rgb_data_head_t *decoded_head = (gui_rgb_data_head_t *)_this->draw_img->data;
            bool cacheable = (_this->storage_type == IMG_SRC_MEMADDR) &&
                             (src_head != NULL) &&
                             (src_head->jpeg == 0) && (src_head->png == 0) &&
                             (decoded_head->compress == 0);

            if (cacheable)
            {
                _this->decoded_cache = _this->draw_img->data;
                _this->decoded_cache_w = _this->draw_img->img_w;
                _this->decoded_cache_h = _this->draw_img->img_h;
            }
        }
#endif
    }

    GUI_ASSERT(_this->draw_img->data != NULL);
    gui_acc_blit_to_dc(_this->draw_img, dc, clip_rect);
}
/**
 * @brief Cleans up resources associated with the GUI image.
 *
 * This function releases any resources, such as memory or handles, that were
 * allocated for the image within the specified GUI object.
 *
 * @param[in] obj A pointer to the `gui_obj_t` object associated with the image
 *                whose resources are being cleaned up.
 */
static void gui_img_end(gui_obj_t *obj)
{
    GUI_ASSERT(obj != NULL);

    gui_img_t *_this = (gui_img_t *)obj;

    if (_this->draw_img != NULL)
    {
        if (draw_img_acc_end_cb != NULL)
        {
            draw_img_acc_end_cb(_this->draw_img);
        }
        gui_img_release_frame_decode(_this);
        gui_free(_this->draw_img);
        _this->draw_img = NULL;
    }
}


/**
 * @brief Destroys the GUI image and cleans up associated resources.
 *
 * This function is responsible for destroying the image associated with
 * the specified GUI object. It ensures that any resources allocated for
 * the image, such as memory, handles, or buffers, are properly released
 * to prevent memory leaks.
 *
 * @param[in] obj A pointer to the `gui_obj_t` object whose image is to
 *                be destroyed. The object should have been previously
 *                prepared and possibly displayed using related functions.
 *
 * @note After calling this function, the image data associated with the
 *       object is no longer valid and should not be used. This function
 *       should be called when the image is no longer needed.
 */
static void gui_img_destroy(gui_obj_t *obj)
{
    gui_img_t *_this = (gui_img_t *)obj;
    GUI_UNUSED(_this);

    gui_img_release_decoded_cache(_this);

    if (_this->free_on_destroy && _this->src_data != NULL)
    {
        gui_free(_this->src_data);
        _this->src_data = NULL;
        _this->free_on_destroy = false;
    }


}
static gui_rgb_data_head_t gui_img_get_header(gui_img_t *_this)
{
    struct gui_rgb_data_head head = {0};

    if (_this->storage_type == IMG_SRC_FILESYS)
    {
        gui_vfs_file_t *fd = gui_vfs_open(_this->src_data, GUI_VFS_READ);

        if (fd == NULL)
        {
            gui_log("open file fail:%s !\n", (char *)_this->src_data);
        }

        gui_vfs_read(fd, &head, sizeof(head));
        gui_vfs_close(fd);
    }
    else if (_this->storage_type == IMG_SRC_FTL)
    {
        uintptr_t base = (uintptr_t)_this->src_data;
        gui_ftl_read(base, (uint8_t *)&head, sizeof(gui_rgb_data_head_t));
    }
    else if (_this->storage_type == IMG_SRC_MEMADDR)
    {
        memcpy(&head, _this->src_data, sizeof(head));
    }

    return head;
}

static void gui_img_cb(gui_obj_t *obj, T_OBJ_CB_TYPE cb_type)
{
    if (obj != NULL)
    {
        switch (cb_type)
        {
        case OBJ_PRE_PROCESS:
            {
                gui_img_prepare(obj);
            }
            break;

        case OBJ_PROCESS:
            {
                gui_img_draw_cb(obj);
            }
            break;

        case OBJ_POST_PROCESS:
            {
                gui_img_end(obj);
            }
            break;

        case OBJ_DESTROY:
            {
                gui_img_destroy(obj);
            }
            break;

        case OBJ_RENDER_RECT:
            {
                gui_img_render_rect(obj);
            }
            break;

        default:
            break;
        }
    }
}



static void gui_img_ctor(gui_img_t            *_this,
                         gui_obj_t            *parent,
                         const char           *name,
                         IMG_SOURCE_MODE_TYPE  storage_type,
                         void                 *path,
                         int16_t               x,
                         int16_t               y,
                         int16_t               w,
                         int16_t               h)
{
    gui_obj_t *obj = (gui_obj_t *)_this;

    _this->storage_type = storage_type;
    _this->free_on_destroy = false;  /* Default: external memory, don't free */
    _this->f_x = 0;
    _this->f_y = 0;
    _this->t_x = 0;
    _this->t_y = 0;
    _this->scale_x = 1;
    _this->scale_y = 1;
    _this->degrees = 0;
    _this->high_quality = false;
    _this->need_clip = false;
    _this->fg_color_set = GUI_COLOR_ARGB8888(0xFF, 0xFF, 0xFF, 0xFF);
    _this->bg_color_fix = GUI_COLOR_ARGB8888(0xFF, 0xFF, 0xFF, 0xFF);

    gui_obj_ctor(obj, parent, name, x, y, w, h);

    obj->obj_cb = gui_img_cb;
    obj->has_input_process_cb = false;
    obj->has_pre_process_cb = true;
    obj->has_process_cb = true;
    obj->has_post_process_cb = true;
    obj->has_destroy_cb = true;
    obj->has_render_rect_cb = true;
    obj->type = IMAGE_FROM_MEM;

    _this->src_data = (void *)path;

    _this->opacity_value = 255;
    _this->blend_mode = IMG_FILTER_BLACK;
    _this->opacity_value = UINT8_MAX;


    obj->w = gui_img_get_width(_this);
    obj->h = gui_img_get_height(_this);

    gui_rgb_data_head_t head = gui_img_get_header(_this);
    if (head.type == PNG)
    {
        _this->blend_mode = IMG_SRC_OVER_MODE;
    }
    if (head.resize == 0)
    {
        gui_img_scale(_this, 1, 1);
    }
    else if (head.resize == 1) //unsigned char resize:2;//0-no resize;1-50%(x&y);2-70%;3-80%
    {
        gui_img_scale(_this, 2, 2);
        gui_log("resize image!! \n");
    }
    else if (head.resize == 2)
    {
        gui_img_scale(_this, 10.0f / 7.0f, 10.0f / 7.0f);
        gui_log("resize image!! \n");
    }
    else if (head.resize == 3)
    {
        gui_img_scale(_this, 10.0f / 8.0f, 10.0f / 8.0f);
        gui_log("resize image!! \n");
    }
    if (storage_type == IMG_SRC_FILESYS)
    {
        const void *data = gui_vfs_get_file_address(path);
        if (!data)
        {
            /* Fallback: read file into memory */
            gui_vfs_file_t *f = gui_vfs_open(path, GUI_VFS_READ);
            GUI_ASSERT(f != NULL);
            gui_vfs_seek(f, 0, GUI_VFS_SEEK_END);
            int size = gui_vfs_tell(f);

            if (size <= 0)
            {
                gui_vfs_close(f);
                return;
            }
            gui_vfs_seek(f, 0, GUI_VFS_SEEK_SET);
            data = gui_malloc(size);
            GUI_ASSERT(data != NULL);
            gui_vfs_read(f, (void *)data, size);
            gui_vfs_close(f);

            _this->free_on_destroy = true;  /* Allocated memory, must free */
        }
        else
        {
            _this->free_on_destroy = false;  /* XIP memory, don't free */
        }

        _this->storage_type = IMG_SRC_MEMADDR;  /* XIP is also direct memory access */

        gui_free(_this->src_data);

        _this->src_data = (void *)data;

    }

    /* Auto-detect if clipping is needed */
    {
        gui_obj_t *o = obj;
        while (o->parent != NULL)
        {
            o = o->parent;
            if (o->type == WINDOW || o->type == LIST_NOTE)
            {
                if (x < 0 || y < 0 || (x + obj->w) > o->w || (y + obj->h) > o->h)
                {
                    _this->need_clip = true;
                }
                break;
            }
        }
    }
}


/*============================================================================*
 *                           Public Functions
 *============================================================================*/
gui_img_t *gui_img_create_from_mem(void       *parent,
                                   const char *name,
                                   void       *addr,
                                   int16_t     x,
                                   int16_t     y,
                                   int16_t     w,
                                   int16_t     h)
{
    GUI_ASSERT(parent != NULL);

    gui_img_t *_this = gui_malloc(sizeof(gui_img_t));
    GUI_ASSERT(_this != NULL);
    memset(_this, 0x00, sizeof(gui_img_t));
    gui_img_ctor(_this, (gui_obj_t *)parent, name, IMG_SRC_MEMADDR, addr, x, y, w, h);

    gui_list_init(&(GET_BASE(_this)->child_list));
    if ((GET_BASE(_this)->parent) != NULL)
    {
        gui_list_insert_before(&((GET_BASE(_this)->parent)->child_list), &(GET_BASE(_this)->brother_list));
    }
    GET_BASE(_this)->create_done = true;

    return _this;
}

gui_img_t *gui_img_create_from_ftl(void       *parent,
                                   const char *name,
                                   void       *ftl,
                                   int16_t     x,
                                   int16_t     y,
                                   int16_t     w,
                                   int16_t     h)
{
    GUI_ASSERT(parent != NULL);

    gui_img_t *_this = gui_malloc(sizeof(gui_img_t));
    GUI_ASSERT(_this != NULL);
    memset(_this, 0x00, sizeof(gui_img_t));
    gui_img_ctor(_this, (gui_obj_t *)parent, name, IMG_SRC_FTL, ftl, x, y, w, h);

    gui_list_init(&(GET_BASE(_this)->child_list));
    if ((GET_BASE(_this)->parent) != NULL)
    {
        gui_list_insert_before(&((GET_BASE(_this)->parent)->child_list), &(GET_BASE(_this)->brother_list));
    }
    GET_BASE(_this)->create_done = true;

    return _this;
}


gui_img_t *gui_img_create_from_fs(void       *parent,
                                  const char *name,
                                  void       *file,
                                  int16_t     x,
                                  int16_t     y,
                                  int16_t     w,
                                  int16_t     h)
{
    GUI_ASSERT(parent != NULL);
    GUI_ASSERT(file != NULL);

    char *path_copy = gui_strdup((const char *)file);
    GUI_ASSERT(path_copy != NULL);

    gui_img_t *_this = gui_malloc(sizeof(gui_img_t));
    GUI_ASSERT(_this != NULL);
    memset(_this, 0x00, sizeof(gui_img_t));
    gui_img_ctor(_this, (gui_obj_t *)parent, name, IMG_SRC_FILESYS, path_copy, x, y, w, h);

    gui_list_init(&(GET_BASE(_this)->child_list));
    if ((GET_BASE(_this)->parent) != NULL)
    {
        gui_list_insert_before(&((GET_BASE(_this)->parent)->child_list), &(GET_BASE(_this)->brother_list));
    }
    GET_BASE(_this)->create_done = true;

    return _this;
}

uint16_t gui_img_get_width(gui_img_t *_this)
{
    if (_this->storage_type == IMG_SRC_FILESYS)
    {
        struct gui_rgb_data_head head;
        head.w = 0;
        gui_vfs_file_t *fd = gui_vfs_open(_this->src_data, GUI_VFS_READ);

        if (fd == NULL)
        {
            gui_log("open file fail:%s !\n", (char *)_this->src_data);
        }

        gui_vfs_read(fd, &head, sizeof(head));
        gui_vfs_close(fd);
        return head.w;
    }
    else if (_this->storage_type == IMG_SRC_FTL)
    {
        struct gui_rgb_data_head head;
        uintptr_t base = (uintptr_t)_this->src_data;
        gui_ftl_read(base, (uint8_t *)&head, sizeof(gui_rgb_data_head_t));
        return head.w;
    }
    else if (_this->storage_type == IMG_SRC_MEMADDR)
    {
        gui_rgb_data_head_t *head = (gui_rgb_data_head_t *)_this->src_data;
        return head->w;
    }

    return 0;
}

uint16_t gui_img_get_height(gui_img_t *_this)
{
    if (_this->storage_type == IMG_SRC_FILESYS)
    {
        struct gui_rgb_data_head head;
        head.h = 0;
        gui_vfs_file_t *fd = gui_vfs_open(_this->src_data, GUI_VFS_READ);

        if (fd == NULL)
        {
            gui_log("open file fail:%s !\n", (char *)_this->src_data);
        }

        gui_vfs_read(fd, &head, sizeof(head));
        gui_vfs_close(fd);
        return head.h;
    }
    else if (_this->storage_type == IMG_SRC_FTL)
    {
        struct gui_rgb_data_head head;
        uintptr_t base = (uintptr_t)_this->src_data;
        gui_ftl_read(base, (uint8_t *)&head, sizeof(gui_rgb_data_head_t));
        return head.h;
    }
    else if (_this->storage_type == IMG_SRC_MEMADDR)
    {
        gui_rgb_data_head_t *head = (gui_rgb_data_head_t *)_this->src_data;
        return head->h;
    }

    return 0;
}

void gui_img_refresh_size(gui_img_t *_this)
{
    // gui_image_load_scale(_this->draw_img);
    _this->base.w = gui_img_get_width(_this);
    _this->base.h = gui_img_get_height(_this);
}

void gui_img_refresh_draw_data(gui_img_t  *this)
{
    GUI_ASSERT(GUI_BASE(this)->type == IMAGE_FROM_MEM);
    GUI_ASSERT(this->src_data != NULL);

    gui_img_release_frame_decode(this);
    gui_img_release_decoded_cache(this);

    if (this->draw_img != NULL)
    {
        this->draw_img->data = this->src_data;
    }
    gui_obj_set_dirty(this);
}

void gui_img_set_mode(gui_img_t *_this, BLEND_MODE_TYPE mode)
{
    GUI_ASSERT(_this != NULL);

    _this->blend_mode = mode;
}

void gui_img_set_quality(gui_img_t *_this, bool high_quality)
{
    GUI_ASSERT(_this != NULL);

    _this->high_quality = high_quality;
}

void gui_img_set_attribute(gui_img_t  *_this,
                           const char *name,
                           void       *path,
                           int16_t     x,
                           int16_t     y)
{
    GUI_UNUSED(_this);
    GUI_UNUSED(name);
    GUI_UNUSED(path);
    GUI_UNUSED(x);
    GUI_UNUSED(y);
    gui_log("gui_img_set_attribute: Deprecated! \r\nUse 'void gui_img_set_src(gui_img_t  *_this, const uint8_t *file_pointer, uint32_t storage_type)' instead.\n");
    gui_log("Use 'void gui_img_set_pos(gui_img_t  *_this, int16_t x, int16_t y)' instead.\n");
    GUI_ASSERT(0);
}
void gui_img_set_pos(gui_img_t  *_this,
                     int16_t     x,
                     int16_t     y)
{
    GUI_ASSERT(_this != NULL);

    _this->base.x = x;
    _this->base.y = y;
}

void gui_img_set_image_data(gui_img_t  *_this, const uint8_t *file_pointer)
{
    GUI_UNUSED(_this);
    GUI_UNUSED(file_pointer);
    gui_log("gui_img_set_image_data: Deprecated! \r\nUse 'void gui_img_set_src(gui_img_t  *_this, const uint8_t *file_pointer, uint32_t storage_type)' instead.\n");
    GUI_ASSERT(0);
}

void gui_img_set_src(gui_img_t  *_this, const uint8_t *file_pointer, uint32_t storage_type)
{
    GUI_ASSERT(GUI_BASE(_this)->type == IMAGE_FROM_MEM);
    GUI_ASSERT(file_pointer != NULL);
    GUI_ASSERT(storage_type <= IMG_SRC_FTL);

    /* Resolve the new source before touching the current one: the FILESYS
     * fallback can fail (size <= 0) and must leave the widget, including its
     * decoded cache and draw_img->data, unchanged. */
    const void *new_data = NULL;
    bool new_free = false;
    uint32_t new_storage = storage_type;

    if (storage_type == IMG_SRC_FILESYS)
    {
        new_data = gui_vfs_get_file_address((const char *)file_pointer);
        if (new_data == NULL)
        {
            /* Fallback: read file into memory */
            gui_vfs_file_t *f = gui_vfs_open((const char *)file_pointer, GUI_VFS_READ);
            GUI_ASSERT(f != NULL);
            gui_vfs_seek(f, 0, GUI_VFS_SEEK_END);
            int size = gui_vfs_tell(f);

            if (size <= 0)
            {
                gui_vfs_close(f);
                return;
            }
            gui_vfs_seek(f, 0, GUI_VFS_SEEK_SET);
            new_data = gui_malloc(size);
            GUI_ASSERT(new_data != NULL);
            gui_vfs_read(f, (void *)new_data, size);
            gui_vfs_close(f);
            new_free = true;  /* Allocated memory, must free */
        }

        new_storage = IMG_SRC_MEMADDR;  /* XIP is also direct memory access */
    }
    else
    {
        new_data = file_pointer;
    }

    /* The new source is valid. Drop the old cache and owned source. */
    gui_img_release_frame_decode(_this);
    gui_img_release_decoded_cache(_this);
    if (_this->free_on_destroy && _this->src_data != NULL)
    {
        gui_free(_this->src_data);
        _this->src_data = NULL;
    }

    _this->src_data = (void *)new_data;
    _this->free_on_destroy = new_free;
    _this->storage_type = new_storage;

    /* prepare() runs before the caller's timer, so draw_img still carries the
     * old source and the target rect derived from it. Rebuild both here. */
    if (_this->draw_img != NULL)
    {
        _this->draw_img->data = _this->src_data;
        draw_img_load_scale(_this->draw_img, (IMG_SOURCE_MODE_TYPE)_this->storage_type);
        draw_img_new_area(_this->draw_img, NULL);
        _this->checksum = gui_img_calc_checksum(_this);
    }

    /* Unconditional: the checksum in gui_img_prepare() misses a swap that lands
     * on a reused heap address. */
    gui_obj_set_dirty(_this);
}

const uint8_t *gui_img_get_image_data(gui_img_t  *_this)
{
    GUI_ASSERT(GUI_BASE(_this)->type == IMAGE_FROM_MEM);
    return _this->src_data;
}
void gui_img_set_opacity(gui_img_t *_this, unsigned char opacity_value)
{
    _this->opacity_value = opacity_value;
}


void gui_img_set_focus(gui_img_t *_this, float f_x, float f_y)
{
    GUI_ASSERT(GUI_BASE(_this)->type == IMAGE_FROM_MEM);

    _this->f_x = f_x;
    _this->f_y = f_y;
}


void gui_img_rotation(gui_img_t *_this, float degrees)
{
    GUI_ASSERT(GUI_BASE(_this)->type == IMAGE_FROM_MEM);

    _this->degrees = degrees;
}

void gui_img_scale(gui_img_t *_this, float scale_x, float scale_y)
{
    GUI_ASSERT(GUI_BASE(_this)->type == IMAGE_FROM_MEM);
    _this->scale_x = scale_x;
    _this->scale_y = scale_y;
}

void gui_img_translate(gui_img_t *_this, float t_x, float t_y)
{
    GUI_ASSERT(GUI_BASE(_this)->type == IMAGE_FROM_MEM);
    _this->t_x = t_x;
    _this->t_y = t_y;
}
float gui_img_get_scale_x(gui_img_t *_this)
{
    GUI_ASSERT(GUI_BASE(_this)->type == IMAGE_FROM_MEM);
    return _this->scale_x;
}
float gui_img_get_scale_y(gui_img_t *_this)
{
    GUI_ASSERT(GUI_BASE(_this)->type == IMAGE_FROM_MEM);
    return _this->scale_y;
}
float gui_img_get_degrees(gui_img_t *_this)
{
    GUI_ASSERT(GUI_BASE(_this)->type == IMAGE_FROM_MEM);
    return _this->degrees;
}
float gui_img_get_c_x(gui_img_t *_this)
{
    GUI_ASSERT(GUI_BASE(_this)->type == IMAGE_FROM_MEM);
    return _this->f_x;

}
float gui_img_get_c_y(gui_img_t *_this)
{
    GUI_ASSERT(GUI_BASE(_this)->type == IMAGE_FROM_MEM);
    return _this->f_y;
}
float gui_img_get_t_x(gui_img_t *_this)
{
    GUI_ASSERT(GUI_BASE(_this)->type == IMAGE_FROM_MEM);
    return _this->t_x;
}
float gui_img_get_t_y(gui_img_t *_this)
{
    GUI_ASSERT(GUI_BASE(_this)->type == IMAGE_FROM_MEM);
    return _this->t_y;
}

void gui_img_skew_x(gui_img_t *_this, float degrees)
{
    (void)_this;
    (void)degrees;

}

void gui_img_skew_y(gui_img_t *_this, float degrees)
{
    (void)_this;
    (void)degrees;
}

void gui_img_a8_recolor(gui_img_t *_this, uint32_t fg_color_set)
{
    GUI_ASSERT(GUI_BASE(_this)->type == IMAGE_FROM_MEM);
    gui_img_set_mode(_this, IMG_2D_SW_FIX_A8_FG);
    _this->fg_color_set = fg_color_set;
}

void gui_img_a8_fix_bg(gui_img_t *_this, uint32_t bg_color_fix)
{
    GUI_ASSERT(GUI_BASE(_this)->type == IMAGE_FROM_MEM);
    _this->bg_color_fix = bg_color_fix;
    gui_img_set_mode(_this, IMG_2D_SW_FIX_A8_BGFG);
}

void gui_img_a8_mix_alpha(gui_img_t *_this, uint8_t alpha_mix)
{
    GUI_ASSERT(GUI_BASE(_this)->type == IMAGE_FROM_MEM);
    _this->opacity_value = alpha_mix;
}

void gui_img_a8_blur_degree(gui_img_t *_this, uint8_t blur_degree)
{
    GUI_ASSERT(GUI_BASE(_this)->type == IMAGE_FROM_MEM);
    _this->opacity_value = blur_degree;
}

void gui_img_clip(gui_img_t *_this, bool clip)
{
    GUI_ASSERT(GUI_BASE(_this)->type == IMAGE_FROM_MEM);
    _this->need_clip = clip;
}

