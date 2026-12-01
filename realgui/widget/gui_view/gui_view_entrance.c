/*
 * Copyright (c) 2026, Realtek Semiconductor Corporation
 *
 * SPDX-License-Identifier: MIT
 */

/*============================================================================*
 *                        Header Files
 *============================================================================*/
#include <math.h>
#include <string.h>
#include "gui_fb.h"
#include "gui_matrix.h"
#include "gui_server.h"
#include "gui_api_os.h"
#include "gui_api_dc.h"
#include "gui_view_entrance.h"


/** @defgroup GUI_VIEW_ENTRANCE View Entrance Animation
  * @{
  */

/*============================================================================*
 *                           Constants
 *============================================================================*/
/* Animated direct children, override with -DGUI_VIEW_ENTRANCE_MAX_UNITS=N. */
#ifndef GUI_VIEW_ENTRANCE_MAX_UNITS
#define GUI_VIEW_ENTRANCE_MAX_UNITS         16
#endif
#if (GUI_VIEW_ENTRANCE_MAX_UNITS < 1) || (GUI_VIEW_ENTRANCE_MAX_UNITS > 255)
#error "GUI_VIEW_ENTRANCE_MAX_UNITS has to be 1..255, unit_cnt is a uint8_t"
#endif
#define GUI_VIEW_ENTRANCE_FADE_MS           83      /* Default fade of most styles. */
#define GUI_VIEW_ENTRANCE_CURVE_POINTS      64      /* Samples of each curve table. */
#define GUI_VIEW_ENTRANCE_LAND_SHARE        0.5f    /* Run a landing keeps when the unit rebounds. */
#define GUI_VIEW_ENTRANCE_PULL_RATIO        0.62f   /* Default start offset ratio. */
#define GUI_VIEW_ENTRANCE_RATIO_MAX         8.0f    /* Upper bound of the offset ratio. */
#define GUI_VIEW_ENTRANCE_RISE_RATIO        (18.0f / 502.0f) /* rise height / page height */
#define GUI_VIEW_ENTRANCE_RATIO_DEFAULT     (-1.0f) /* Negative: use the style default. */
#define GUI_VIEW_ENTRANCE_MAX_DELAY_MS      600000u /* Clamp for the accumulated delay. */

#define GUI_VIEW_ENTRANCE_ORIGIN_OUTSIDE    0.3f    /* 0.3 * size outside the view. */

/*============================================================================*
 *                         Types
 *============================================================================*/
typedef enum
{
    GUI_VIEW_ENTRANCE_STATE_BUILDING = 0,   /* Created, the children are not collected yet. */
    GUI_VIEW_ENTRANCE_STATE_WAITING,        /* Start pose, waiting for the switch to finish. */
    GUI_VIEW_ENTRANCE_STATE_RUNNING,        /* Animation is playing. */
    GUI_VIEW_ENTRANCE_STATE_FINISHED,       /* Animation is done, children at rest. */
} gui_view_entrance_state_t;

typedef void (*gui_view_entrance_cb_t)(gui_obj_t *obj, T_OBJ_CB_TYPE cb_type);

/* One direct child of the container. */
typedef struct
{
    gui_obj_t *obj;                 /* NULL once the child is released. */
    gui_view_entrance_cb_t orig_cb;
    uint32_t delay_ms;
    gui_view_entrance_style_t style;    /* Effective style of this run. */
    uint16_t fade_ms;               /* Effective fade of this run, 0: no fade. */
    int32_t  cx;                    /* Center, in container coordinates. */
    int32_t  cy;                    /* x + w/2 does not fit in int16. */
    int16_t  px;                    /* Pivot, relative to the child origin. */
    int16_t  py;                    /* Only w/2 and h/2, so int16 is enough. */
    float    off_x0;                /* Start offset, relative to the center. */
    float    off_y0;
    float    angle0;                /* Start angle in degrees. */
    float    scale0;                /* Start scale. */
    float    reb_x;                 /* Rebound vector in px, at bounce 100. */
    float    reb_y;
    float    dx;                    /* Current pose. */
    float    dy;
    float    angle;
    float    scale;
    uint8_t  alpha;
    uint8_t  identity;              /* 1: the pose is the identity, keep the matrix. */
    uint8_t  orig_has_pre     : 1;
    uint8_t  orig_has_destroy : 1;
} gui_view_entrance_unit_t;

struct gui_view_entrance
{
    gui_obj_t base;                     /* The container, must stay the first member. */
    struct gui_view_entrance *next;     /* Registry list. */
    gui_view_t *view;
    gui_view_entrance_style_t style;    /* Set by create() / set_style(). */
    gui_view_entrance_style_t run_style;/* Snapshot taken when a run starts. */
    gui_view_entrance_options_t opt;    /* Set by set_options(), may change any time. */
    gui_view_entrance_options_t run;    /* Snapshot taken when a run starts. */
    gui_view_entrance_state_t state;
    uint32_t t0_ms;
    uint32_t total_ms;
    uint32_t last_frame;                /* frame_count of the last tick */
    uint8_t unit_cnt;
    uint8_t seen            : 1;        /* ticked at least once */
    uint8_t view_was_active : 1;
    uint8_t was_involved    : 1;        /* the view is current or the next page */
    uint8_t replay_blocked  : 1;        /* finish() hit this switch-in */
    uint8_t cmd_pending     : 1;        /* restart()/finish() hit while hidden */
    uint8_t overflow_warned : 1;
    gui_view_entrance_unit_t units[GUI_VIEW_ENTRANCE_MAX_UNITS];
};

/* A group is a plain object with a bit of private state behind it. The type tag
 * says nothing about it, gui_view_entrance_group_of() checks the callback. */
typedef struct
{
    gui_obj_t base;                     /* Must stay the first member. */
    gui_view_entrance_style_t style;    /* Used when own_style is set. */
    uint8_t own_style : 1;              /* 1: override the page style. */
} gui_view_entrance_group_t;

/* Start pose of one unit under one style. */
typedef struct
{
    float off_x;
    float off_y;
    float scale0;
    float angle0;
} gui_view_entrance_pose_t;

/* Per style: the start pose and the rebound. They are tuned apart, the start
 * pose is the look of the style, the rebound is what makes the landing
 * readable at the size the style actually runs at. Each channel has its own
 * amount, so a unit that barely travels can still bounce on its scale. */
typedef struct
{
    float scale0;       /* Start scale, 1: the unit does not scale. */
    float tilt;         /* Start tilt, degrees, 0: no tilt. */
    float tilt_jitter;  /* Extra tilt drawn per unit, degrees. */
    float travel_reb;   /* Rebound of the position, px. */
    float scale_reb;    /* Rebound of the scale, past 1. */
    float tilt_reb;     /* Rebound of the tilt, past 0, degrees. */
} gui_view_entrance_preset_t;

