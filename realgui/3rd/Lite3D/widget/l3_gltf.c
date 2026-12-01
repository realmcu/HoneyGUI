/*
 * Copyright (c) 2026, Realtek Semiconductor Corporation
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*============================================================================*
 *                        Header Files
 *============================================================================*/
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <assert.h>
#include <stdint.h>
#include "l3_common.h"
#include "l3_gltf.h"
#include "l3_rect_raster.h"

/*============================================================================*
 *                               Types
 *============================================================================*/

static const l3_model_ops_t gltf_model_ops =
{
    .push = l3_gltf_push,
    .draw = l3_gltf_draw,
    .model_free = l3_free_gltf_model,

    .set_global_transform = l3_gltf_set_global_transform,
    .set_face_transform = NULL,
    .set_target_canvas = l3_gltf_set_target_canvas,
    .set_face_image = NULL,
    .set_material_texture = l3_gltf_set_material_texture,
    .on_click = l3_gltf_model_on_click,
    .trigger_deformation = l3_gltf_trigger_deformation,
};
/*============================================================================*
 *                           Private Functions
 *============================================================================*/
static float get_animation_duration(l3_gltf_single_animation_t *anim)
{
    float max_duration = 0.0f;

    for (uint32_t i = 0; i < anim->sampler_count; ++i)
    {
        l3_gltf_sampler_t *sampler = &anim->samplers[i];
        if (sampler->input_count > 0 && sampler->input_data)
        {
            // The input_data stores timestamps, and the last timestamp represents the end time of this sampler.
            float last_time = sampler->input_data[sampler->input_count - 1];
            if (last_time > max_duration)
            {
                max_duration = last_time;
            }
        }
    }
    return max_duration;
}

