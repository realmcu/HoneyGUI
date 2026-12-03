/*
 * Copyright (c) 2026, Realtek Semiconductor Corporation
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*============================================================================*
 *               Define to prevent recursive inclusion
 *============================================================================*/
#ifndef __L3_H__
#define __L3_H__
#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================*
 *                            Header Files
 *============================================================================*/
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include "l3_common.h"

/*============================================================================*
 *                               Types
 *============================================================================*/
typedef struct l3_model_ops l3_model_ops_t;
typedef struct l3_model_base l3_model_base_t;

/**
 * @brief Callback type for global transformations.
 *
 * This callback is used to apply transformations to the entire 3D model,
 * including world coordinates and camera coordinates.
 */
typedef void (*l3_global_transform_cb)(l3_model_base_t *__this);

/**
 * @brief Callback type for face-specific transformations.
 *
 * This callback is used to apply transformations to a specific face of the 3D model.
 * @param face_index The index of the face to transform.
 */
typedef void (*l3_face_transform_cb)(l3_model_base_t *__this,
                                     size_t face_index/*face offset*/);


struct l3_model_base
{
    // operation interface
    const l3_model_ops_t *ops;

    // common data
    l3_canvas_t canvas;
    int16_t x;
    int16_t y;
    float viewPortWidth;
    float viewPortHeight;
    l3_world_t world;
    l3_camera_t camera;
    l3_point_light_t lighting;
    l3_draw_rect_img_t *combined_img;
    L3_DRAW_TYPE draw_type;

    void *raw_data;
    l3_deformation_state_t deformation;

    void *user_data;  // User-defined data pointer for custom usage

};

struct l3_model_ops
{
    void (*push)(l3_model_base_t *_this, l3_3x3_matrix_t *parent_matrix);
    void (*draw)(l3_model_base_t *_this);
    void (*model_free)(l3_model_base_t *_this);

    void (*set_global_transform)(l3_model_base_t *_this, l3_global_transform_cb cb);
    void (*set_face_transform)(l3_model_base_t *_this, l3_face_transform_cb cb);
    void (*set_target_canvas)(l3_model_base_t *_this, uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                              uint16_t bit_depth, uint8_t *canvas);
    void (*set_face_image)(l3_model_base_t *_this, uint8_t face_index, void *image_addr);
    void (*set_material_texture)(l3_model_base_t *_this, uint32_t material_index,
                                 void *texture_data);
    bool (*on_click)(l3_model_base_t *_this, int16_t x, int16_t y);
    void (*trigger_deformation)(l3_model_base_t *_this, int16_t screen_x, int16_t screen_y,
                                float radius, float depth, float duration);

};


/*============================================================================*
 *                            Functions
 *============================================================================*/

/**
 * @brief Create a new 3D model.
 *
 * @param desc_addr Address of the model descriptor.
 * @param draw_type Drawing type for the model.
 * @param x X-coordinate of the model.
 * @param y Y-coordinate of the model.
 * @param view_w Width of the view.
 * @param view_h Height of the view.
 * @return Pointer to the created 3D model.
 */
l3_model_base_t *l3_create_model(void           *desc_addr,
                                 L3_DRAW_TYPE    draw_type,
                                 int16_t         x,
                                 int16_t         y,
                                 int16_t         view_w,
                                 int16_t         view_h);

/**
 * @brief Create a new 3D model from ftl.
 *
 * @param desc_addr Address of the model descriptor.
 * @param draw_type Drawing type for the model.
 * @param x X-coordinate of the model.
 * @param y Y-coordinate of the model.
 * @param view_w Width of the view.
 * @param view_h Height of the view.
 * @return Pointer to the created 3D model.
 */
l3_model_base_t *l3_create_model_ftl(void            *desc_addr,
                                     L3_DRAW_TYPE     draw_type,
                                     int16_t          x,
                                     int16_t          y,
                                     int16_t          w,
                                     int16_t          h);

/**
 * @brief Create a new 3D model from a file system file.
 *
 * @param path Path of the model descriptor file in the virtual file system.
 * @param draw_type Drawing type for the model.
 * @param x X-coordinate of the model.
 * @param y Y-coordinate of the model.
 * @param w Width of the view.
 * @param h Height of the view.
 * @return Pointer to the created 3D model, or NULL on failure.
 */
l3_model_base_t *l3_create_model_fs(const char      *path,
                                    L3_DRAW_TYPE     draw_type,
                                    int16_t          x,
                                    int16_t          y,
                                    int16_t          w,
                                    int16_t          h);
/**
 * @brief Push the model's state to the rendering pipeline.
 *
 * @param _this Pointer to the 3D base model.
 * @param parent_matrix Pointer to the parent matrix.
 */
