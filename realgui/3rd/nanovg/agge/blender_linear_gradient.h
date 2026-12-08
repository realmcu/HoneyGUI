#pragma once
#include <cassert>
#include <cstdio>
#include "pixel.h"
#include "blenders_generic.h"

/* MVE (Helium) intrinsics live in arm_mve.h on Cortex-M55/M85 with mve.fp.
 * __ARM_FEATURE_MVE: 0/undef = none, 1 = integer, 2 = integer + float. */
#if defined(__ARM_FEATURE_MVE) && (__ARM_FEATURE_MVE >= 2)
#  include <arm_mve.h>
#endif

namespace agge
{
template <typename PixelT>
class blender_linear_gradient
{
public:
    typedef PixelT pixel;
    typedef uint8_t cover_type;

public:
    blender_linear_gradient(float sx, float sy, float ex, float ey, pixel32_rgba sc, pixel32_rgba ec);
    void operator()(pixel *pixels, int x, int y, count_t n, const cover_type *covers) const;
    bool gradient(float factor, pixel32_rgba &c) const;
    bool get_color(int x, int y, pixel32_rgba &c) const;

    /* Expose state to the MVE worker (defined in TU below). */
    float dx_()  const { return _dx;  }
    float dy_()  const { return _dy;  }
    float sx_()  const { return _sx;  }
    float sy_()  const { return _sy;  }
    float ex_()  const { return _ex;  }
    float ey_()  const { return _ey;  }
    float inv_() const { return _dot_product_1; }
    pixel32_rgba sc_() const { return _sc; }
    pixel32_rgba ec_() const { return _ec; }

private:
    float _sx;
    float _sy;
    float _ex;
    float _ey;
    float _dx;
    float _dy;
    float _dot_product_1;
    float _xw;
    float _yw;
    pixel32_rgba _sc;
    pixel32_rgba _ec;
};

template <typename PixelT>
inline blender_linear_gradient<PixelT>::blender_linear_gradient(float sx, float sy, float ex,
                                                                float ey,
                                                                pixel32_rgba sc, pixel32_rgba ec) : _sx(sx), _sy(sy), _ex(ex), _ey(ey), _sc(sc), _ec(ec)
{
    if (sx == ex && sy == ey)
    {
        assert(!"invalid params");
        _ex = _sx + 1;
        _ey = _sy + 1;
    }

    _dx = ex - sx;
    _dy = ey - sy;
    _dot_product_1 = 1 / (_dx * _dx + _dy * _dy);
}

template <typename PixelT>
inline bool blender_linear_gradient<PixelT>::gradient(float factor, pixel32_rgba &c) const
{
    if (factor <= 0)
    {
        c = _sc;
    }
    else if (factor >= 1.0f)
    {
        c = _ec;
    }
    else
    {
        c.r = _sc.r + (_ec.r - _sc.r) * factor;
        c.g = _sc.g + (_ec.g - _sc.g) * factor;
        c.b = _sc.b + (_ec.b - _sc.b) * factor;
        c.a = _sc.a + (_ec.a - _sc.a) * factor;
    }

    return true;
}

template <typename PixelT>
inline bool blender_linear_gradient<PixelT>::get_color(int x, int y, pixel32_rgba &c) const
{
    if (_sx == _ex && _sy == _ey)
    {
        c = _sc;
        return true;
    }
    else if (_sx == _ex)
    {
        return this->gradient((y - _sy) / _dy, c);
    }
    else if (_sy == _ey)
    {
        return this->gradient((x - _sx) / _dx, c);
    }
    else
    {
        //https://github.com/SFML/SFML/wiki/Source:-Color-Gradient
        /*if (x < _sx || y < _sy)
        {
            c = _sc;
        }
        else if (x > _ex || y > _ey)
        {
            c = _ec;
        }
        else*/
        {
            float dot_product = (x - _sx) * _dx + (y - _sy) * _dy;
            float factor = dot_product * _dot_product_1;

            return this->gradient(factor, c);
        }
    }

    //return true;
}

template <typename PixelT>
inline void blender_linear_gradient<PixelT>::operator()(pixel *pixels, int x, int y,
                                                        count_t n, const cover_type *covers) const
{
    pixel32_rgba p(0, 0, 0, 0);

    for (; n; --n, ++pixels, ++covers)
    {
        if (this->get_color(x++, y, p))
        {
            uint8_t a = (*covers * p.a) >> 8;
            pixel_blend<PixelT, pixel32_rgba>(*pixels, p, a);
        }
    }
}

#if defined(__ARM_FEATURE_MVE) && (__ARM_FEATURE_MVE >= 2)
/* Clamped gradient factor for 4 pixels at x. Keep the operation sequence (fused
 * y_term + (x - sx) * dx, then * inv, then minnm/maxnm): the output is only
 * bit-exact with the earlier kernel and the scalar path while the float
 * rounding steps stay the same. */
static inline float32x4_t lg_mve_factor(float32x4_t x, float sx, float dx, float y_term,
                                        float inv)
{
    const float32x4_t dot = vfmaq_n_f32(vdupq_n_f32(y_term), vsubq_n_f32(x, sx), dx);
    const float32x4_t f = vmulq_n_f32(dot, inv);
    return vmaxnmq_f32(vminnmq_f32(f, vdupq_n_f32(1.0f)), vdupq_n_f32(0.0f));
}

/* sc + d * f per lane (fused), truncated, even/odd halves interleaved to u16x8. */
static inline uint16x8_t lg_mve_channel(float32x4_t f_even, float32x4_t f_odd, float sc,
                                        float d)
{
    const float32x4_t v_sc = vdupq_n_f32(sc);
    const uint32x4_t ev = vreinterpretq_u32_s32(vcvtq_s32_f32(vfmaq_n_f32(v_sc, f_even, d)));
    const uint32x4_t od = vreinterpretq_u32_s32(vcvtq_s32_f32(vfmaq_n_f32(v_sc, f_odd, d)));
    return vmovntq_u32(vmovnbq_u32(vdupq_n_u16(0), ev), od);
}

/* Linear gradient over BGR565 with covers, 8 pixels per iteration: the float
 * factor runs as two f32x4 halves (even / odd pixels), the blend as u16x8. */
static inline void blender_lg_mve_bgr565(
    const blender_linear_gradient<pixel16_bgr565> &g,
    pixel16_bgr565 *pixels, int x_base, int y, count_t n,
    const uint8_t *covers)
{
    /* Degenerate gradient (sx==ex && sy==ey) -> defer to scalar; rare. */
    if (g.sx_() == g.ex_() && g.sy_() == g.ey_())
    {
        pixel32_rgba p(0, 0, 0, 0);
        int xi = x_base;
        for (count_t i = 0; i < n; ++i)
        {
            if (g.get_color(xi++, y, p))
            {
                uint8_t a = (covers[i] * p.a) >> 8;
                pixel_blend<pixel16_bgr565, pixel32_rgba>(pixels[i], p, a);
            }
        }
        return;
    }

    const float inv = g.inv_(), dx = g.dx_(), sx = g.sx_();
    const float y_term = g.dy_() * ((float)y - g.sy_());
    const pixel32_rgba sc = g.sc_(), ec = g.ec_();
    const float dr = (float)((int)ec.r - (int)sc.r), dg = (float)((int)ec.g - (int)sc.g);
    const float db = (float)((int)ec.b - (int)sc.b), da = (float)((int)ec.a - (int)sc.a);
    const bool alpha_const_ff = (sc.a == 0xFF && ec.a == 0xFF);
    const int32_t lane_init[4] = {0, 2, 4, 6};
    const float32x4_t lane_even = vcvtq_f32_s32(vld1q_s32(lane_init));
    uint16_t *p16 = reinterpret_cast<uint16_t *>(pixels);
    float x_cur = (float)x_base;

    for (int left = (int)n; left > 0; left -= 8, p16 += 8, covers += 8, x_cur += 8.0f)
    {
        const mve_pred16_t pg = vctp16q((uint32_t)left);
        const uint16x8_t cov = vldrbq_z_u16(covers, pg);
        const float32x4_t f_even = lg_mve_factor(vaddq_n_f32(lane_even, x_cur), sx, dx, y_term,
                                                 inv);
        const float32x4_t f_odd = lg_mve_factor(vaddq_n_f32(lane_even, x_cur + 1.0f), sx, dx,
                                                y_term, inv);
        uint16x8_t a;

        if (alpha_const_ff)
        {
            a = vshrq_n_u16(vmulq_n_u16(cov, 0xFF), 8);   /* cover 255 gives 254, as in scalar */
        }
        else
        {
            a = vshrq_n_u16(vmulq_u16(cov, lg_mve_channel(f_even, f_odd, (float)sc.a, da)), 8);
        }
        if (vcmpcsq_m_n_u16(a, 0x02, pg) == 0)
        {
            continue;   /* every lane a <= 1: nothing to write */
        }
        const uint16x8_t sr = lg_mve_channel(f_even, f_odd, (float)sc.r, dr);
        const uint16x8_t sg = lg_mve_channel(f_even, f_odd, (float)sc.g, dg);
        const uint16x8_t sb = lg_mve_channel(f_even, f_odd, (float)sc.b, db);
        const uint16x8_t px = vldrhq_z_u16(p16, pg);
        const uint16x8_t hi = mve_bgr565_pack_src(sr, sg, sb);
        vstrhq_p_u16(p16, mve_blend_bgr565(px, sr, sg, sb, hi, a, pg), pg);
    }
}

/* MVE specialization for BGR565 -- picks the vectorised path unconditionally.
 * Other PixelT instantiations keep the scalar primary template above. */
template <>
inline void blender_linear_gradient<pixel16_bgr565>::operator()(
    pixel16_bgr565 *pixels, int x, int y, count_t n, const cover_type *covers) const
{
    blender_lg_mve_bgr565(*this, pixels, x, y, n, covers);
}
#endif /* __ARM_FEATURE_MVE */
}  // namespace agge
