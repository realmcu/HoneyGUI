/*
 * Copyright (c) 2026, Realtek Semiconductor Corporation
 *
 * SPDX-License-Identifier: MIT
 */

/*============================================================================*
 *                        Header Files
 *============================================================================*/
#include <string.h>
#include <stdio.h>
#include "gui_obj.h"
#include "gui_obj_tree.h"
#include "gui_obj_focus.h"
#include "gui_api.h"
#include "gui_message.h"
#include "gui_dirty_region.h"

/*============================================================================*
 *                           Types
 *============================================================================*/


/*============================================================================*
 *                           Constants
 *============================================================================*/


/*============================================================================*
 *                            Macros
 *============================================================================*/
#define ENUM_TO_STRING(enum_value) case enum_value: return #enum_value;

/*============================================================================*
 *                            Variables
 *============================================================================*/


/*============================================================================*
 *                           Private Functions
 *============================================================================*/
static void gui_obj_destroy_cb(gui_obj_t *obj)
{
    //gui_log("do obj %s free(destroy), line = %d\n", obj->name, __LINE__);

    if ((obj->last_render_rect.x2 >= obj->last_render_rect.x1) &&
        (obj->last_render_rect.y2 >= obj->last_render_rect.y1))
    {
        gui_dirty_set_region(&obj->last_render_rect);
    }

    if (obj->matrix != NULL)
    {
        gui_free(obj->matrix);
    }

    if (obj->has_destroy_cb)
    {
        obj->obj_cb(obj, OBJ_DESTROY);
    }

    gui_obj_event_cancel(obj);
    if (obj->event_dsc != NULL)
    {
        gui_free(obj->event_dsc);
    }

    if (obj->suppress_conflict_obj_list != NULL)
    {
        gui_free(obj->suppress_conflict_obj_list);
    }

    if (obj->timer != NULL)
    {
        gui_free(obj->timer);
    }

    if (obj->has_subscribe)
    {
        GUI_DEPRECATED_WARN_BEGIN
        gui_msg_unsubscribe(obj, NULL);
        GUI_DEPRECATED_WARN_END
    }

    if (gui_obj_focus_is_focused(obj))
    {
        gui_obj_focus_set(NULL);
    }
}

static void gui_obj_tree_child_free(gui_obj_t *object)
{
    gui_node_list_t *node = NULL;
    gui_node_list_t *tmp = NULL;

    gui_list_for_each_safe(node, tmp, &object->child_list)
    {
        gui_obj_t *obj = gui_list_entry(node, gui_obj_t, brother_list);
        if (obj->magic != GUI_MAGIC_NUMBER)
        {
            gui_log("list NULL @line:%d, @%p", __LINE__, object);
            gui_log("@name:%s, @type:%d\n", object->name, object->type);
            return;
        }

        gui_obj_tree_child_free(obj);
        gui_obj_destroy_cb(obj);

        gui_free(obj);
    }
}

static void gui_obj_tree_child_show(gui_obj_t *obj, bool enable)
{
    gui_node_list_t *node = NULL;
    gui_node_list_t *tmp = NULL;
    gui_obj_t *object = obj;
    gui_list_for_each_safe(node, tmp, &obj->child_list)
    {
        gui_obj_t *obj = gui_list_entry(node, gui_obj_t, brother_list);
        if (obj->magic != GUI_MAGIC_NUMBER)
        {
            gui_log("list NULL @line:%d, @%p", __LINE__, object);
            gui_log("@name:%s, @type:%d\n", object->name, object->type);
            return;
        }
        gui_obj_hidden(obj, !enable);
        gui_obj_tree_child_show(obj, enable);
    }
}


/*============================================================================*
*                           Public Functions
*============================================================================*/
void gui_obj_child_free(gui_obj_t *object)
{
    gui_obj_tree_child_free(object);
    gui_list_init(&object->child_list);
    gui_request_full_refresh();
}


void gui_obj_tree_free(void *obj)
{
    gui_obj_t *object = (gui_obj_t *)obj;

    gui_obj_tree_child_free(object);

    if (object->parent)
    {
        gui_list_remove(&object->brother_list);
        gui_obj_destroy_cb(obj);

        gui_free(obj);
    }
    else
    {
        gui_log("obj %s parent equal NULL!\n", object->name);
        if (object->matrix != NULL)
        {
            gui_free(object->matrix);
            object->matrix = NULL;
        }
        if (object->event_dsc != NULL)
        {
            gui_free(object->event_dsc);
            object->event_dsc = NULL;
        }
        if (object->suppress_conflict_obj_list != NULL)
        {
            gui_free(object->suppress_conflict_obj_list);
            object->suppress_conflict_obj_list = NULL;
        }
        if (object->timer != NULL)
        {
            gui_free(object->timer);
            object->timer = NULL;
        }
        gui_list_init(&object->child_list);
    }
}

static void __obj_tree_free_async(void *msg)
{
    gui_obj_t *obj = (gui_obj_t *)((gui_msg_t *)msg)->payload;

    gui_log("%s asynchronous free!\n", obj->name);
    gui_obj_tree_free(obj);
}

