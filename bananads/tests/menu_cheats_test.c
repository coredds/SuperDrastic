/* The Cheats page says which file its codes came from (BananaLinux #301: an Undub ROM got the USA's file and nothing
 * on screen told). Runs src/menu.c with a made-up bmenu_host holding nine cheats: opens Quick settings, goes down to
 * Cheats, opens it, and keeps the bottom panel; once with a cheat file, once without one. The page with a file draws
 * more than the one without, below the list, and asks for the file's name. Writes both pages as PPM pictures in the
 * test's folder (printed) to look at. Needs a TTF font as menu_sounds_test.c; exits 77 (skipped) without one. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "menu.h"
#include "ra.h"

/* ra.c, as stubs */
int ra_progress(unsigned *unlocked, unsigned *total) { *unlocked = *total = 0; return 0; }
int ra_recent(ra_recent_t *out, int max) { (void)out; (void)max; return 0; }
int ra_popup_take(char *l1, int n1, char *l2, int n2, char *badge, int nb, uint32_t *accent, int *ms) {
    (void)l1; (void)n1; (void)l2; (void)n2; (void)badge; (void)nb; (void)accent; (void)ms; return 0;
}

enum { W = 640, H_ = 480 };
static uint32_t panel[2][W * H_], kept[W * H_];
static int ev_i, asked;
static const char *src;
static int h_canvas(void *c, int i, uint32_t **px, int *pitch, int *w, int *h) {
    (void)c; *px = panel[i]; *pitch = W * 4; *w = W; *h = H_; return 0;
}
static void h_show(void *c, int i, int k) { (void)c; (void)i; (void)k; }
static int h_grab_top(void *c, uint32_t *dst, int pitch, int w, int h) { (void)c; (void)dst; (void)pitch; (void)w; (void)h; return 0; }
/* each press on a poll of its own, a poll with nothing between them (the menu draws then): down three times to
 * Cheats (Volume, Brightness, Microphone, Cheats), A to open it; the page kept once it is drawn, then START closes */
static int h_poll(void *c, bmenu_ev *e) {
    (void)c;
    static const int seq[][2] = { { BM_DOWN, 1 }, { BM_DOWN, 0 }, { BM_DOWN, 1 }, { BM_DOWN, 0 }, { BM_DOWN, 1 },
        { BM_DOWN, 0 }, { BM_A, 1 }, { BM_A, 0 }, { -1, 0 }, { BM_START, 1 }, { BM_START, 0 } };
    const int n = (int)(sizeof seq / sizeof seq[0]);
    int k = ev_i++;
    if (k == 0 || k % 2) return 0;   /* (the first: the press that opened it) */
    k = k / 2 - 1;
    if (k >= n) return 0;
    if (seq[k][0] < 0) { memcpy(kept, panel[1], sizeof kept); return 0; }
    memset(e, 0, sizeof *e); e->kind = BM_EV_KEY; e->key = seq[k][0]; e->down = seq[k][1];
    return 1;
}
static int h_save(void *c, int slot) { (void)c; (void)slot; return 1; }
static void h_state_file(void *c, int slot, char *out, int n) { (void)c; snprintf(out, (size_t)n, "slot%d.mst", slot); }
static void h_quit(void *c) { (void)c; }
static void h_log(void *c, const char *line) { (void)c; if (getenv("TEST_VERBOSE")) fputs(line, stderr); }
static int h_cheat_count(void *c) { (void)c; return 9; }   /* (more than the page's 7 rows: the least room left) */
static const char *h_cheat_name(void *c, int i) {
    static const char *const n[] = { "Infinite health", "Max money", "All items", "Moon jump", "No random battles",
        "Walk through walls", "Max level", "All stages", "Infinite time" };
    (void)c; return n[i];
}
static int h_cheat_get(void *c, int i) { (void)c; return i == 0; }
static void h_cheat_set(void *c, int i, int on) { (void)c; (void)i; (void)on; }
static const char *h_cheat_source(void *c) { (void)c; asked++; return src; }

static void die(const char *m) { perror(m); exit(2); }
static void ppm(const char *path, const uint32_t *px) {
    FILE *f = fopen(path, "wb"); if (!f) die(path);
    fprintf(f, "P6\n%d %d\n255\n", W, H_);
    for (int i = 0; i < W * H_; i++) { unsigned char p[3] = { px[i] >> 16, px[i] >> 8, px[i] }; fwrite(p, 1, 3, f); }
    fclose(f);
}
static int page(const char *source, uint32_t *out) {
    src = source; ev_i = 0; asked = 0; memset(kept, 0, sizeof kept);
    if (!bmenu_run(3)) return 0;
    memcpy(out, kept, sizeof kept);
    return 1;
}

int main(void) {
    if (!getenv("BANANADS_MENU_FONT")) {
        const char *const fonts[] = { "/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
            "/usr/share/fonts/dejavu/DejaVuSans.ttf" };
        for (int i = 0; i < 3; i++) if (!access(fonts[i], R_OK)) { setenv("BANANADS_MENU_FONT", fonts[i], 1); break; }
        if (!getenv("BANANADS_MENU_FONT")) { puts("SKIP: no TTF font (set BANANADS_MENU_FONT)"); return 77; }
    }
    char dir[] = "/tmp/bananads-menu-cheats-XXXXXX";
    if (!mkdtemp(dir)) die("mkdtemp");
    if (chdir(dir)) die("chdir");
    char p[300];
    snprintf(p, sizeof p, "%s/settings.conf", dir); setenv("BANANA_SETTINGS", p, 1);
    setenv("BANANA_LANGUAGE", "en", 1);
    setenv("BANANADS_MENU_SOUNDS", dir, 1);

    bmenu_host h; memset(&h, 0, sizeof h);
    h.rom = "test.nds"; h.canvas = h_canvas; h.show = h_show; h.grab_top = h_grab_top; h.poll = h_poll;
    h.save = h_save; h.load = h_save; h.state_file = h_state_file; h.quit = h_quit; h.log = h_log;
    h.cheat_count = h_cheat_count; h.cheat_name = h_cheat_name; h.cheat_get = h_cheat_get; h.cheat_set = h_cheat_set;
    h.cheat_source = h_cheat_source;
    bmenu_init(&h);

    static uint32_t with[W * H_], without[W * H_];
    int fails = 0;
    if (!page("Game (Japan).cht", with) || !page("", without)) { puts("FAIL the menu didn't open"); return 1; }
    ppm("with.ppm", with); ppm("without.ppm", without);
    int first = -1, last = -1;   /* the rows where the two pages differ */
    for (int y = 0; y < H_; y++)
        for (int x = 0; x < W; x++)
            if (with[y * W + x] != without[y * W + x]) { if (first < 0) first = y; last = y; break; }
    page("Game (Japan).cht", with);
    int ok = asked > 0;
    printf("%s the page asks for the cheat file's name\n", ok ? "PASS" : "FAIL"); fails += !ok;
    /* the list's 7 rows on screen end near y 355; the footer starts at 424 */
    ok = first >= 355 && last < 424;
    printf("%s the file's name drawn below the list, above the footer (rows %d-%d differ)\n", ok ? "PASS" : "FAIL", first, last);
    fails += !ok;
    printf("pictures: %s/with.ppm, %s/without.ppm\n%s\n", dir, dir, fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
