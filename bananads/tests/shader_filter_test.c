/* The shaders made for whole DS pixels are sampled with GL_NEAREST (BananaLinux #114, #315): ROCKNIX's built-in
 * lcd1x-nds-color and lcd3x (read out of libdrastouch.so) and BananaOS's files of the same looks (lcd1x, lcd1x-nds,
 * nds-color, DraStic's lcd1x) carry no "dsflip-filter: nearest" line, and with GL_LINEAR their LCD grid lies over a
 * blurred picture. Only at a whole-number scale, though: the RG DS draws 512x384 frames on 640x480 (1.25x), where
 * nearest doubles every fourth column and row and shimmers as the picture scrolls, so there they keep GL_LINEAR.
 * A file's own "dsflip-filter: nearest" or "dsflip-filter: linear" line wins at any scale. The ones that do their own
 * smoothing (sharp-bilinear, quilez, zfast-lcd) keep GL_LINEAR. */
#include <stdarg.h>
#include <stdio.h>

int shader_builtin_nearest(const char *name);
int shader_filter_marker(const char *src);
int shader_use_nearest(const char *name, int marker, int sw, int sh, int dw, int dh);
void dsflip_log(const char *fmt, ...) { va_list a; va_start(a, fmt); vfprintf(stderr, fmt, a); va_end(a); }

static int fail, checks;
static void expect(const char *what, int got, int want) {
    checks++;
    if (got != want) { printf("FAIL %s: %d, want %d\n", what, got, want); fail = 1; }
}

int main(void) {
    static const struct { const char *name; int nearest; } names[] = {
        { "lcd1x-nds-color", 1 }, { "lcd3x", 1 }, { "lcd1x", 1 }, { "lcd1x-nds", 1 }, { "nds-color", 1 },
        { "drastic-lcd1x", 1 }, { "drastic-lcd1x-nds-color", 1 },
        { "sharp-bilinear", 0 }, { "quilez", 0 }, { "zfast-lcd", 0 }, { "sharp-shimmerless", 0 }, { "scanlines", 0 },
        { "ds-grid", 0 }, { "", 0 },
    };
    /* frame size -> panel size: the RG DS Plus (whole numbers) and the RG DS (fractions) */
    static const struct { int sw, sh, dw, dh, whole; const char *what; } sizes[] = {
        { 512, 384, 1024, 768, 1, "2x (Plus, 2x frames)" }, { 256, 192, 1024, 768, 1, "4x (Plus, 1x frames)" },
        { 768, 576, 768, 576, 1, "1x" },
        { 512, 384, 640, 480, 0, "1.25x (RG DS, 2x frames)" }, { 256, 192, 640, 480, 0, "2.5x (RG DS, 1x frames)" },
        { 512, 384, 1024, 480, 0, "2x by 1.25x" }, { 768, 576, 1024, 768, 0, "1.33x" }, { 0, 0, 640, 480, 0, "no frame" },
    };
    char what[160];
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        snprintf(what, sizeof what, "shader_builtin_nearest(\"%s\")", names[i].name);
        expect(what, shader_builtin_nearest(names[i].name), names[i].nearest);
        for (size_t k = 0; k < sizeof sizes / sizeof sizes[0]; k++) {
            const int sw = sizes[k].sw, sh = sizes[k].sh, dw = sizes[k].dw, dh = sizes[k].dh;
            snprintf(what, sizeof what, "\"%s\", no line, %s", names[i].name, sizes[k].what);
            expect(what, shader_use_nearest(names[i].name, 0, sw, sh, dw, dh), names[i].nearest && sizes[k].whole);
            /* a file's own line wins over the name and the scale: BananaDS's shaders that say nearest, and a card
             * shader of the user's that has a built-in's name and says linear */
            snprintf(what, sizeof what, "\"%s\", says nearest, %s", names[i].name, sizes[k].what);
            expect(what, shader_use_nearest(names[i].name, 1, sw, sh, dw, dh), 1);
            snprintf(what, sizeof what, "\"%s\", says linear, %s", names[i].name, sizes[k].what);
            expect(what, shader_use_nearest(names[i].name, -1, sw, sh, dw, dh), 0);
        }
    }
    expect("marker: nearest", shader_filter_marker("void main() {}\n// dsflip-filter: nearest\n"), 1);
    expect("marker: linear", shader_filter_marker("// dsflip-filter: linear\nvoid main() {}\n"), -1);
    expect("marker: none", shader_filter_marker("// lcd3x\nvoid main() {}\n"), 0);
    if (!fail) printf("ok: %d checks (names, scales, a file's own filter line)\n", checks);
    return fail;
}
