/* Draw a synthetic quad through the real walker, kernels and resolve. No ROM required. */
#include "gx.h"
#include <stdio.h>
#include <string.h>

static unsigned failures;
static uint32_t pixels[GX_W * GX_BL * 16] __attribute__((aligned(64)));

/* width: DS pixels; w1: the right side's w >> 16 (the left's is 0x80), perspective when it differs */
static void quad(unsigned scale, int w, int delta, const gx_texture *tex, int start, int step, int width, unsigned w1) {
    gx_poly p = {.count = 4, .flags = GXF_FLAT | GXF_CONSTDEPTH | (w1 == 0x80 ? GXF_AFFINE : 0) | (w ? GXF_WBUFFER : 0),
                 .ybot = 8 * scale};
    if (tex) p.flags |= GXF_TEXTURED;
    uint32_t yr = p.ybot << 16, attr = (31u << 16) | (1u << 14);
    uint32_t a8 = p.count | p.flags << 8 | (uint32_t)p.ybot << 23;
    memcpy(p.rec + 4, &attr, 4);
    memcpy(p.rec + 8, &a8, 4);
    memcpy(p.rec + 0x10, &tex, sizeof tex);
    for (int k = 0; k < 4; k++) {
        uint16_t vertex[8] = {0, k >= 2 ? w1 : 0x80, k >= 2 ? width * scale : 0, k == 1 || k == 2 ? p.ybot : 0,
                              0x4000, 0x7fff, start + (k >= 2 ? step : 0), 0};
        memcpy(p.vtx[k], vertex, sizeof vertex);
    }
    static unsigned gen;
    gx_frame f = {.d3 = tex != NULL, .clear_attr = 0x800000 + delta, .polys = &p, .yr = &yr, .npolys = 1, .gen = ++gen};
    gx_begin_frame(&f);
    void (*render[])(const gx_frame *, unsigned, uint32_t *) =
        {gx_render_bin, gx2_render_bin, gx3_render_bin, gx4_render_bin};
    render[scale - 1](&f, 0, pixels);
}

static void stripes(int scale, int mirror, int magnify) {
    uint32_t colors[128 * 8] = {0};
    for (unsigned i = 0; i < 128; i++) colors[i] = 0x1f000000 | (i & 63);
    gx_texture tex = {.texels = colors, .width = 128, .height = 8, .format = 7};
    // A long, non-power-of-two span exposes rounding at internal texel boundaries.
    int first = mirror ? 127 * 16 - 16 / scale : 0;
    quad(scale, 0, 0, &tex, magnify ? 14 : first, magnify ? 1 : (mirror ? -127 : 127) * 16, 127, 0x80);
    for (int x = 0; x < 127 * scale; x++) {
        uint32_t actual = pixels[(4 * scale + x % scale) * GX_W + x / scale];
        unsigned want = magnify ? 0 : (mirror ? 126 - x / scale : x / scale) & 63;
        if (actual != (0x1f000000 | want)) {
            fprintf(stderr, "%dx mirror=%d magnify=%d at %d: got %#x, expected stripe %u\n",
                    scale, mirror, magnify, x, actual, want);
            failures++;
            break;
        }
    }
}

/* Textures shrunk or grown (quarters: texels per 4 DS pixels) and in perspective: the texel under each pixel is the
 * interpolated position rounded down, as melonDS's software renderer has it. Moving the samples to the pixels' centres
 * would be right for 1:1 text and wrong here. */
static void shrunk(int scale, int quarters, int mirror, unsigned w1, double most) {
    static uint32_t colors[1024 * 8];
    for (int i = 0; i < 1024 * 8; i++) colors[i] = 0x1f000000 | (i & 63) | ((i >> 6) & 15) << 8;
    gx_texture tex = {.texels = colors, .width = 1024, .height = 8, .format = 7};
    long bad = 0, all = 0;
    for (int width = 8; width <= 248; width += 5) {
        const int n = width * scale, d = width * quarters * 4, s0 = mirror ? d : 0;
        quad(scale, 0, 0, &tex, s0, mirror ? -d : d, width, w1);
        for (int x = 1; x < n - 1; x++) {
            double f = x * 128.0 / (x * 128.0 + (n - x) * (double)w1);
            int want = (int)(s0 + (mirror ? -d : d) * f + 1e-6) >> 4;
            uint32_t c = pixels[(4 * scale + x % scale) * GX_W + x / scale];
            bad += (int)((c & 63) | ((c >> 8) & 15) << 6) != want;
            all++;
        }
    }
    if (bad > all * most) {
        fprintf(stderr, "%dx %d/4 texels a pixel, mirror=%d w1=%#x: %.1f%% wrong\n", scale, quarters, mirror, w1,
                100.0 * bad / all);
        failures++;
    }
}

int main(void) {
    gx_init();
    const int deltas[] = {255, 256, 511, 512, 513};
    for (int scale = 1; scale <= 4; scale++)
        for (int w = 0; w <= 1; w++)
            for (int sign = -1; sign <= 1; sign += 2)
                for (int i = 0; i < 5; i++) {
                    quad(scale, w, sign * deltas[i], NULL, 0, 0, 127, 0x80);
                    int expected = w ? i == 0 : i < 4;
                    if ((pixels[4 * scale * GX_W + 8] != 0) != expected) {
                        fprintf(stderr, "%dx %c delta %d expected pass=%d\n", scale, w ? 'W' : 'Z',
                                sign * deltas[i], expected);
                        failures++;
                    }
                }
    for (int scale = 1; scale <= 4; scale++) {
        stripes(scale, 0, 0);
        stripes(scale, 1, 0);
        stripes(scale, 0, 1);
        static const int quarters[] = {2, 4, 6, 8, 16};
        for (int i = 0; i < 5; i++) shrunk(scale, quarters[i], 0, 0x80, 0);
        for (int i = 1; i < 4; i++) shrunk(scale, quarters[i], 1, 0x80, 0.001);   /* (a rounding here and there) */
        for (int i = 1; i < 4; i += 2) shrunk(scale, quarters[i], 0, 0x200, 0.02);   /* (its reciprocals are estimates) */
        shrunk(scale, 4, 1, 0x200, 0.02);
    }
    return failures != 0;
}