static l3_gltf_model_description_t *l3_load_gltf_description(void *desc_addr)
{
    unsigned char *ptr = (unsigned char *)desc_addr;
    l3_desc_file_head_t *file_head = (l3_desc_file_head_t *)ptr;
    if (file_head->face_type != LITE_3D_FACE_TRIANGLE)
    {
        return NULL;
    }
    g3m_header_t *header = (g3m_header_t *)(ptr + file_head->payload_offset);

    int                     *roots_on_disk      = (int *)(ptr + header->scene_roots_offset);
    g3m_node_on_disk_t      *nodes_on_disk      = (g3m_node_on_disk_t *)(ptr + header->nodes_offset);
    g3m_mesh_on_disk_t      *meshes_on_disk     = (g3m_mesh_on_disk_t *)(ptr + header->meshes_offset);
    g3m_primitive_on_disk_t *primitives_on_disk = (g3m_primitive_on_disk_t *)(
                                                      ptr + header->primitives_offset);
    g3m_skin_on_disk_t      *skins_on_disk      = (g3m_skin_on_disk_t *)(ptr + header->skins_offset);
    g3m_channel_on_disk_t   *channels_on_disk   = (g3m_channel_on_disk_t *)(
                                                      ptr + header->channels_offset);
    g3m_sampler_on_disk_t   *samplers_on_disk   = (g3m_sampler_on_disk_t *)(
                                                      ptr + header->samplers_offset);
    g3m_animation_on_disk_t *animations_on_disk = (g3m_animation_on_disk_t *)(
                                                      ptr + header->animations_offset);
    g3m_material_on_disk_t  *materials_on_disk  = (g3m_material_on_disk_t *)(
                                                      ptr + header->materials_offset);
    g3m_texture_on_disk_t   *textures_on_disk   = (g3m_texture_on_disk_t *)(
                                                      ptr + header->textures_offset);
    unsigned char           *data_blob_base     = ptr + header->data_blob_offset;

    // 1. Allocate memory for the model description structure.
    l3_gltf_model_description_t *desc = (l3_gltf_model_description_t *)l3_malloc(sizeof(
            l3_gltf_model_description_t));
    if (!desc)
    {
        return NULL;
    }
    memset(desc, 0, sizeof(l3_gltf_model_description_t));
    desc->scene_root_count = header->scene_root_count;
    desc->node_count = header->node_count;
    desc->mesh_count = header->mesh_count;
    desc->skin_count = header->skin_count;
    desc->material_count = header->material_count;

    // 2. Allocate memory for the top-level arrays.
    desc->nodes = (l3_gltf_node_t *)l3_malloc(sizeof(l3_gltf_node_t) * desc->node_count);
    if (!desc->nodes)
    {
        l3_free(desc);
        return NULL;
    }
    memset(desc->nodes, 0, sizeof(l3_gltf_node_t) * desc->node_count);

    desc->meshes = (l3_gltf_mesh_t *)l3_malloc(sizeof(l3_gltf_mesh_t) * desc->mesh_count);
    if (!desc->meshes)
    {
        l3_free(desc->nodes);
        l3_free(desc);
        return NULL;
    }
    memset(desc->meshes, 0, sizeof(l3_gltf_mesh_t) * desc->mesh_count);

    l3_gltf_primitive_t *all_primitives_ram = (l3_gltf_primitive_t *)l3_malloc(sizeof(
                                                                                   l3_gltf_primitive_t) * header->primitive_count);
    if (!all_primitives_ram)
    {
        l3_free(desc->meshes);
        l3_free(desc->nodes);
        l3_free(desc);
        return NULL;
    }
    memset(all_primitives_ram, 0, sizeof(l3_gltf_primitive_t) * header->primitive_count);

    if (desc->skin_count > 0)
    {
        desc->skins = (l3_gltf_skin_t *)l3_malloc(sizeof(l3_gltf_skin_t) * desc->skin_count);
        if (!desc->skins)
        {
            l3_free(all_primitives_ram);
            l3_free(desc->meshes);
            l3_free(desc->nodes);
            l3_free(desc);
            return NULL;
        }
        memset(desc->skins, 0, sizeof(l3_gltf_skin_t) * desc->skin_count);
    }

    desc->materials = (l3_gltf_material_t *)l3_malloc(sizeof(l3_gltf_material_t) *
                                                      desc->material_count);
    if (!desc->materials)
    {
        if (desc->skins) { l3_free(desc->skins); }
        l3_free(all_primitives_ram);
        l3_free(desc->meshes);
        l3_free(desc->nodes);
        l3_free(desc);
        return NULL;
    }
    memset(desc->materials, 0, sizeof(l3_gltf_material_t) * desc->material_count);

    // 2. Pointer Redirection
    // 2.1 Scene root
    desc->scene_root_indices = (int *)roots_on_disk;

    // 2.2 Node Reconstruction
    for (uint32_t i = 0; i < desc->node_count; ++i)
    {
        g3m_node_on_disk_t *src_node = &nodes_on_disk[i];
        l3_gltf_node_t *dst_node = &desc->nodes[i];

        memcpy(dst_node->translation, src_node->translation, sizeof(float) * 3);
        memcpy(dst_node->rotation, src_node->rotation, sizeof(float) * 4);
        memcpy(dst_node->scale, src_node->scale, sizeof(float) * 3);

        dst_node->mesh_index = src_node->mesh_index;
        dst_node->parent_index = src_node->parent_index;
        dst_node->num_children = src_node->children_count;
        dst_node->skin_index = src_node->skin_index;

        if (src_node->children_count > 0)
        {
            dst_node->children_indices = (int *)(data_blob_base + src_node->children_offset);
        }
        else
        {
            dst_node->children_indices = NULL;
        }
    }

    // 2.3 Mesh Reconstruction
    for (uint32_t i = 0; i < desc->mesh_count; ++i)
    {
        g3m_mesh_on_disk_t *src_mesh = &meshes_on_disk[i];
        l3_gltf_mesh_t *dst_mesh = &desc->meshes[i];

        dst_mesh->primitive_count = src_mesh->primitive_count;
        dst_mesh->primitives =
            &all_primitives_ram[src_mesh->primitive_start_index];
    }

    // 2.4 Primitive Reconstruction
    for (uint32_t i = 0; i < header->primitive_count; ++i)
    {
        g3m_primitive_on_disk_t *src_prim = &primitives_on_disk[i];
        l3_gltf_primitive_t *dst_prim = &all_primitives_ram[i];

        dst_prim->triangle_count = src_prim->triangle_count;
        dst_prim->triangles = (l3_gltf_triangle_t *)(data_blob_base +
                                                     src_prim->triangles_offset);

        if (src_prim->material_index != -1)
        {
            dst_prim->material = &desc->materials[src_prim->material_index];
        }
        else
        {
            dst_prim->material = NULL;
        }
    }

    // 2.5 Skin Reconstruction
    for (uint32_t i = 0; i < desc->skin_count; ++i)
    {
        g3m_skin_on_disk_t *src_skin = &skins_on_disk[i];
        l3_gltf_skin_t *dst_skin = &desc->skins[i];

        dst_skin->joint_count = src_skin->joints_count;
        dst_skin->joint_indices = (uint32_t *)(data_blob_base + src_skin->joints_offset);
        dst_skin->inverse_bind_matrices = (l3_4x4_matrix_t *)(data_blob_base +
                                                              src_skin->inverse_bind_matrices_offset);
        dst_skin->joint_matrices = (l3_4x4_matrix_t *)l3_malloc(sizeof(l3_4x4_matrix_t) *
                                                                dst_skin->joint_count);
        for (uint32_t j = 0; j < dst_skin->joint_count; ++j)
        {
            l3_4x4_matrix_identity(&dst_skin->joint_matrices[j]);
        }
    }

    // 2.6 / 2.7 Animation Reconstruction (all animations)
    desc->animation_count = header->animation_count;
    desc->active_animation = 0;
    if (header->animation_count > 0)
    {
        desc->animations = (l3_gltf_single_animation_t *)l3_malloc(
                               sizeof(l3_gltf_single_animation_t) * header->animation_count);
        memset(desc->animations, 0, sizeof(l3_gltf_single_animation_t) * header->animation_count);

        for (uint32_t a = 0; a < header->animation_count; ++a)
        {
            g3m_animation_on_disk_t *src_anim = &animations_on_disk[a];
            l3_gltf_single_animation_t *dst_anim = &desc->animations[a];

            // Samplers of this animation (slice of the flat samplers array)
            dst_anim->sampler_count = src_anim->sampler_count;
            dst_anim->samplers = (l3_gltf_sampler_t *)l3_malloc(sizeof(l3_gltf_sampler_t) *
                                                                dst_anim->sampler_count);
            for (uint32_t i = 0; i < src_anim->sampler_count; ++i)
            {
                g3m_sampler_on_disk_t *src_sampler = &samplers_on_disk[src_anim->sampler_start + i];
                l3_gltf_sampler_t *dst_sampler = &dst_anim->samplers[i];

                dst_sampler->interpolation = (gltf_interpolation_type_t)src_sampler->interpolation_type;
                dst_sampler->input_count = src_sampler->input_count;
                dst_sampler->output_count = src_sampler->output_count;
                dst_sampler->output_type = (gltf_data_type)src_sampler->output_type;

                dst_sampler->input_data = (float *)(uintptr_t)(data_blob_base + src_sampler->input_offset);
                dst_sampler->output_data = (float *)(uintptr_t)(data_blob_base + src_sampler->output_offset);
            }

            // Channels of this animation (slice of the flat channels array)
            dst_anim->channel_count = src_anim->channel_count;
            dst_anim->channels = (l3_gltf_channel_t *)l3_malloc(sizeof(l3_gltf_channel_t) *
                                                                dst_anim->channel_count);
            for (uint32_t i = 0; i < src_anim->channel_count; ++i)
            {
                g3m_channel_on_disk_t *src_channel = &channels_on_disk[src_anim->channel_start + i];
                l3_gltf_channel_t *dst_channel = &dst_anim->channels[i];

                // sampler_index is relative to this animation's sampler slice
                dst_channel->sampler_index = src_channel->sampler_index;
                dst_channel->target_node_index = src_channel->target_node_index;
                dst_channel->target_path = (gltf_animation_path_t)src_channel->target_path;
            }

            dst_anim->duration = get_animation_duration(dst_anim);
            dst_anim->animation_time = 0.0f;
        }
    }

    // 2.8 Material Reconstruction
    // Old descriptors have no emissive field; derive the record stride from the
    // gap between the material and texture sections (8 bytes old, 12 bytes new).
    size_t material_stride = sizeof(g3m_material_on_disk_t);
    if (desc->material_count > 0 && header->textures_offset > header->materials_offset)
    {
        size_t disk_stride = (header->textures_offset - header->materials_offset) /
                             desc->material_count;
        if (disk_stride < material_stride)
        {
            material_stride = disk_stride;
        }
    }
    for (uint32_t i = 0; i < desc->material_count; ++i)
    {
        g3m_material_on_disk_t *src_mat =
            (g3m_material_on_disk_t *)((uint8_t *)materials_on_disk + i * material_stride);
        l3_gltf_material_t *dst_mat = &desc->materials[i];

        memcpy(dst_mat->base_color, src_mat->base_color, sizeof(uint8_t) * 4);
        dst_mat->emissive = (material_stride >= sizeof(g3m_material_on_disk_t)) ?
                            src_mat->emissive : 0.0f;

        if (src_mat->texture_index != -1)
        {
            g3m_texture_on_disk_t *tex_disk = &textures_on_disk[src_mat->texture_index];
            dst_mat->texture_data = (unsigned char *)(data_blob_base +
                                                      tex_disk->data_offset);
            dst_mat->texture_length = tex_disk->data_size;
        }
        else
        {
            dst_mat->texture_data = NULL;
            dst_mat->texture_length = 0;
        }
    }

    // gui_log("Header Size:         %zu bytes\n", sizeof(g3m_header_t));
    // gui_log("Nodes Array Size:    %zu bytes\n", sizeof(g3m_node_on_disk_t) * header->node_count);
    // gui_log("Meshes Array Size:   %zu bytes\n", sizeof(g3m_mesh_on_disk_t) * header->mesh_count);
    // gui_log("Primitives Array Size:%zu bytes\n", sizeof(g3m_primitive_on_disk_t) * header->primitive_count);
    // gui_log("Materials Array Size:%zu bytes\n", sizeof(g3m_material_on_disk_t) * header->material_count);
    // gui_log("Textures Array Size:%zu bytes\n", sizeof(g3m_texture_on_disk_t) * header->texture_count);
    // gui_log("Skins Array Size:%zu bytes\n", sizeof(g3m_skin_on_disk_t) * header->skin_count);
    // gui_log("Channels Array Size:%zu bytes\n", sizeof(g3m_channel_on_disk_t) * header->channel_count);
    // gui_log("Samplers Array Size:%zu bytes\n", sizeof(g3m_sampler_on_disk_t) * header->sampler_count);

    return desc;
}