/*============================================================================*
 *                           Variables
 *============================================================================*/
static gui_view_entrance_t *g_EntranceList = NULL;

/* Remaining offset ratio of the motion: 1 at the start, 0 at the end.
 *
 * Sampled at u = i / 63, i = 0..63, linear in between, and generated from
 *
 *   flat:   r(u) = (1 + 7u) e^(-7u)                             (a = 7)
 *   spring: r(u) = e^(-5.374242 u) (cos(2 pi u) + 0.855337 sin(2 pi u))
 *           zeta = 0.65, omega_d = 2 pi, one oscillation over the run
 *   both:   R(u) = (r(u) - r(1)) / (1 - r(1))
 *
 * The last sample is 0 because the curve has converged there, it is not
 * forced: the shift is a constant, it leaves the shape alone. Recompute both
 * tables when one of these numbers changes. */
static const float g_EntranceCurveFlat[GUI_VIEW_ENTRANCE_CURVE_POINTS] =
{
    1.0000f,  0.9942f,  0.9785f,  0.9550f,
    0.9256f,  0.8917f,  0.8546f,  0.8154f,
    0.7749f,  0.7338f,  0.6927f,  0.6521f,
    0.6122f,  0.5735f,  0.5360f,  0.5000f,
    0.4656f,  0.4328f,  0.4016f,  0.3722f,
    0.3444f,  0.3183f,  0.2937f,  0.2708f,
    0.2493f,  0.2293f,  0.2106f,  0.1933f,
    0.1772f,  0.1622f,  0.1484f,  0.1356f,
    0.1237f,  0.1128f,  0.1027f,  0.0935f,
    0.0849f,  0.0770f,  0.0698f,  0.0632f,
    0.0571f,  0.0515f,  0.0463f,  0.0416f,
    0.0373f,  0.0334f,  0.0298f,  0.0265f,
    0.0235f,  0.0207f,  0.0182f,  0.0159f,
    0.0138f,  0.0119f,  0.0101f,  0.0085f,
    0.0071f,  0.0058f,  0.0046f,  0.0035f,
    0.0025f,  0.0016f,  0.0007f,  0.0000f
};

/* Rebound window: 0 until u = 0.25, then one raised cosine up to 1 at
 * u = 0.625 and back to 0, with a zero slope at every end.
 *
 *   w = (u - 0.25) / 0.75,  R(u) = sin^2(pi w)   for u >= 0.25, else 0
 *
 * The table peaks at 1.0000, so a unit rebounds by its preset amount at
 * bounce 100 and by that amount times bounce / 100 below. */
static const float g_EntranceCurveRebound[GUI_VIEW_ENTRANCE_CURVE_POINTS] =
{
    0.0000f,  0.0000f,  0.0000f,  0.0000f,
    0.0000f,  0.0000f,  0.0000f,  0.0000f,
    0.0000f,  0.0000f,  0.0000f,  0.0000f,
    0.0000f,  0.0000f,  0.0000f,  0.0000f,
    0.0003f,  0.0069f,  0.0222f,  0.0460f,
    0.0777f,  0.1170f,  0.1630f,  0.2149f,
    0.2719f,  0.3329f,  0.3969f,  0.4626f,
    0.5291f,  0.5950f,  0.6592f,  0.7207f,
    0.7782f,  0.8308f,  0.8776f,  0.9177f,
    0.9505f,  0.9753f,  0.9917f,  0.9994f,
    0.9983f,  0.9884f,  0.9698f,  0.9430f,
    0.9084f,  0.8665f,  0.8182f,  0.7643f,
    0.7056f,  0.6434f,  0.5786f,  0.5125f,
    0.4461f,  0.3807f,  0.3173f,  0.2572f,
    0.2014f,  0.1509f,  0.1065f,  0.0691f,
    0.0393f,  0.0176f,  0.0044f,  0.0000f
};

/* One entry per gui_view_entrance_style_t, in the enum order. Tune here, not
 * in the styles themselves. travel_reb is in pixels because a fraction of a
 * short travel stays invisible, scale_reb is what a card shows on its own
 * size, tilt_reb is in degrees. The amounts are the ones bounce 100 plays,
 * the default bounce plays the same shape at a part of them. */
static const gui_view_entrance_preset_t g_EntrancePreset[] =
{
    /*                 scale0     tilt  jitter  travel_reb  scale_reb  tilt_reb */
    /* FROM_BOTTOM */ { 0.90f,  4.5f,   4.5f,      30.0f,      0.080f,    4.0f },
    /* FROM_TOP    */ { 0.90f,  4.5f,   4.5f,      30.0f,      0.080f,    4.0f },
    /* FROM_LEFT   */ { 0.90f,  4.5f,   4.5f,      30.0f,      0.080f,    4.0f },
    /* FROM_RIGHT  */ { 0.90f,  4.5f,   4.5f,      30.0f,      0.080f,    4.0f },
    /* FROM_CENTER */ { 0.42f,  7.5f,   7.5f,      22.0f,      0.100f,    4.0f },
    /* RISE        */ { 1.00f,  0.0f,   0.0f,       0.0f,      0.000f,    0.0f },
    /* POP         */ { 0.36f,  2.4f,   6.0f,       0.0f,      0.170f,    4.0f },
    /* SPIN        */ { 0.82f,  0.0f,   0.0f,      18.0f,      0.080f,    5.0f },
    /* CASCADE     */ { 1.00f,  0.0f,   0.0f,      26.0f,      0.060f,    0.0f },
};

/*============================================================================*
 *                           Private Functions
 *============================================================================*/
static void gui_view_entrance_cb(gui_obj_t *obj, T_OBJ_CB_TYPE cb_type);
static void gui_view_entrance_group_cb(gui_obj_t *obj, T_OBJ_CB_TYPE cb_type);
static void gui_view_entrance_end_run(gui_view_entrance_t *e);
static uint16_t gui_view_entrance_default_fade_ms(gui_view_entrance_style_t style);

static bool gui_view_entrance_is_playing(const gui_view_entrance_t *e)
{
    return (e->state == GUI_VIEW_ENTRANCE_STATE_WAITING) ||
           (e->state == GUI_VIEW_ENTRANCE_STATE_RUNNING);
}

/* No PRE of the current entry has run yet: either never ticked, or the page
 * has been away. next being set does not mean the container has ticked. */
static bool gui_view_entrance_no_tick_since(const gui_view_entrance_t *e)
{
    uint32_t frame = gui_get_dc()->frame_count;

    return (e->seen == 0) || ((uint32_t)(frame - e->last_frame) > 1u);
}