void l3_push(l3_model_base_t *_this, l3_3x3_matrix_t *parent_matrix);

/**
 * @brief Render the model.
 *
 * @param _this Pointer to the 3D base model.
 */
void l3_draw(l3_model_base_t *_this);

/**
 * @brief Free the memory allocated for the 3D model.
 *
 * @param _this Pointer to the 3D base model.
 */
void l3_free_model(l3_model_base_t *_this);

/**
 * @brief Set global transform callback.
 *
 * @param _this Pointer to the 3D base model.
 * @param cb Set callback functions for the world coordinate system, camera coordinate system,
 *           and light source for all faces.
 */
void l3_set_global_transform(l3_model_base_t *_this, l3_global_transform_cb cb);

/**
 * @brief Set the model-level point light.
 *
 * Calling this enables per-pixel point lighting for every material of the
 * model, textured or solid color. position[] is in view space. Models that
 * never call it keep flat shading.
 *
 * @param _this Pointer to the 3D base model.
 * @param lighting Ambient, diffuse, specular plus the view-space position.
 */
void l3_set_point_light(l3_model_base_t *_this, const l3_point_light_t *lighting);

/**
 * @brief Set face transform callback.
 *
 * @param _this Pointer to the 3D base model.
 * @param cb Set callback functions for the world coordinate system, camera coordinate system,
 *           and light source for the specified face
 */
void l3_set_face_transform(l3_model_base_t *_this, l3_face_transform_cb cb);

/**
 * @brief Set the target canvas for rendering.
 *
 * @param _this Pointer to the 3D base model.
 * @param x X-coordinate of the canvas.
 * @param y Y-coordinate of the canvas.
 * @param w Width of the canvas.
 * @param h Height of the canvas.
 * @param bit_depth Bit depth of the canvas.
 * @param canvas Pointer to the canvas buffer.
 */
void l3_set_target_canvas(l3_model_base_t *_this, \
                          uint16_t x, uint16_t y, \
                          uint16_t w, uint16_t h, \
                          uint16_t bit_depth, \
                          uint8_t *canvas);

/**
 * @brief Set the image for a specific face of the model.
 *
 * @param _this Pointer to the 3D base model.
 * @param face_index Index of the face.
 * @param image_addr Address of the image data.
 */
void l3_set_face_image(l3_model_base_t *_this, uint8_t face_index, void *image_addr);

/**
 * @brief Set the texture for a material.
 *
 * OBJ triangle and rectangle faces and glTF primitives all reference materials,
 * so this is the common texture replacement entry point.
 *
 * @param _this Pointer to the 3D base model.
 * @param material_index Index of the material.
 * The replacement texture must have the same dimensions and format as the
 * material texture already stored in the descriptor.
 *
 * @param texture_data Lite3D image data, including the image header.
 */
void l3_set_material_texture(l3_model_base_t *_this, uint32_t material_index,
                             void *texture_data);

/**
 * @brief Check if the model is clicked at the specified coordinates.
 *
 * @param _this Pointer to the 3D base model.
 * @param x X-coordinate of the click.
 * @param y Y-coordinate of the click.
 * @return True if the model is clicked, false otherwise.
 */
bool l3_model_on_click(l3_model_base_t *_this, int x, int y);

/**
 * @brief Trigger deformation effect at the clicked position.
 *
 * @param _this Pointer to the 3D base model.
 * @param screen_x Screen X-coordinate of the click.
 * @param screen_y Screen Y-coordinate of the click.
 * @param radius Effect radius in screen space.
 * @param depth Maximum deformation depth.
 * @param duration Animation duration in seconds.
 */
void l3_model_trigger_deformation(l3_model_base_t *_this, int16_t screen_x, int16_t screen_y,
                                  float radius, float depth, float duration);

/**
 * @brief Get the version of the Lite 3D library.
 *
 * @return Pointer to the version string.
 */
char *l3_version(void);

extern void *(*l3_malloc_imp)(size_t size);
extern void (*l3_free_imp)(void *ptr);
extern int (*l3_ftl_read_imp)(uintptr_t addr, uint8_t *buf, uint32_t len);
extern void *(*l3_fs_load_imp)(const char *path, bool *need_free);
extern uint32_t (*l3_get_time_ms_imp)(void);
extern void (*l3_draw_tria_to_canvas_imp)(l3_draw_tria_img_t *image,
                                          l3_draw_rect_img_t *combined_image, float *zbuffer);
extern void (*l3_draw_rect_img_to_canvas_imp)(l3_draw_rect_img_t *image, l3_canvas_t *dc,
                                              l3_rect_t *rect);

#ifdef __cplusplus
}
#endif

#endif