/*============================================================================*
 *                           Public Functions
 *============================================================================*/

l3_gltf_model_t *l3_create_gltf_model(void                 *desc_addr,
                                      L3_DRAW_TYPE          draw_type,
                                      int16_t               x,
                                      int16_t               y,
                                      int16_t               w,
                                      int16_t               h)
{
    l3_gltf_model_description_t *desc = l3_load_gltf_description((void *)desc_addr);
    if (!desc)
    {
        return NULL;
    }

    l3_gltf_model_t *this = l3_malloc(sizeof(l3_gltf_model_t));
    memset(this, 0x00, sizeof(l3_gltf_model_t));

    this->base.ops = &gltf_model_ops;

    this->base.x = x;
    this->base.y = y;
    this->base.viewPortWidth = w;
    this->base.viewPortHeight = h;
    this->base.draw_type = draw_type;

    this->desc = desc;

    // Initialize animation time
    this->last_time_ms = 0;

    this->base.combined_img = l3_malloc(sizeof(l3_draw_rect_img_t));
    if (!this->base.combined_img)
    {
        l3_free(this);
        return NULL;
    }
    memset(this->base.combined_img, 0x00, sizeof(l3_draw_rect_img_t));

    this->depthBuffer = NULL;
    if (draw_type == L3_DRAW_FRONT_AND_SORT)
    {
        size_t depth_buffer_size = (size_t)w * h * sizeof(float);
        this->depthBuffer = l3_malloc(depth_buffer_size);
        if (!this->depthBuffer)
        {
            l3_free(this->base.combined_img);
            l3_free(this);
            return NULL;
        }
        memset(this->depthBuffer, 0x00, depth_buffer_size);
    }

    size_t img_buffer_size = (size_t)w * h * 2 + sizeof(l3_img_head_t);
    this->base.combined_img->data = l3_malloc(img_buffer_size);
    if (!this->base.combined_img->data)
    {
        if (this->depthBuffer)
        {
            l3_free(this->depthBuffer);
        }
        l3_free(this->base.combined_img);
        l3_free(this);
        return NULL;
    }
    memset(this->base.combined_img->data, 0x00, img_buffer_size);

    l3_img_head_t *head = (l3_img_head_t *)this->base.combined_img->data;
    head->w = w;
    head->h = h;
    head->type = LITE_RGB565;

    // Initialize deformation state
    memset(&this->base.deformation, 0, sizeof(l3_deformation_state_t));
    this->base.deformation.is_active = false;

    return this;
}