static gui_view_entrance_unit_t *gui_view_entrance_find_unit(gui_view_entrance_t *e,
                                                             gui_obj_t *obj)
{
    for (uint8_t i = 0; i < e->unit_cnt; i++)
    {
        if (e->units[i].obj == obj)
        {
            return &e->units[i];
        }
    }
    return NULL;
}

/* The parent is the container in practice; the registry walk only covers a
 * child which has been moved somewhere else after it was hooked. */
static gui_view_entrance_t *gui_view_entrance_find_by_obj(gui_obj_t *obj,
                                                          gui_view_entrance_unit_t **unit)
{
    gui_view_entrance_t *e;

    if ((obj->parent != NULL) && (obj->parent->obj_cb == gui_view_entrance_cb))
    {
        e = (gui_view_entrance_t *)obj->parent;
        *unit = gui_view_entrance_find_unit(e, obj);
        if (*unit != NULL)
        {
            return e;
        }
    }

    for (e = g_EntranceList; e != NULL; e = e->next)
    {
        *unit = gui_view_entrance_find_unit(e, obj);
        if (*unit != NULL)
        {
            return e;
        }
    }
    *unit = NULL;
    return NULL;
}

/* Installed on every direct child: the pose is post-multiplied into the matrix
 * the child inherited, before the child runs its own prepare. */
static void gui_view_entrance_member_cb(gui_obj_t *obj, T_OBJ_CB_TYPE cb_type)
{
    gui_view_entrance_unit_t *u = NULL;
    gui_view_entrance_t *e = gui_view_entrance_find_by_obj(obj, &u);
    gui_view_entrance_cb_t orig_cb;

    if (u == NULL)
    {
        return;
    }
    orig_cb = u->orig_cb;

    if (cb_type == OBJ_DESTROY)
    {
        bool call_orig = (u->orig_has_destroy != 0) && (orig_cb != NULL);

        u->obj = NULL;
        if (call_orig)
        {
            orig_cb(obj, cb_type);
        }
        return;
    }

    if (cb_type == OBJ_PRE_PROCESS)
    {
        if (gui_view_entrance_is_playing(e))
        {
            if ((u->identity == 0) && (obj->matrix != NULL))
            {
                matrix_translate(u->dx, u->dy, obj->matrix);
                matrix_translate((float)u->px, (float)u->py, obj->matrix);
                matrix_rotate(u->angle, obj->matrix);
                matrix_scale(u->scale, u->scale, obj->matrix);
                matrix_translate((float) - u->px, (float) - u->py, obj->matrix);
            }

            /* opacity_value was just copied from the container by the engine,
             * it is rebuilt every frame, so there is nothing to restore. */
            if (u->fade_ms != 0)
            {
                obj->opacity_value = (uint8_t)((uint32_t)obj->opacity_value * u->alpha /
                                               UINT8_MAX);
            }
        }
        if ((u->orig_has_pre != 0) && (orig_cb != NULL))
        {
            orig_cb(obj, cb_type);
        }
        return;
    }

    if (orig_cb != NULL)
    {
        orig_cb(obj, cb_type);
    }
}

/* A curve table read at u, both in [0, 1], linear between two samples. */
static float gui_view_entrance_curve(const float *table, float u)
{
    int32_t i;
    float f;

    if (u <= 0.0f)
    {
        return table[0];
    }
    if (u >= 1.0f)
    {
        return table[GUI_VIEW_ENTRANCE_CURVE_POINTS - 1];
    }

    f = u * (float)(GUI_VIEW_ENTRANCE_CURVE_POINTS - 1);
    i = (int32_t)f;
    f -= (float)i;

    return table[i] + (table[i + 1] - table[i]) * f;
}

/* How much of the run the landing may use: a unit that rebounds needs the
 * rest of it to go past its place and come back. */
static float gui_view_entrance_land_time(float bounce)
{
    return 1.0f - GUI_VIEW_ENTRANCE_LAND_SHARE * bounce;
}

static float gui_view_entrance_clamp01(float v)
{
    if (v < 0.0f)
    {
        return 0.0f;
    }
    if (v > 1.0f)
    {
        return 1.0f;
    }
    return v;
}

static float gui_view_entrance_jitter(uint32_t i, uint32_t s)
{
    float v = sinf((float)i * 127.1f + (float)s * 311.7f) * 43758.5453f;
    return v - floorf(v);
}

/* Main axis of the motion: vertical styles move on y, the others on x. */
static bool gui_view_entrance_is_vertical(gui_view_entrance_style_t style)
{
    return (style == GUI_VIEW_ENTRANCE_FROM_BOTTOM) || (style == GUI_VIEW_ENTRANCE_FROM_TOP) ||
           (style == GUI_VIEW_ENTRANCE_FROM_CENTER) || (style == GUI_VIEW_ENTRANCE_RISE) ||
           (style == GUI_VIEW_ENTRANCE_CASCADE);
}

/* Default pull ratio of a style, 0 when the style has no pull distance. */
static float gui_view_entrance_style_ratio(const gui_view_entrance_t *e,
                                           gui_view_entrance_style_t style)
{
    float def;

    switch (style)
    {
    case GUI_VIEW_ENTRANCE_FROM_CENTER:
        def = 1.0f;
        break;
    case GUI_VIEW_ENTRANCE_SPIN:
        def = 0.41f;
        break;
    case GUI_VIEW_ENTRANCE_RISE:
    case GUI_VIEW_ENTRANCE_POP:
    case GUI_VIEW_ENTRANCE_CASCADE:
        return 0.0f;
    default:
        def = GUI_VIEW_ENTRANCE_PULL_RATIO;
        break;
    }

    return (e->run.offset_ratio >= 0.0f) ? e->run.offset_ratio : def;
}

/* Fill the pose of every unit for the given time. Every unit reads its own
 * effective style and fade, so the groups may move differently. */
