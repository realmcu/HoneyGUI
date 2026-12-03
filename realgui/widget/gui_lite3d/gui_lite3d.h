/*
 * Copyright (c) 2026, Realtek Semiconductor Corporation
 *
 * SPDX-License-Identifier: MIT
 */

/*============================================================================*
 *               Define to prevent recursive inclusion
 *============================================================================*/
#ifndef __GUI_LITE_3D_H__
#define __GUI_LITE_3D_H__
#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================*
 *                        Header Files
 *============================================================================*/
#include "guidef.h"
#include "gui_api.h"
#include "gui_obj.h"
#include "l3.h"
#include "l3_obj.h"
#include "l3_gltf.h"

/*============================================================================*
 *                         Types
 *============================================================================*/
typedef struct gui_lite3d
{
    gui_obj_t base;

    l3_model_base_t *model;

    bool cache_need_clean;

} gui_lite3d_t;

/*============================================================================*
 *                         Constants
 *============================================================================*/

/*============================================================================*
 *                         Macros
 *============================================================================*/

/*============================================================================*
 *                         Variables
 *============================================================================*/

/*============================================================================*
 *                         Functions
 *============================================================================*/

/**
 * @brief Lite3D Widget Create.
 *
 * @param parent Parent widget.
 * @param name Widget name.
 * @param model Lite3D model.
 * @param x X-axis coordinate relative to parent widget.
 * @param y Y-axis coordinate relative to parent widget.
 * @param w Width.
 * @param h Height.
 * @return Widget object pointer.
 */
gui_lite3d_t *gui_lite3d_create(void                  *parent,
                                const char            *name,
                                l3_model_base_t       *model,
                                int16_t                x,
                                int16_t                y,
                                int16_t                w,
                                int16_t                h);

/**
 * @brief Lite3D Widget On Click.
 *
 * @param _this Widget object pointer.
 * @param callback Callback function.
 * @param parameter Parameter.
 */
void gui_lite3d_on_click(gui_lite3d_t *_this, void *callback, void *parameter);

/**
 * @brief Set whether this Lite3D model needs a D-cache clean before each PPE blit.
 *
 * @param _this Widget object pointer.
 * @param need_clean true if this model's data lives in PSRAM and needs a clean.
 */
void gui_lite3d_set_cache_clean(gui_lite3d_t *_this, bool need_clean);

#ifdef __cplusplus
}
#endif

#endif