void l3_gltf_set_target_canvas(l3_model_base_t *base, \
                               uint16_t x, uint16_t y, \
                               uint16_t w, uint16_t h, \
                               uint16_t bit_depth, \
                               uint8_t *canvas)
{
    l3_gltf_model_t *_this = (l3_gltf_model_t *)base;
    _this->base.canvas.frame_buf = canvas;
    _this->base.canvas.bit_depth = bit_depth;
    _this->base.canvas.section.x1 = x;
    _this->base.canvas.section.y1 = y;
    _this->base.canvas.section.x2 = x + w - 1;
    _this->base.canvas.section.y2 = y + h - 1;
}


void l3_gltf_set_global_transform(l3_model_base_t *base, l3_global_transform_cb cb)
{
    l3_gltf_model_t *_this = (l3_gltf_model_t *)base;
    _this->global_transform_cb = (void (*)(l3_gltf_model_t *))cb;
}

void l3_gltf_set_material_texture(l3_model_base_t *base, uint32_t material_index,
                                  void *texture_data)
{
    l3_gltf_model_t *_this = (l3_gltf_model_t *)base;
    if (material_index >= _this->desc->material_count)
    {
        return;
    }

    _this->desc->materials[material_index].texture_data = texture_data;
}

void l3_gltf_push(l3_model_base_t *base, l3_3x3_matrix_t *parent_matrix)
{
    l3_gltf_model_t *_this = (l3_gltf_model_t *)base;
    extern void l3_gltf_prepare(l3_gltf_model_t *_this, l3_3x3_matrix_t *parent_matrix);
    l3_gltf_prepare(_this, parent_matrix);
}