static void gui_view_entrance_apply_timeline(gui_view_entrance_t *e, uint32_t now, bool prestart)
{
    float bounce = (float)e->run.bounce / 100.0f;

    for (uint8_t i = 0; i < e->unit_cnt; i++)
    {
        gui_view_entrance_unit_t *g = &e->units[i];
        const gui_view_entrance_preset_t *preset = &g_EntrancePreset[g->style];
        float k = (g->style == GUI_VIEW_ENTRANCE_RISE) ? 0.0f : bounce;
        bool  vertical = gui_view_entrance_is_vertical(g->style);
        float land_time;
        float scale_dir;
        float tilt_dir;
        float t;
        float u;
        float land;
        float land2;

        if (prestart)
        {
            t = 0.0f;
        }
        else
        {
            t = (float)((int32_t)(now - e->t0_ms) - (int32_t)g->delay_ms);
        }
        u = gui_view_entrance_clamp01(t / (float)e->run.duration_ms);

        /* The fade may be longer than the motion, so it is solved first. */
        if (g->fade_ms != 0)
        {
            float q = gui_view_entrance_clamp01(t / (float)g->fade_ms);
            g->alpha = (uint8_t)(UINT8_MAX * q * q * (3.0f - 2.0f * q) + 0.5f);
        }
        else
        {
            g->alpha = UINT8_MAX;
        }

        if (u >= 1.0f)
        {
            g->dx = 0.0f;
            g->dy = 0.0f;
            g->angle = 0.0f;
            g->scale = 1.0f;
            g->identity = 1;
            continue;
        }

        /* The landing carries the unit to its place, the rebound window pushes
         * it past and brings it back. The cross axis leads the main one by a
         * fraction of the run. */
        land_time = gui_view_entrance_land_time(k);
        land = gui_view_entrance_curve(g_EntranceCurveFlat,
                                       gui_view_entrance_clamp01(u / land_time));
        land2 = gui_view_entrance_curve(g_EntranceCurveFlat,
                                        gui_view_entrance_clamp01((u + 0.2f * u * (1.0f - u)) /
                                                                  land_time));
        k *= gui_view_entrance_curve(g_EntranceCurveRebound, u);

        if (vertical)
        {
            g->dx = g->off_x0 * land2 + g->reb_x * k;
            g->dy = g->off_y0 * land + g->reb_y * k;
        }
        else
        {
            g->dx = g->off_x0 * land + g->reb_x * k;
            g->dy = g->off_y0 * land2 + g->reb_y * k;
        }
        scale_dir = (g->scale0 < 1.0f) ? 1.0f : ((g->scale0 > 1.0f) ? -1.0f : 0.0f);
        tilt_dir = (g->angle0 > 0.0f) ? 1.0f : ((g->angle0 < 0.0f) ? -1.0f : 0.0f);
        g->angle = g->angle0 * land - tilt_dir * preset->tilt_reb * k;
        g->scale = 1.0f + (g->scale0 - 1.0f) * land + scale_dir * preset->scale_reb * k;
        g->dx = roundf(g->dx);      /* sub-pixel offsets tear between sections */
        g->dy = roundf(g->dy);
        g->identity = 0;
    }
}

static bool gui_view_entrance_center_after(const gui_view_entrance_unit_t *a,
                                           const gui_view_entrance_unit_t *b)
{
    if (a->cy != b->cy)
    {
        return a->cy > b->cy;
    }
    return a->cx > b->cx;
}

/* Cascade splits its rows on the top edge, so its sort key has to be the top
 * edge too; sorting by the center would order a tall card after the row below. */
static bool gui_view_entrance_top_after(const int32_t *top, const int32_t *left,
                                        uint8_t a, uint8_t b)
{
    if (top[a] != top[b])
    {
        return top[a] > top[b];
    }
    return left[a] > left[b];
}

/* Sort the units, split them into rows (cascade) and assign the delay of every
 * unit plus the total duration. */
static void gui_view_entrance_schedule(gui_view_entrance_t *e, const int32_t *top,
                                       const int32_t *left, const float *ref_dist,
                                       int32_t view_h)
{
    uint8_t order[GUI_VIEW_ENTRANCE_MAX_UNITS];
    uint8_t row[GUI_VIEW_ENTRANCE_MAX_UNITS];
    uint8_t col[GUI_VIEW_ENTRANCE_MAX_UNITS];
    uint8_t n = e->unit_cnt;
    bool cascade = (e->run_style == GUI_VIEW_ENTRANCE_CASCADE);
    bool reverse = (e->run_style == GUI_VIEW_ENTRANCE_FROM_BOTTOM);
    float max_delay = 0.0f;

    if (n == 0)
    {
        /* Nothing to play, the next tick finishes. */
        e->total_ms = 0;
        return;
    }

    /* Stable insertion sort, top to bottom then left to right. */
    for (uint8_t i = 0; i < n; i++)
    {
        order[i] = i;
    }
    for (uint8_t i = 1; i < n; i++)
    {
        uint8_t key = order[i];
        int32_t j = (int32_t)i - 1;

        while (j >= 0)
        {
            bool after = cascade
                         ? gui_view_entrance_top_after(top, left, order[j], key)
                         : gui_view_entrance_center_after(&e->units[order[j]], &e->units[key]);

            if (after == false)
            {
                break;
            }
            order[j + 1] = order[j];
            j--;
        }
        order[j + 1] = key;
    }

    if (cascade)
    {
        float threshold = 0.045f * (float)view_h;
        int32_t row_y1 = top[order[0]];
        uint8_t rows = 0;

        if (threshold < 16.0f)
        {
            threshold = 16.0f;
        }

        /* Rows: the top edge jumps by more than the threshold. */
        row[order[0]] = 0;
        for (uint8_t k = 1; k < n; k++)
        {
            uint8_t idx = order[k];

            if ((float)(top[idx] - row_y1) > threshold)
            {
                rows++;
                row_y1 = top[idx];
            }
            row[idx] = rows;
        }

        /* Columns: left to right inside every row. */
        for (uint8_t rr = 0; rr <= rows; rr++)
        {
            uint8_t cols[GUI_VIEW_ENTRANCE_MAX_UNITS];
            uint8_t ncol = 0;

            for (uint8_t k = 0; k < n; k++)
            {
                if (row[order[k]] == rr)
                {
                    cols[ncol] = order[k];
                    ncol++;
                }
            }
            for (uint8_t i = 1; i < ncol; i++)
            {
                uint8_t key = cols[i];
                int32_t j = (int32_t)i - 1;

                while ((j >= 0) && (left[cols[j]] > left[key]))
                {
                    cols[j + 1] = cols[j];
                    j--;
                }
                cols[j + 1] = key;
            }
            for (uint8_t k = 0; k < ncol; k++)
            {
                col[cols[k]] = k;
            }
        }
    }

    for (uint8_t k = 0; k < n; k++)
    {
        uint8_t idx = reverse ? order[n - 1 - k] : order[k];
        gui_view_entrance_unit_t *g = &e->units[idx];
        float stagger = (float)e->run.stagger_ms;
        float delay;

        switch (e->run_style)
        {
        case GUI_VIEW_ENTRANCE_FROM_CENTER:
            /* The further the unit flies, the later it starts. The distance is
             * the one of the page style, not of an overridden group. */
            delay = ref_dist[idx] * 0.75f * stagger / 52.0f;
            break;
        case GUI_VIEW_ENTRANCE_RISE:
        case GUI_VIEW_ENTRANCE_POP:
            delay = (float)k * stagger * 0.6f;
            break;
        case GUI_VIEW_ENTRANCE_CASCADE:
            delay = (float)(row[idx] + col[idx]) * stagger;
            break;
        default:
            delay = (float)k * stagger;
            break;
        }

        /* A legal but large stagger must not overflow the stored delay. */
        if (delay > (float)GUI_VIEW_ENTRANCE_MAX_DELAY_MS)
        {
            delay = (float)GUI_VIEW_ENTRANCE_MAX_DELAY_MS;
        }
        g->delay_ms = (uint32_t)(delay + 0.5f);
        max_delay = (delay > max_delay) ? delay : max_delay;
    }

    /* Each unit ends at its own delay plus its own motion or fade, whichever is
     * longer, so a group with a longer fade is not cut off. */
    e->total_ms = (uint32_t)(max_delay + 0.5f);
    for (uint8_t i = 0; i < n; i++)
    {
        gui_view_entrance_unit_t *g = &e->units[i];
        uint32_t fade = (g->fade_ms != 0) ? (uint32_t)g->fade_ms : 0u;
        uint32_t end = g->delay_ms + ((e->run.duration_ms > fade)
                                      ? (uint32_t)e->run.duration_ms : fade);

        e->total_ms = (end > e->total_ms) ? end : e->total_ms;
    }
}

