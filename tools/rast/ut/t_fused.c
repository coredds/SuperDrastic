/* Standalone AArch64 tests for the pixel pipeline, without a DraStic installation. */
#include <stdio.h>
#include "fused.c"

static int failures;
/* Normally supplied by the DraStic hooks in rast.c. */
int rast_stats;
unsigned long st_written;

static void depth(int backend, int w, int delta, int expected) {
    static uint8_t ctx[0x24020] __attribute__((aligned(64)));
    uint32_t span[11][44] = {0}, recip[17] = {0};
    uint32_t *color = (uint32_t *)ctx, *attr = (uint32_t *)(ctx + CTX_ATTR);
    poly_t p = {.ctx = ctx, .attr_off = CTX_ATTR, .id_off = CTX_IDBUF, .sps = 0xb0,
                .lstride = 0x800, .id_stride = 0x200, .recip = recip, .recip_u = recip,
                .K = 0x800000, .attr = 1u << 14, .A = 31, .flags = 0x34u | (w ? 8 : 0)};
    span[0][0] = 0x1000;
    span[9][0] = 16;
    for (int i = 0; i < 16; i++) { color[i] = 0; attr[i] = p.K + delta; }
    uint8_t *s = (uint8_t *)span;
    if (!backend) line_px(&p, s, s, 0, NULL);
    else (backend == 1 ? neon_batch_for(&p) : asm_batch_for(&p))(&p, s, 1, 0, NULL);
    for (int i = 0; i < 16; i++) {
        if ((color[i] != 0) != expected) {
            fprintf(stderr, "backend %d %c delta %d pixel %d: expected pass=%d\n",
                    backend, w ? 'W' : 'Z', delta, i, expected);
            failures++;
            break;
        }
    }
}

static void palette(unsigned format, unsigned highest, unsigned entries) {
    uint8_t tex[0x50] = { [0x49] = format };
    uint8_t indices[19] = { [18] = highest };  /* maximum is in the scalar tail */
    uint32_t colors[256] = {0};  /* trailing transparent entries are outside this palette */
    for (unsigned i = 0; i < entries; i++) colors[i] = 31u << 24;
    colors[entries - 1] = 7u << 24;
    poly_t p = {.tex = tex, .idx8 = indices, .pal = colors, .paletted = 1, .tw = 19, .th = 1};
    unsigned alpha = tex_min_alpha_scan(&p);
    if (alpha != 7) {
        fprintf(stderr, "format %u, %u colors: minimum alpha %u, expected 7\n", format, entries, alpha);
        failures++;
    }
}

int main(void) {
    palette(8, 0, 1);
    palette(8, 58, 59);
    palette(8, 255, 256);
    palette(2, 1, 4);
    palette(3, 1, 16);
    const int deltas[] = {255, 256, 511, 512, 513};
    for (int b = 0; b < 3; b++)
        for (int sign = -1; sign <= 1; sign += 2)
            for (int i = 0; i < 5; i++) {
                depth(b, 0, sign * deltas[i], i < 4);
                depth(b, 1, sign * deltas[i], i == 0);
            }
    return failures != 0;
}
