/*
 * Copyright (c) 2026, Realtek Semiconductor Corporation
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef __L3_TRIA_TRANSFORM_H
#define __L3_TRIA_TRANSFORM_H


#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>
#include "l3_common.h"


void l3_tria_scene(l3_tria_face_t *face, l3_camera_t *camera);

/**
 * @brief Project a triangle and optionally keep the model's vertex normals.
 *
 * @param face Triangle with view-space positions. When keep_vertex_normals
 *             is true the existing normals are normalized and used for
 *             shading; otherwise the geometric face normal replaces them.
 * @param camera Camera used for projection.
 * @param keep_vertex_normals Keep per-vertex normals for smooth shading.
 */
void l3_tria_scene_ex(l3_tria_face_t *face, l3_camera_t *camera, bool keep_vertex_normals);



#ifdef __cplusplus
}
#endif

#endif