/* Start pose of unit i under one style, see the style table of the design doc. */
static void gui_view_entrance_start_pose(gui_view_entrance_t *e, uint8_t i,
                                         gui_view_entrance_style_t style,
                                         gui_view_entrance_pose_t *pose)
{
    gui_view_entrance_unit_t *g = &e->units[i];
    float w = (float)e->base.w;
    float h = (float)e->base.h;
    const gui_view_entrance_preset_t *preset = &g_EntrancePreset[style];
    float ratio = gui_view_entrance_style_ratio(e, style);
    float limit = 4.0f * (w + h);
    float cx = (float)g->cx;
    float cy = (float)g->cy;
    float off_x = 0.0f;
    float off_y = 0.0f;
    float angle0 = 0.0f;
    float lateral;
    float side;
    float tilt = (e->run.bounce != 0)
                 ? preset->tilt + preset->tilt_jitter * gui_view_entrance_jitter(i, 1)
                 : 0.0f;

    switch (style)
    {
    case GUI_VIEW_ENTRANCE_FROM_BOTTOM:
        off_x = (w * 0.5f - cx) * ratio;
        off_y = (h * (1.0f + GUI_VIEW_ENTRANCE_ORIGIN_OUTSIDE) - cy) * ratio;
        break;
    case GUI_VIEW_ENTRANCE_FROM_TOP:
        off_x = (w * 0.5f - cx) * ratio;
        off_y = (-h * GUI_VIEW_ENTRANCE_ORIGIN_OUTSIDE - cy) * ratio;
        break;
    case GUI_VIEW_ENTRANCE_FROM_LEFT:
        off_x = (-w * GUI_VIEW_ENTRANCE_ORIGIN_OUTSIDE - cx) * ratio;
        off_y = (h * 0.5f - cy) * ratio;
        break;
    case GUI_VIEW_ENTRANCE_FROM_RIGHT:
        off_x = (w * (1.0f + GUI_VIEW_ENTRANCE_ORIGIN_OUTSIDE) - cx) * ratio;
        off_y = (h * 0.5f - cy) * ratio;
        break;
    case GUI_VIEW_ENTRANCE_FROM_CENTER:
        off_x = (w * 0.5f - cx) * ratio;
        off_y = (h * 0.5f - cy) * ratio;
        break;
    case GUI_VIEW_ENTRANCE_RISE:
        off_y = roundf(h * GUI_VIEW_ENTRANCE_RISE_RATIO);
        break;
    case GUI_VIEW_ENTRANCE_SPIN:
        {
            bool to_left = (cx < w * 0.5f);
            float edge;
            float dir;

            if (fabsf(cx - w * 0.5f) < 8.0f)
            {
                to_left = ((i % 2) != 0);
            }
            edge = to_left ? (-0.15f * w) : (1.15f * w);
            dir = to_left ? -1.0f : 1.0f;

            off_x = (edge - cx) * ratio;
            angle0 = (e->run.bounce != 0)
                     ? dir * 55.0f * (0.8f + 0.35f * gui_view_entrance_jitter(i, 1))
                     : 0.0f;
        }
        break;
    case GUI_VIEW_ENTRANCE_CASCADE:
        /* The bottom edge of the unit starts 8 px above the page top. */
        off_y = -((cy + (float)g->obj->h * 0.5f) + 8.0f);
        break;
    default:
        break;
    }

    if (style == GUI_VIEW_ENTRANCE_POP)
    {
        side = ((i % 2) != 0) ? 1.0f : -1.0f;
        angle0 = side * tilt;
    }
    else if (style == GUI_VIEW_ENTRANCE_FROM_CENTER)
    {
        side = (fabsf(off_x) > 4.0f) ? ((off_x > 0.0f) ? 1.0f : -1.0f)
               : (((i % 2) != 0) ? 1.0f : -1.0f);
        angle0 = side * tilt;
    }
    else if ((style != GUI_VIEW_ENTRANCE_SPIN) && (style != GUI_VIEW_ENTRANCE_RISE) &&
             (style != GUI_VIEW_ENTRANCE_CASCADE))
    {
        /* fromBottom / fromTop / fromLeft / fromRight */
        lateral = gui_view_entrance_is_vertical(style) ? off_x : off_y;
        side = (fabsf(lateral) > 4.0f) ? ((lateral > 0.0f) ? 1.0f : -1.0f)
               : (((i % 2) != 0) ? 1.0f : -1.0f);
        angle0 = side * tilt;
    }

    pose->off_x = (off_x > limit) ? limit : ((off_x < -limit) ? -limit : off_x);
    pose->off_y = (off_y > limit) ? limit : ((off_y < -limit) ? -limit : off_y);
    pose->scale0 = preset->scale0;
    pose->angle0 = angle0;
}