void l3_gltf_draw(l3_model_base_t *base)
{
    l3_gltf_model_t *_this = (l3_gltf_model_t *)base;
    l3_draw_rect_img_to_canvas(_this->base.combined_img, &_this->base.canvas, NULL);
}

uint32_t l3_gltf_get_animation_count(l3_model_base_t *base)
{
    l3_gltf_model_t *_this = (l3_gltf_model_t *)base;
    if (_this == NULL || _this->desc == NULL)
    {
        return 0;
    }
    return _this->desc->animation_count;
}

void l3_gltf_set_active_animation(l3_model_base_t *base, uint32_t index)
{
    l3_gltf_model_t *_this = (l3_gltf_model_t *)base;
    if (_this == NULL || _this->desc == NULL || _this->desc->animation_count == 0)
    {
        return;
    }

    if (index >= _this->desc->animation_count)
    {
        index = _this->desc->animation_count - 1;
    }

    _this->desc->active_animation = index;
    // Restart the newly selected animation from the beginning.
    _this->desc->animations[index].animation_time = 0.0f;
}


void l3_free_gltf_model(l3_model_base_t *base)
{
    l3_gltf_model_t *_this = (l3_gltf_model_t *)base;
    if (_this->base.combined_img != NULL)
    {
        l3_free(_this->base.combined_img->data);
        _this->base.combined_img->data = NULL;

        l3_free(_this->base.combined_img);
        _this->base.combined_img = NULL;
    }

    if (_this->depthBuffer != NULL)
    {
        l3_free(_this->depthBuffer);
        _this->depthBuffer = NULL;
    }

    if (_this->desc != NULL)
    {
        if (_this->desc->mesh_count > 0 && _this->desc->meshes && _this->desc->meshes[0].primitives)
        {
            l3_free(_this->desc->meshes[0].primitives);
            _this->desc->meshes[0].primitives = NULL;
        }
        if (_this->desc->nodes != NULL)
        {
            l3_free(_this->desc->nodes);
            _this->desc->nodes = NULL;
        }
        if (_this->desc->meshes != NULL)
        {
            l3_free(_this->desc->meshes);
            _this->desc->meshes = NULL;
        }
        if (_this->desc->materials != NULL)
        {
            l3_free(_this->desc->materials);
            _this->desc->materials = NULL;
        }
        if (_this->desc->skins != NULL)
        {
            for (uint32_t i = 0; i < _this->desc->skin_count; ++i)
            {
                l3_free(_this->desc->skins[i].joint_matrices);
                _this->desc->skins[i].joint_matrices = NULL;
            }
            l3_free(_this->desc->skins);
            _this->desc->skins = NULL;
        }
        if (_this->desc->animations != NULL)
        {
            for (uint32_t a = 0; a < _this->desc->animation_count; ++a)
            {
                l3_gltf_single_animation_t *anim = &_this->desc->animations[a];
                if (anim->channels != NULL)
                {
                    l3_free(anim->channels);
                    anim->channels = NULL;
                }
                if (anim->samplers != NULL)
                {
                    l3_free(anim->samplers);
                    anim->samplers = NULL;
                }
            }
            l3_free(_this->desc->animations);
            _this->desc->animations = NULL;
            _this->desc->animation_count = 0;
        }

        l3_free(_this->desc);
        _this->desc = NULL;
    }

    if (_this->base.raw_data != NULL)
    {
        l3_free(_this->base.raw_data);
        _this->base.raw_data = NULL;
    }

    l3_free(_this);

}

