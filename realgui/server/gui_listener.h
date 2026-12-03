/*
 * Copyright (c) 2026, Realtek Semiconductor Corporation
 *
 * SPDX-License-Identifier: MIT
 */

/* Lifecycle metadata: @deprecated since v2.2.0.0, planned removal v3.0.0.0.
 * No replacement is available. */
/**
 * @file gui_listener.h
 * @brief Legacy topic-based listener API.
 *
 * @deprecated Deprecated since v2.2.0.0 and planned for removal in v3.0.0.0.
 * No replacement is available. Existing users may continue to use it
 * temporarily, but new code should not depend on it.
 */

#ifndef __GUI_LISTENER_H__
#define __GUI_LISTENER_H__

#include "guidef.h"
#include "gui_obj.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Message callback function type
 * @param obj The widget object
 * @param topic Message topic string
 * @param data Message data pointer
 * @param len Data length
 *
 * @deprecated Deprecated since v2.2.0.0 and planned for removal in v3.0.0.0.
 * No replacement is available.
 */
typedef void (*gui_listener_cb_t)(gui_obj_t *obj, const char *topic, void *data, uint16_t len);

/**
 * @brief Subscribe to a message topic
 * @param obj The widget object
 * @param topic Message topic string (e.g., "sensor/temp")
 * @param callback Callback function to handle the message
 *
 * @deprecated Deprecated since v2.2.0.0 and planned for removal in v3.0.0.0.
 * No replacement is available.
 */
void gui_msg_subscribe(gui_obj_t *obj, const char *topic, gui_listener_cb_t callback)
#ifndef DOXYGEN
GUI_DEPRECATED("No replacement is available")
#endif
;

/**
 * @brief Unsubscribe from a message topic
 * @param obj The widget object
 * @param topic Message topic string, set NULL to unsubscribe all topics
 *
 * @deprecated Deprecated since v2.2.0.0 and planned for removal in v3.0.0.0.
 * No replacement is available.
 */
void gui_msg_unsubscribe(gui_obj_t *obj, const char *topic)
#ifndef DOXYGEN
GUI_DEPRECATED("No replacement is available")
#endif
;

/**
 * @brief Publish a message to all subscribers, data deep copied inside
 * @param topic Message topic string
 * @param data Message data pointer
 * @param len Data length
 *
 * @deprecated Deprecated since v2.2.0.0 and planned for removal in v3.0.0.0.
 * No replacement is available.
 */
void gui_msg_publish(const char *topic, void *data, uint16_t len)
#ifndef DOXYGEN
GUI_DEPRECATED("No replacement is available")
#endif
;

#ifdef __cplusplus
}
#endif

#endif // __GUI_LISTENER_H__