/* Start pose and delay of every unit, from its position in the container. */
static void gui_view_entrance_compute_layout(gui_view_entrance_t *e)
{
    int32_t top[GUI_VIEW_ENTRANCE_MAX_UNITS] = {0};
    int32_t left[GUI_VIEW_ENTRANCE_MAX_UNITS] = {0};
    float ref_dist[GUI_VIEW_ENTRANCE_MAX_UNITS] = {0};

    if (e->unit_cnt == 0)
    {
        e->total_ms = 0;
        return;
    }

    for (uint8_t i = 0; i < e->unit_cnt; i++)
    {
        gui_view_entrance_unit_t *g = &e->units[i];
        gui_obj_t *o = g->obj;
        gui_view_entrance_pose_t page;
        gui_view_entrance_pose_t pose;
        float len;
        float rebound;

        left[i] = o->x;
        top[i] = o->y;
        g->cx = o->x + o->w / 2;
        g->cy = o->y + o->h / 2;
        g->px = o->w / 2;
        g->py = o->h / 2;

        /* The distance of the page style decides the delay, so an overridden
         * group keeps the delay the page gives it. */
        gui_view_entrance_start_pose(e, i, e->run_style, &page);
        ref_dist[i] = hypotf(page.off_x, page.off_y);

        gui_view_entrance_start_pose(e, i, g->style, &pose);
        g->off_x0 = pose.off_x;
        g->off_y0 = pose.off_y;
        g->scale0 = pose.scale0;
        g->angle0 = pose.angle0;
        g->dx = pose.off_x;
        g->dy = pose.off_y;
        g->angle = pose.angle0;
        g->scale = pose.scale0;
        g->alpha = 0;
        g->identity = 0;

        /* The unit goes past its place along the line it came from, so the
         * rebound vector is that line, against the start offset. */
        len = hypotf(pose.off_x, pose.off_y);
        if (len > 0.5f)
        {
            rebound = -g_EntrancePreset[g->style].travel_reb / len;
            g->reb_x = pose.off_x * rebound;
            g->reb_y = pose.off_y * rebound;
        }
        else
        {
            g->reb_x = 0.0f;
            g->reb_y = 0.0f;
        }
    }

    gui_view_entrance_schedule(e, top, left, ref_dist, e->base.h);
}

/* Drop the released units and hook every new direct child. */
static void gui_view_entrance_collect(gui_view_entrance_t *e)
{
    gui_node_list_t *node = NULL;
    uint8_t n = 0;

    for (uint8_t i = 0; i < e->unit_cnt; i++)
    {
        if (e->units[i].obj != NULL)
        {
            e->units[n] = e->units[i];
            n++;
        }
    }
    e->unit_cnt = n;

    gui_list_for_each(node, &e->base.child_list)
    {
        gui_obj_t *child = gui_list_entry(node, gui_obj_t, brother_list);
        gui_view_entrance_unit_t *u;

        if ((child->create_done == false) ||
            (gui_view_entrance_find_unit(e, child) != NULL) ||
            (child->obj_cb == gui_view_entrance_member_cb))
        {
            continue;
        }
        if (e->unit_cnt >= GUI_VIEW_ENTRANCE_MAX_UNITS)
        {
            if (e->overflow_warned == 0)
            {
                e->overflow_warned = 1;
                gui_log("[GVE] %s: more than %d children, the rest is not animated\n",
                        e->base.name, GUI_VIEW_ENTRANCE_MAX_UNITS);
            }
            continue;
        }

        u = &e->units[e->unit_cnt];
        memset(u, 0, sizeof(gui_view_entrance_unit_t));
        u->obj = child;
        u->orig_cb = child->obj_cb;
        u->orig_has_pre = child->has_pre_process_cb;
        u->orig_has_destroy = child->has_destroy_cb;
        u->scale = 1.0f;
        u->alpha = UINT8_MAX;
        u->identity = 1;
        child->obj_cb = gui_view_entrance_member_cb;
        child->has_pre_process_cb = true;
        child->has_destroy_cb = true;
        e->unit_cnt++;
    }
}

/* Effective style of one unit: its own override, else the page style. A unit is
 * a group when the callback saved by collect() is the group one. */
static gui_view_entrance_style_t gui_view_entrance_unit_style(
    const gui_view_entrance_unit_t *u, gui_view_entrance_style_t page)
{
    if (u->orig_cb == gui_view_entrance_group_cb)
    {
        const gui_view_entrance_group_t *g = (const gui_view_entrance_group_t *)u->obj;

        if (g->own_style != 0)
        {
            return g->style;
        }
    }
    return page;
}

/* Snapshot the options, collect the children and lay them out for a new run.
 * The per unit style and fade are taken here, so a change made while the
 * entrance is playing only shows up on the next run. */
static void gui_view_entrance_prepare_run(gui_view_entrance_t *e)
{
    e->run = e->opt;
    e->run_style = e->style;
    if (e->run.duration_ms == 0)
    {
        e->run.duration_ms = GUI_VIEW_ENTRANCE_DURATION_MS;
    }

    gui_view_entrance_collect(e);

    for (uint8_t i = 0; i < e->unit_cnt; i++)
    {
        gui_view_entrance_unit_t *u = &e->units[i];

        u->style = gui_view_entrance_unit_style(u, e->run_style);
        u->fade_ms = (e->run.fade != 0)
                     ? (e->run.fade_ms != 0
                        ? e->run.fade_ms : gui_view_entrance_default_fade_ms(u->style))
                     : 0;
    }

    gui_view_entrance_compute_layout(e);
}

static void gui_view_entrance_tick(gui_view_entrance_t *e)
{
    gui_view_t *cur = gui_view_get_current();
    gui_view_t *next = gui_view_get_next();
    bool active = (cur == e->view) && (next == NULL);
    uint32_t now = gui_ms_get();
    uint32_t frame = gui_get_dc()->frame_count;
    bool gap = gui_view_entrance_no_tick_since(e);

    e->seen = 1;
    e->last_frame = frame;

    if (e->state == GUI_VIEW_ENTRANCE_STATE_BUILDING)
    {
        /* First frame: every child created in on_switch_in exists by now. */
        gui_view_entrance_prepare_run(e);
        e->state = GUI_VIEW_ENTRANCE_STATE_WAITING;
        e->view_was_active = false;
    }
    else if (gap)
    {
        e->view_was_active = false;

        if (e->cmd_pending == 0)
        {
            if (gui_view_entrance_is_playing(e))
            {
                gui_view_entrance_end_run(e);
            }
            e->replay_blocked = 0;
            if ((e->state == GUI_VIEW_ENTRANCE_STATE_FINISHED) && (e->opt.auto_replay != 0))
            {
                gui_view_entrance_prepare_run(e);
                e->state = GUI_VIEW_ENTRANCE_STATE_WAITING;
            }
        }
    }

    if ((cur == e->view) || (next == e->view))
    {
        e->was_involved = 1;
        e->cmd_pending = 0;     /* the page takes part, the owed run is served */
    }
    else if (e->was_involved != 0)
    {
        e->was_involved = 0;
        e->replay_blocked = 0;
    }

    if ((next == e->view) && (e->state == GUI_VIEW_ENTRANCE_STATE_FINISHED) &&
        (e->opt.auto_replay != 0) && (e->replay_blocked == 0))
    {
        e->view_was_active = false;
        gui_view_entrance_prepare_run(e);
        e->state = GUI_VIEW_ENTRANCE_STATE_WAITING;
    }

    if ((e->state == GUI_VIEW_ENTRANCE_STATE_WAITING) && (cur != e->view) &&
        (next != e->view) && (e->cmd_pending == 0))
    {
        gui_view_entrance_end_run(e);
        e->view_was_active = false;
        return;
    }

    if (active != (bool)e->view_was_active)
    {
        e->view_was_active = active;
        if (active)
        {
            if (e->state == GUI_VIEW_ENTRANCE_STATE_FINISHED)
            {
                if ((e->opt.auto_replay != 0) && (e->replay_blocked == 0))
                {
                    gui_view_entrance_restart(e);
                }
                else
                {
                    e->replay_blocked = 0;
                }
                return;
            }
        }
        else if (gui_view_entrance_is_playing(e))
        {
            gui_view_entrance_end_run(e);
        }
    }

    if (e->state == GUI_VIEW_ENTRANCE_STATE_WAITING)
    {
        if (active)
        {
            e->state = GUI_VIEW_ENTRANCE_STATE_RUNNING;
            e->t0_ms = now;
            gui_view_entrance_apply_timeline(e, e->t0_ms, false);
            gui_fb_change();
        }
        else
        {
            gui_view_entrance_apply_timeline(e, now, true);
        }
        return;
    }

    if (e->state == GUI_VIEW_ENTRANCE_STATE_RUNNING)
    {
        if ((uint32_t)(now - e->t0_ms) >= e->total_ms)
        {
            gui_view_entrance_end_run(e);
        }
        else
        {
            gui_view_entrance_apply_timeline(e, now, false);
            gui_fb_change();
        }
    }
    if (active)
    {
        e->replay_blocked = 0;
        e->cmd_pending = 0;
    }
}

