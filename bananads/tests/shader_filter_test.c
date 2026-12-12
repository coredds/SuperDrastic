/* The shaders made for whole DS pixels are sampled with GL_NEAREST (BananaLinux #114, #315): ROCKNIX's built-in
 * lcd1x-nds-color and lcd3x (read out of libdrastouch.so) and BananaOS's files of the same looks (lcd1x, lcd1x-nds,
 * nds-color, DraStic's lcd1x) carry no "dsflip-filter: nearest" line, and with GL_LINEAR their LCD grid lies over a
 * blurred picture. The ones that do their own smoothing (sharp-bilinear, quilez, zfast-lcd) keep GL_LINEAR. */
#include <stdarg.h>
#include <stdio.h>

int shader_builtin_nearest(const char *name);
void dsflip_log(const char *fmt, ...) { va_list a; va_start(a, fmt); vfprintf(stderr, fmt, a); va_end(a); }

int main(void) {
    static const struct { const char *name; int nearest; } want[] = {
        { "lcd1x-nds-color", 1 }, { "lcd3x", 1 }, { "lcd1x", 1 }, { "lcd1x-nds", 1 }, { "nds-color", 1 },
        { "drastic-lcd1x", 1 }, { "drastic-lcd1x-nds-color", 1 },
        { "sharp-bilinear", 0 }, { "quilez", 0 }, { "zfast-lcd", 0 }, { "sharp-shimmerless", 0 }, { "scanlines", 0 },
        { "ds-grid", 0 }, { "", 0 },
    };
    int fail = 0;
    for (size_t i = 0; i < sizeof want / sizeof want[0]; i++) {
        int got = shader_builtin_nearest(want[i].name);
        if (got != want[i].nearest) {
            printf("FAIL %s: %s, want %s\n", want[i].name, got ? "nearest" : "linear", want[i].nearest ? "nearest" : "linear");
            fail = 1;
        }
    }
    if (!fail) printf("ok: %zu shader names, each with its filter\n", sizeof want / sizeof want[0]);
    return fail;
}
