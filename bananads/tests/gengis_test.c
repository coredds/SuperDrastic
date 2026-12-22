/* Draw a synthetic quad through the real walker, kernels and resolve. No ROM required. */
#include "gx.h"
#include <stdio.h>
#include <string.h>

static unsigned failures;
static uint32_t pixels[GX_W * GX_BL * 16] __attribute__((aligned(64)));

static void quad(unsigned scale, int w, int delta) {
    gx_poly p = {.count = 4, .flags = GXF_FLAT | GXF_CONSTDEPTH | GXF_AFFINE | (w ? GXF_WBUFFER : 0),
                 .ybot = 8 * scale};
    uint32_t yr = p.ybot << 16, attr = (31u << 16) | (1u << 14);
    uint32_t a8 = p.count | p.flags << 8 | (uint32_t)p.ybot << 23;
    memcpy(p.rec + 4, &attr, 4);
    memcpy(p.rec + 8, &a8, 4);
    for (int k = 0; k < 4; k++) {
        uint16_t vertex[8] = {0, 0x80, k >= 2 ? 32 * scale : 0, k == 1 || k == 2 ? p.ybot : 0,
                              0x4000, 0x7fff, 0, 0};
        memcpy(p.vtx[k], vertex, sizeof vertex);
    }
    static unsigned gen;
    gx_frame f = {.clear_attr = 0x800000 + delta, .polys = &p, .yr = &yr, .npolys = 1, .gen = ++gen};
    gx_begin_frame(&f);
    void (*render[])(const gx_frame *, unsigned, uint32_t *) =
        {gx_render_bin, gx2_render_bin, gx3_render_bin, gx4_render_bin};
    render[scale - 1](&f, 0, pixels);
}

int main(void) {
    gx_init();
    const int deltas[] = {255, 256, 511, 512, 513};
    for (int scale = 1; scale <= 4; scale++)
        for (int w = 0; w <= 1; w++)
            for (int sign = -1; sign <= 1; sign += 2)
                for (int i = 0; i < 5; i++) {
                    quad(scale, w, sign * deltas[i]);
                    int expected = w ? i == 0 : i < 4;
                    if ((pixels[4 * scale * GX_W + 8] != 0) != expected) {
                        fprintf(stderr, "%dx %c delta %d expected pass=%d\n", scale, w ? 'W' : 'Z',
                                sign * deltas[i], expected);
                        failures++;
                    }
                }
    return failures != 0;
}
