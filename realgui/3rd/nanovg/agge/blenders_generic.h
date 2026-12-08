#pragma once

#include "pixel.h"

/* MVE (Helium) intrinsics live in arm_mve.h on Cortex-M55/M85 with mve.fp.
 * __ARM_FEATURE_MVE: 0/undef = none, 1 = integer, 2 = integer + float. */
#if defined(__ARM_FEATURE_MVE) && (__ARM_FEATURE_MVE >= 2)
#  include <arm_mve.h>
#endif

namespace agge
{
template <typename PixelT>
class blender_solid_color_rgb
{
public:
    typedef PixelT pixel;
    typedef uint8_t cover_type;

public:
    blender_solid_color_rgb(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 0xFF);

    void operator()(pixel *pixels, int x, int y, count_t n) const;
    void operator()(pixel *pixels, int x, int y, count_t n, const cover_type *covers) const;

    /* Expose constants to free-function MVE worker. */
    uint8_t r_() const { return _r; }
    uint8_t g_() const { return _g; }
    uint8_t b_() const { return _b; }
    uint8_t a_() const { return _a; }

private:
    uint8_t _r, _g, _b, _a;
};

template <typename PixelT>
inline blender_solid_color_rgb<PixelT>::blender_solid_color_rgb(uint8_t r, uint8_t g, uint8_t b,
                                                                uint8_t a)
    : _r(r), _g(g), _b(b), _a(a)
{
}

template <typename PixelT>
inline void blender_solid_color_rgb<PixelT>::operator()(pixel *pixels, int /*x*/, int /*y*/,
                                                        count_t n) const
{
    pixel32_rgba p(_r, _g, _b, _a);
    for (; n; --n, ++pixels)
    {
        pixel_blend<PixelT, pixel32_rgba>(*pixels, p, p.a);
    }
}

template <typename PixelT>
inline void blender_solid_color_rgb<PixelT>::operator()(pixel *pixels, int /*x*/, int /*y*/,
                                                        count_t n, const cover_type *covers) const
{
    pixel32_rgba p(_r, _g, _b, _a);
    for (; n; --n, ++pixels, ++covers)
    {
        uint8_t a = (_a * covers[0]) >> 8;

        pixel_blend<PixelT, pixel32_rgba>(*pixels, p, a);
    }
}

#if defined(__ARM_FEATURE_MVE) && (__ARM_FEATURE_MVE >= 2)
/* Destination channels of 8 BGR565 pixels, pre-shifted to the 8-bit scale that
 * pixel_blend() mixes in: r<<3, g<<2, b<<3. */
static inline uint16x8_t mve_bgr565_r8(uint16x8_t px)
{
    return vshlq_n_u16(vshrq_n_u16(px, 11), 3);
}

static inline uint16x8_t mve_bgr565_g8(uint16x8_t px)
{
    return vshlq_n_u16(vshrq_n_u16(vshlq_n_u16(px, 5), 10), 2);
}

static inline uint16x8_t mve_bgr565_b8(uint16x8_t px)
{
    return vshrq_n_u16(vshlq_n_u16(px, 11), 8);
}

/* (r<<11) | (g<<5) | b for 5/6/5-bit lane values. */
static inline uint16x8_t mve_bgr565_pack(uint16x8_t r, uint16x8_t g, uint16x8_t b)
{
    return vsliq_n_u16(vsliq_n_u16(b, g, 5), r, 11);
}

/* Source packed as pixel_blend() stores it for a > 0xf4. */
static inline uint16x8_t mve_bgr565_pack_src(uint16x8_t sr, uint16x8_t sg, uint16x8_t sb)
{
    return mve_bgr565_pack(vshrq_n_u16(sr, 3), vshrq_n_u16(sg, 2), vshrq_n_u16(sb, 3));
}

/* pixel_blend(pixel16_bgr565 &, pixel32_rgba, a) for 8 lanes at once; hi is
 * mve_bgr565_pack_src(sr, sg, sb). s*a + t*(255-a) <= 255*255, so the 16-bit
 * products cannot overflow and the result is bit-exact with the scalar version.
 * Lanes with a <= 1 keep px. */
static inline uint16x8_t mve_blend_bgr565(uint16x8_t px, uint16x8_t sr, uint16x8_t sg,
                                          uint16x8_t sb, uint16x8_t hi, uint16x8_t a,
                                          mve_pred16_t pg)
{
    const mve_pred16_t p_hi = vcmpcsq_m_n_u16(a, 0xf5, pg);
    const mve_pred16_t p_mid = vcmpcsq_m_n_u16(a, 0x02, pg) & (mve_pred16_t)~p_hi;
    const uint16x8_t ma = vsubq_u16(vdupq_n_u16(0xFF), a);
    uint16x8_t r = vshrq_n_u16(vaddq_u16(vmulq_u16(sr, a), vmulq_u16(mve_bgr565_r8(px), ma)), 11);
    uint16x8_t g = vshrq_n_u16(vaddq_u16(vmulq_u16(sg, a), vmulq_u16(mve_bgr565_g8(px), ma)), 10);
    uint16x8_t b = vshrq_n_u16(vaddq_u16(vmulq_u16(sb, a), vmulq_u16(mve_bgr565_b8(px), ma)), 11);
    uint16x8_t out = vpselq_u16(mve_bgr565_pack(r, g, b), px, p_mid);
    return vpselq_u16(hi, out, p_hi);
}

/* Solid colour over BGR565 with covers, 8 pixels per iteration. */
static inline void blender_sc_mve_bgr565(
    const blender_solid_color_rgb<pixel16_bgr565> &b,
    pixel16_bgr565 *pixels, count_t n, const uint8_t *covers)
{
    const uint16_t sr = b.r_(), sg = b.g_(), sb = b.b_(), sa = b.a_();
    const uint16_t packed = (uint16_t)(((sr >> 3) << 11) | ((sg >> 2) << 5) | (sb >> 3));
    uint16_t *p16 = reinterpret_cast<uint16_t *>(pixels);

    for (int left = (int)n; left > 0; left -= 8, p16 += 8, covers += 8)
    {
        const mve_pred16_t pg = vctp16q((uint32_t)left);
        const uint16x8_t a = vshrq_n_u16(vmulq_n_u16(vldrbq_z_u16(covers, pg), sa), 8);
        const mve_pred16_t p_ge2 = vcmpcsq_m_n_u16(a, 0x02, pg);

        if (p_ge2 == 0)
        {
            continue;   /* every lane a <= 1: pixel_blend leaves them all untouched */
        }
        if (vcmpcsq_m_n_u16(a, 0xf5, pg) == pg)
        {
            vstrhq_p_u16(p16, vdupq_n_u16(packed), pg);
            continue;
        }
        const uint16x8_t px = vldrhq_z_u16(p16, pg);
        vstrhq_p_u16(p16, mve_blend_bgr565(px, vdupq_n_u16(sr), vdupq_n_u16(sg), vdupq_n_u16(sb),
                                           vdupq_n_u16(packed), a, pg), pg);
    }
}

/* MVE specialization for BGR565 -- picks the vectorised path unconditionally.
 * Other PixelT instantiations keep the scalar primary template above. */
template <>
inline void blender_solid_color_rgb<pixel16_bgr565>::operator()(
    pixel16_bgr565 *pixels, int /*x*/, int /*y*/,
    count_t n, const cover_type *covers) const
{
    blender_sc_mve_bgr565(*this, pixels, n, covers);
}
#endif  /* __ARM_FEATURE_MVE */

}  // namespace agge