static void gui_view_entrance_destroy(gui_view_entrance_t *e)
{
    gui_view_entrance_t **pp = &g_EntranceList;

    for (uint8_t i = 0; i < e->unit_cnt; i++)
    {
        gui_view_entrance_unit_t *u = &e->units[i];

        if (u->obj != NULL)
        {
            u->obj->obj_cb = u->orig_cb;
            u->obj->has_pre_process_cb = u->orig_has_pre;
            u->obj->has_destroy_cb = u->orig_has_destroy;
            u->obj = NULL;
        }
    }

    while (*pp != NULL)
    {
        if (*pp == e)
        {
            *pp = e->next;
            break;
        }
        pp = &(*pp)->next;
    }
}

static void gui_view_entrance_cb(gui_obj_t *obj, T_OBJ_CB_TYPE cb_type)
{
    gui_view_entrance_t *e = (gui_view_entrance_t *)obj;

    switch (cb_type)
    {
    case OBJ_PRE_PROCESS:
        gui_view_entrance_tick(e);
        break;
    case OBJ_DESTROY:
        gui_view_entrance_destroy(e);
        break;
    default:
        break;
    }
}

/* A group paints nothing, it only has to keep the touch events of its children
 * alive: the engine collects them once per frame from the PRE of the object. */
static void gui_view_entrance_group_cb(gui_obj_t *obj, T_OBJ_CB_TYPE cb_type)
{
    if (cb_type == OBJ_PRE_PROCESS)
    {
        gui_obj_enable_event(obj, GUI_EVENT_TOUCH_PRESSED, "touch");
        gui_obj_enable_event(obj, GUI_EVENT_TOUCH_RELEASED, "touch");
        gui_obj_enable_event(obj, GUI_EVENT_TOUCH_CLICKED, "touch");
        gui_obj_enable_event(obj, GUI_EVENT_TOUCH_LONG, "touch");
    }
}

/* End the run without touching the replay mark. */
static void gui_view_entrance_end_run(gui_view_entrance_t *e)
{
    if (gui_view_entrance_is_playing(e) == false)
    {
        return;
    }

    for (uint8_t i = 0; i < e->unit_cnt; i++)
    {
        gui_view_entrance_unit_t *g = &e->units[i];

        g->dx = 0.0f;
        g->dy = 0.0f;
        g->angle = 0.0f;
        g->scale = 1.0f;
        g->alpha = UINT8_MAX;
        g->identity = 1;
    }
    e->state = GUI_VIEW_ENTRANCE_STATE_FINISHED;
    gui_fb_change();
}

static uint16_t gui_view_entrance_default_fade_ms(gui_view_entrance_style_t style)
{
    switch (style)
    {
    case GUI_VIEW_ENTRANCE_RISE:
        return 200;
    case GUI_VIEW_ENTRANCE_POP:
        return 133;
    case GUI_VIEW_ENTRANCE_SPIN:
        return 100;
    default:
        return GUI_VIEW_ENTRANCE_FADE_MS;
    }
}

static void gui_view_entrance_options_init(gui_view_entrance_options_t *opt)
{
    memset(opt, 0, sizeof(gui_view_entrance_options_t));
    opt->duration_ms = GUI_VIEW_ENTRANCE_DURATION_MS;
    opt->stagger_ms = GUI_VIEW_ENTRANCE_STAGGER_MS;
    opt->offset_ratio = GUI_VIEW_ENTRANCE_RATIO_DEFAULT;
    opt->bounce = GUI_VIEW_ENTRANCE_BOUNCE;
    opt->fade = 1;
    opt->auto_replay = 1;
}

/*============================================================================*
 *                           Public Functions
 *============================================================================*/
gui_view_entrance_t *gui_view_entrance_create(gui_view_t *view, const char *name,
                                              gui_view_entrance_style_t style)
{
    gui_view_entrance_t *e;
    gui_obj_t *root;

    if (view == NULL)
    {
        return NULL;
    }
    if ((uint32_t)style > (uint32_t)GUI_VIEW_ENTRANCE_CASCADE)
    {
        gui_log("[GVE] unknown style %d\n", (int)style);
        return NULL;
    }

    e = (gui_view_entrance_t *)gui_malloc(sizeof(gui_view_entrance_t));
    if (e == NULL)
    {
        gui_log("[GVE] malloc %d failed\n", (int)sizeof(gui_view_entrance_t));
        return NULL;
    }
    memset(e, 0, sizeof(gui_view_entrance_t));

    root = GUI_BASE(e);
    gui_obj_ctor(root, GUI_BASE(view), name, 0, 0, GUI_BASE(view)->w, GUI_BASE(view)->h);
    root->obj_cb = gui_view_entrance_cb;
    root->has_pre_process_cb = true;
    root->has_destroy_cb = true;
    root->type = GUI_VENDOR_TYPE;
    gui_list_init(&root->child_list);
    gui_list_insert_before(&root->parent->child_list, &root->brother_list);

    gui_view_entrance_options_init(&e->opt);
    e->style = style;
    e->run_style = style;
    e->view = view;
    e->state = GUI_VIEW_ENTRANCE_STATE_BUILDING;
    e->next = g_EntranceList;
    g_EntranceList = e;

    root->create_done = true;

    return e;
}

