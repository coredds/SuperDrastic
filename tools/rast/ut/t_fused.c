/* Standalone AArch64 tests for the pixel pipeline, without a DraStic installation. */
#include <stdio.h>
#include "fused.c"

static int failures;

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
    return failures != 0;
}