void gui_obj_tree_free_async(void *obj)
{
    gui_msg_t msg =
    {
        .event = GUI_EVENT_USER_DEFINE,
        .cb = __obj_tree_free_async,
        .payload = obj,
    };
    gui_send_msg_to_server(&msg);
}

void gui_obj_tree_show(gui_obj_t *obj, bool enable)
{
    gui_obj_tree_child_show(obj, enable);
    gui_obj_hidden(GET_BASE(obj), !enable);
}

gui_obj_t *gui_obj_tree_get_root(gui_obj_t *obj)
{
    gui_obj_t *child = obj;

    while (true)
    {
        if (child->parent == NULL)
        {
            gui_log("gui_obj_tree_get_root = %s\n", child->name);
            return child;
        }
        else
        {
            child = child->parent;
        }
    }
}

gui_obj_t *gui_obj_get_child_handle(gui_obj_t *obj, T_OBJ_TYPE child_type)
{
    gui_node_list_t *node = NULL;
    gui_node_list_t *tmp = NULL;
    gui_list_for_each_safe(node, tmp, &obj->child_list)
    {
        gui_obj_t *obj = gui_list_entry(node, gui_obj_t, brother_list);
        if (obj->magic == GUI_MAGIC_NUMBER && obj->type == child_type)
        {
            return obj;
        }
    }

    return NULL;
}

void gui_obj_tree_print(gui_obj_t *obj)
{
    gui_node_list_t *node = NULL;
    gui_node_list_t *tmp = NULL;
    gui_obj_t *object = obj;
    gui_list_for_each_safe(node, tmp, &obj->child_list)
    {
        gui_obj_t *obj = gui_list_entry(node, gui_obj_t, brother_list);
        if (obj->magic != GUI_MAGIC_NUMBER)
        {
            gui_log("list NULL @line:%d, @%p", __LINE__, object);
            gui_log("@name:%s, @type:%d\n", object->name, object->type);
            return;
        }
        gui_log(" %s-->%s \n", obj->name, obj->parent->name);
        gui_obj_tree_print(obj);
    }
}

void gui_obj_tree_count_by_type(gui_obj_t *obj, T_OBJ_TYPE type, int *count)
{
    gui_node_list_t *node = NULL;
    gui_node_list_t *tmp = NULL;
    gui_obj_t *object = obj;
    gui_list_for_each_safe(node, tmp, &obj->child_list)
    {
        gui_obj_t *obj = gui_list_entry(node, gui_obj_t, brother_list);
        if (obj->magic != GUI_MAGIC_NUMBER)
        {
            gui_log("list NULL @line:%d, @%p", __LINE__, object);
            gui_log("@name:%s, @type:%d\n", object->name, object->type);
            return;
        }
        if (obj->type == type)
        {
            (*count)++;
        }

        gui_obj_tree_count_by_type(obj, type, count);
    }
}



gui_obj_t *gui_obj_get_handle(gui_obj_t *object, const char *name)
{
    if (object == NULL)
    {
        object = gui_obj_get_root();
    }
    gui_obj_t *ret = NULL;
    gui_node_list_t *node = NULL;
    gui_node_list_t *tmp = NULL;
    gui_list_for_each_safe(node, tmp, &object->child_list)
    {
        gui_obj_t *obj = gui_list_entry(node, gui_obj_t, brother_list);
        if (obj->magic != GUI_MAGIC_NUMBER)
        {
            gui_log("list NULL @line:%d, @%p", __LINE__, object);
            gui_log("@name:%s, @type:%d\n", object->name, object->type);
            return NULL;
        }
        if ((strlen(name) == strlen(obj->name)) && (strcmp(name, obj->name) == 0))
        {
            GUI_ASSERT((GUI_BASE(obj)->magic == GUI_MAGIC_NUMBER));
            return obj;
        }

        ret = gui_obj_get_handle(obj, name);
        if (ret != NULL) { break; }
    }
    return ret;
}


void gui_obj_tree_print_bfs(gui_obj_t *root)
{
    if (root == NULL)
    {
        return;
    }

    gui_obj_t *queue[100];
    int front = 0;
    int rear = 0;

    queue[rear++] = root;

    while (front != rear)
    {
        gui_obj_t *current_obj = queue[front++];
        gui_log(" %s \n", current_obj->name);
        gui_node_list_t *node = NULL;
        gui_node_list_t *tmp = NULL;
        gui_list_for_each_safe(node, tmp, &current_obj->child_list)
        {
            gui_obj_t *child_obj = gui_list_entry(node, gui_obj_t, brother_list);
            if (child_obj->magic != GUI_MAGIC_NUMBER)
            {
                gui_log("list NULL @line:%d, @%p", __LINE__, root);
                gui_log("@name:%s, @type:%d\n", root->name, root->type);
                return;
            }
            queue[rear++] = child_obj;
        }
    }
}
