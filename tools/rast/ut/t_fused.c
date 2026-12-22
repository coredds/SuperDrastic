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

static void stripes(int scale, int mirror) {
    uint32_t span[11][44] = {0}, colors[128], recip[382] = {0};
    static uint8_t ctx[0x24020] __attribute__((aligned(64)));
    const int width = 127 * scale;
    for (int i = 0; i < 128; i++) colors[i] = 0x1f000000 | (i & 63);
    memset(ctx, 0, sizeof ctx);
    memset(ctx + CTX_ATTR, 0xff, width * 4);
    poly_t p = {.ctx = ctx, .attr_off = CTX_ATTR, .id_off = CTX_IDBUF, .sps = 0xb0,
                .lstride = 0x800, .id_stride = 0x200, .recip = recip, .recip_u = recip,
                .A = 31, .flags = 0x36, .texels32 = colors, .tw = 128, .th = 1, .ms = CLAMP, .mt = CLAMP};
    recip[width] = (0x7fffffffu + width) / width;
    span[0][0] = 0x1000;
    span[4][0] = mirror ? 127 * 16 - 16 / scale : 0;
    span[5][0] = (uint16_t)((mirror ? -127 : 127) * 16);
    span[6][0] = 0x1ff01ff;
    span[8][0] = 0x1ff0000;
    span[9][0] = width;
    uint8_t *s = (uint8_t *)span;
    centre_texcoords(s, p.sps, 1, p.flags);
    line_px(&p, s, s, 0, NULL);
    for (int x = 0; x < width; x++) {
        unsigned want = (mirror ? 126 - x / scale : x / scale) & 63;
        if (((uint32_t *)ctx)[x] != (0x1f000000 | want)) {
            fprintf(stderr, "%dx mirror=%d at %d expected stripe %u\n", scale, mirror, x, want);
            failures++;
            break;
        }
    }
}

/* shrunk textures: the interpolated position rounded down, not the texel at the pixel's centre */
static void shrunk(int scale, int quarters, int mirror) {
    static uint8_t ctx[0x24020] __attribute__((aligned(64)));
    static uint32_t colors[1024], recip[600];
    for (int i = 0; i < 1024; i++) colors[i] = 0x1f000000 | (i & 63) | ((i >> 6) & 15) << 8;
    long bad = 0, all = 0;
    for (int width = 8; width <= 160; width += 5) {
        const int n = width * scale, d = width * quarters * 4, s0 = mirror ? d : 0;
        uint32_t span[11][44] = {0};
        memset(ctx + CTX_ATTR, 0xff, n * 4);
        recip[n] = (0x7fffffffu + n) / n;
        poly_t p = {.ctx = ctx, .attr_off = CTX_ATTR, .id_off = CTX_IDBUF, .sps = 0xb0,
                    .lstride = 0x800, .id_stride = 0x200, .recip = recip, .recip_u = recip,
                    .A = 31, .flags = 0x36, .texels32 = colors, .tw = 1024, .th = 1, .ms = CLAMP, .mt = CLAMP};
        span[0][0] = 0x1000; span[4][0] = s0; span[5][0] = (uint16_t)(mirror ? -d : d);
        span[6][0] = 0x1ff01ff; span[8][0] = 0x1ff0000; span[9][0] = n;
        uint8_t *s = (uint8_t *)span;
        centre_texcoords(s, p.sps, 1, p.flags);
        line_px(&p, s, s, 0, NULL);
        for (int x = 1; x < n - 1; x++) {
            uint32_t c = ((uint32_t *)ctx)[x];
            int want = (s0 * n + (mirror ? -d : d) * x) / n >> 4, got = (c & 63) | ((c >> 8) & 15) << 6;
            bad += got != want;
            all++;
        }
    }
    if (bad * 1000 > all * mirror) {   /* mirrored: a rounding here and there */
        fprintf(stderr, "%dx %d/4 texels a pixel, mirror=%d: %ld of %ld wrong\n", scale, quarters, mirror, bad, all);
        failures++;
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
    uint32_t spans[11][44] = {0};
    spans[5][0] = 0x80000010;  /* empty line */
    spans[5][1] = 0x00100001;  /* magnified: less than one subtexel of correction */
    spans[9][1] = 128;
    centre_texcoords((uint8_t *)spans, 0xb0, 2, 2);
    if (spans[4][0] || spans[4][1]) failures++;   /* no 0x20: in perspective, left as it is */
    spans[9][0] = 2;
    centre_texcoords((uint8_t *)spans, 0xb0, 1, 0);
    if (spans[4][0]) failures++;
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
    for (int scale = 2; scale <= 3; scale++) {
        stripes(scale, 0);
        stripes(scale, 1);
        static const int quarters[] = {2, 4, 6, 8, 12};
        for (int i = 0; i < 5; i++) shrunk(scale, quarters[i], 0);
        for (int i = 1; i < 4; i++) shrunk(scale, quarters[i], 1);
    }
    return failures != 0;
}