gui_obj_t *gui_view_entrance_group_create(gui_view_entrance_t *e, const char *name,
                                          int16_t x, int16_t y, int16_t w, int16_t h)
{
    gui_view_entrance_group_t *g;
    gui_obj_t *base;

    if (e == NULL)
    {
        return NULL;
    }

    g = (gui_view_entrance_group_t *)gui_malloc(sizeof(gui_view_entrance_group_t));
    if (g == NULL)
    {
        gui_log("[GVE] malloc %d failed\n", (int)sizeof(gui_view_entrance_group_t));
        return NULL;
    }
    memset(g, 0, sizeof(gui_view_entrance_group_t));

    base = GUI_BASE(g);
    gui_obj_ctor(base, GUI_BASE(e), name, x, y, w, h);
    base->type = GUI_VENDOR_TYPE;
    base->obj_cb = gui_view_entrance_group_cb;
    base->has_pre_process_cb = true;
    gui_list_init(&base->child_list);
    gui_list_insert_before(&base->parent->child_list, &base->brother_list);
    base->create_done = true;

    return base;
}

static bool gui_view_entrance_is_container(const gui_obj_t *obj)
{
    for (const gui_view_entrance_t *e = g_EntranceList; e != NULL; e = e->next)
    {
        if ((const gui_obj_t *)e == obj)
        {
            return true;
        }
    }
    return false;
}

static gui_view_entrance_group_t *gui_view_entrance_group_of(gui_obj_t *group)
{
    gui_view_entrance_unit_t *u = NULL;
    gui_view_entrance_t *e;

    if ((group == NULL) || (group->parent == NULL) ||
        (gui_view_entrance_is_container(group->parent) == false))
    {
        return NULL;
    }
    if (group->obj_cb == gui_view_entrance_group_cb)
    {
        return (gui_view_entrance_group_t *)group;
    }
    if (group->obj_cb != gui_view_entrance_member_cb)
    {
        return NULL;
    }

    e = gui_view_entrance_find_by_obj(group, &u);
    if ((e == NULL) || (u == NULL) || (u->orig_cb != gui_view_entrance_group_cb))
    {
        return NULL;
    }
    return (gui_view_entrance_group_t *)group;
}

bool gui_view_entrance_group_set_style(gui_obj_t *group, gui_view_entrance_style_t style)
{
    gui_view_entrance_group_t *g = gui_view_entrance_group_of(group);

    if (g == NULL)
    {
        gui_log("[GVE] not a group of an entrance\n");
        return false;
    }
    if ((uint32_t)style > (uint32_t)GUI_VIEW_ENTRANCE_CASCADE)
    {
        gui_log("[GVE] unknown style %d\n", (int)style);
        return false;
    }
    if (style == GUI_VIEW_ENTRANCE_CASCADE)
    {
        /* Cascade is a page level choreography: it needs the rows of the whole
         * page, a single group cannot run it. */
        gui_log("[GVE] cascade is not available for a single group\n");
        return false;
    }

    g->style = style;
    g->own_style = 1;
    return true;
}

bool gui_view_entrance_group_reset_style(gui_obj_t *group)
{
    gui_view_entrance_group_t *g = gui_view_entrance_group_of(group);

    if (g == NULL)
    {
        gui_log("[GVE] not a group of an entrance\n");
        return false;
    }

    g->own_style = 0;
    return true;
}

bool gui_view_entrance_set_style(gui_view_entrance_t *e, gui_view_entrance_style_t style)
{
    if (e == NULL)
    {
        return false;
    }
    if ((uint32_t)style > (uint32_t)GUI_VIEW_ENTRANCE_CASCADE)
    {
        gui_log("[GVE] unknown style %d\n", (int)style);
        return false;
    }
    e->style = style;
    return true;
}

bool gui_view_entrance_set_options(gui_view_entrance_t *e,
                                   const gui_view_entrance_options_t *opt)
{
    if (e == NULL)
    {
        return false;
    }
    if (opt == NULL)
    {
        gui_view_entrance_options_init(&e->opt);
        return true;
    }
    if (!isfinite(opt->offset_ratio))
    {
        gui_log("[GVE] offset ratio has to be a finite number\n");
        return false;
    }
    if (opt->offset_ratio > GUI_VIEW_ENTRANCE_RATIO_MAX)
    {
        gui_log("[GVE] offset ratio above %.1f is rejected\n",
                (double)GUI_VIEW_ENTRANCE_RATIO_MAX);
        return false;
    }

    e->opt = *opt;
    if (e->opt.bounce > 100)
    {
        e->opt.bounce = 100;
    }
    return true;
}

bool gui_view_entrance_get_options(const gui_view_entrance_t *e,
                                   gui_view_entrance_options_t *opt)
{
    if ((e == NULL) || (opt == NULL))
    {
        return false;
    }

    *opt = e->opt;
    return true;
}

void gui_view_entrance_finish(gui_view_entrance_t *e)
{
    if (e == NULL)
    {
        return;
    }
    e->cmd_pending = gui_view_entrance_no_tick_since(e);
    if (e->state == GUI_VIEW_ENTRANCE_STATE_BUILDING)
    {
        /* Not ticked yet: hook the children so they are known, then end. */
        gui_view_entrance_prepare_run(e);
        e->state = GUI_VIEW_ENTRANCE_STATE_WAITING;
    }
    if (gui_view_entrance_is_playing(e))
    {
        gui_view_entrance_end_run(e);
    }

    /* Only an explicit finish() blocks the replay of this entry; a run which
     * ends by itself, or because the view left, replays normally. */
    e->replay_blocked = 1;
}

bool gui_view_entrance_restart(gui_view_entrance_t *e)
{
    bool active;

    if (e == NULL)
    {
        return false;
    }
    if (e->state == GUI_VIEW_ENTRANCE_STATE_BUILDING)
    {
        return true;    /* the first tick starts it with the current settings */
    }

    active = (gui_view_get_current() == e->view) && (gui_view_get_next() == NULL);

    e->cmd_pending = (uint8_t)((active == false) || gui_view_entrance_no_tick_since(e));
    e->replay_blocked = 0;
    gui_view_entrance_prepare_run(e);
    e->view_was_active = active;
    e->t0_ms = gui_ms_get();

    if (active)
    {
        e->state = GUI_VIEW_ENTRANCE_STATE_RUNNING;
        gui_view_entrance_apply_timeline(e, e->t0_ms, false);
    }
    else
    {
        e->state = GUI_VIEW_ENTRANCE_STATE_WAITING;
        gui_view_entrance_apply_timeline(e, e->t0_ms, true);
    }
    gui_fb_change();

    return true;
}

bool gui_view_entrance_is_running(const gui_view_entrance_t *e)
{
    if (e == NULL)
    {
        return false;
    }
    return (e->state == GUI_VIEW_ENTRANCE_STATE_BUILDING) || gui_view_entrance_is_playing(e);
}

/** @} */ /* End of GUI_VIEW_ENTRANCE */