bool l3_gltf_model_on_click(l3_model_base_t *base, int16_t x, int16_t y)
{
    l3_gltf_model_t *_this = (l3_gltf_model_t *)base;

    if (_this->base.combined_img != NULL)
    {
        const int target_x = _this->base.combined_img->img_target_x;
        const int target_y = _this->base.combined_img->img_target_y;
        const int target_w = _this->base.combined_img->img_target_w;
        const int target_h = _this->base.combined_img->img_target_h;

        if (x >= target_x && x <= (target_x + target_w) &&
            y >= target_y && y <= (target_y + target_h))
        {
            return true;
        }
    }
    return false;
}

void l3_gltf_trigger_deformation(l3_model_base_t *base, int16_t screen_x, int16_t screen_y,
                                 float radius, float depth, float duration)
{
    if (l3_gltf_model_on_click(base, screen_x, screen_y) == false)
    {
        return;
    }

    l3_gltf_model_t *_this = (l3_gltf_model_t *)base;

    // Mark that we need to find the hit point during next render
    _this->base.deformation.has_hit = false;
    _this->base.deformation.is_active = false;  // Will be activated after finding hit point
    _this->base.deformation.current_time = 0.0f;
    _this->base.deformation.duration = duration;
    _this->base.deformation.impact_radius = radius;
    _this->base.deformation.max_depth = depth;

    // Store screen coordinates for hit testing during render
    _this->base.deformation.impact_center.x = (float)screen_x;
    _this->base.deformation.impact_center.y = (float)screen_y;
    _this->base.deformation.impact_center.z = -1.0f;  // Flag to indicate we need hit test
}
