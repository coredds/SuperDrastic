/* menu_delete_test.c (BananaLinux #281): the in-game menu's Save and Load pages delete a save state. X on a used slot
 * asks "Delete slot N?"; A deletes the state and its .pic, B keeps them; X on an empty slot does nothing. Deleting the
 * slot this session last loaded leaves the undo slot (9) and "Undo last load" as they were, and the page opens on the
 * newest slot left, not on the deleted one.
 * Builds src/menu.c into the test (its slots and pages are static) and drives bmenu_run with a made-up bmenu_host whose
 * states are files in a temp folder. Needs a TTF font ($BANANADS_MENU_FONT, else DejaVuSans in one of the usual places);
 * exits 77 (skipped) without one. */
#include "menu.c"
#include <utime.h>

/* ra.c, as stubs */
int ra_progress(unsigned *unlocked, unsigned *total) { *unlocked = *total = 0; return 0; }
int ra_recent(ra_recent_t *out, int max) { (void)out; (void)max; return 0; }
int ra_popup_take(char *l1, int n1, char *l2, int n2, char *badge, int nb, uint32_t *accent, int *ms) {
    (void)l1; (void)n1; (void)l2; (void)n2; (void)badge; (void)nb; (void)accent; (void)ms; return 0;
}

static char dir[] = "/tmp/bananads-menu-delete-XXXXXX";
static uint32_t panel[2][640 * 480];
static int h_canvas(void *c, int i, uint32_t **px, int *pitch, int *w, int *h) {
    (void)c; *px = panel[i]; *pitch = 640 * 4; *w = 640; *h = 480; return 0;
}
static void h_show(void *c, int i, int k) { (void)c; (void)i; (void)k; }
static int h_grab_top(void *c, uint32_t *dst, int pitch, int w, int h) { (void)c; (void)dst; (void)pitch; (void)w; (void)h; return 0; }
static void h_state_file(void *c, int slot, char *out, int n) { (void)c; snprintf(out, (size_t)n, "%s/game.%d.mst", dir, slot); }
static void h_quit(void *c) { (void)c; }
static void h_log(void *c, const char *line) { (void)c; if (getenv("TEST_VERBOSE")) fputs(line, stderr); }

static void die(const char *m) { perror(m); exit(2); }
static void spath(int slot, int pic, char *out, size_t n) { snprintf(out, n, "%s/game.%d.mst%s", dir, slot, pic ? ".pic" : ""); }
static int exists(int slot, int pic) { char p[400]; spath(slot, pic, p, sizeof p); return !access(p, F_OK); }
/* a state and its picture, written t seconds after an hour ago (the newest slot: the latest t) */
static void put_state(int slot, int t) {
    for (int pic = 0; pic < 2; pic++) {
        char p[400]; spath(slot, pic, p, sizeof p);
        FILE *f = fopen(p, "wb"); if (!f) die(p);
        static uint32_t px[256 * 384];
        if (pic) fwrite(px, 4, 256 * 384, f); else fputs("state", f);
        fclose(f);
        time_t when = time(0) - 3600 + t;
        struct utimbuf u = { when, when }; utime(p, &u);
    }
}
static int last_load;
static int h_save(void *c, int slot) { (void)c; put_state(slot, 3000); return 0; }
static int h_load(void *c, int slot) { (void)c; last_load = slot; return exists(slot, 0) ? 0 : 1; }

/* a run's input: keys (pressed and let go) and taps on one of the menu's buttons, as it last drew them */
enum { T_KEY, T_DEL, T_DLG_A, T_DLG_B };
typedef struct { int tap, key; } op;
static const op *script; static int nops, step, gap, half;
static int seen[32];                 /* the page before each op: what the one before it did */
static int h_poll(void *c, bmenu_ev *e) {
    (void)c;
    if (gap) { gap--; return 0; }    /* one event per pass of the menu's loop, so it redraws (and moves its buttons) between */
    if (step >= nops) return 0;
    memset(e, 0, sizeof *e);
    const op *o = &script[step];
    if (!half) seen[step] = scr;
    if (o->tap == T_KEY) {
        e->kind = BM_EV_KEY; e->key = o->key; e->down = !half;
        if (half) step++;
        half = !half;
    } else {
        rect r = o->tap == T_DEL ? R_DEL : o->tap == T_DLG_A ? R_DLG_A : R_DLG_B;
        e->kind = BM_EV_TOUCH; e->x = (r.x0 + r.x1) / 2; e->y = (r.y0 + r.y1) / 2;
        step++;
    }
    gap = 1;
    return 1;
}
static int run(int start, const op *ops, int n) {
    /* nothing at first: the menu drains the press that opened it, then draws its first page */
    script = ops; nops = n; step = half = 0; gap = 2;
    memset(seen, -1, sizeof seen);
    return bmenu_run(start);
}
#define RUN(start, ...) do { static const op o_[] = { __VA_ARGS__ }; \
    if (!run(start, o_, (int)(sizeof o_ / sizeof o_[0]))) { puts("FAIL the menu didn't open"); return 1; } } while (0)
#define K(k) { T_KEY, k }

static int fails;
static void check(int ok, const char *what) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); if (!ok) fails++; }

int main(void) {
    if (!getenv("BANANADS_MENU_FONT")) {
        const char *const fonts[] = { "/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
            "/usr/share/fonts/dejavu/DejaVuSans.ttf" };
        for (int i = 0; i < 3; i++) if (!access(fonts[i], R_OK)) { setenv("BANANADS_MENU_FONT", fonts[i], 1); break; }
        if (!getenv("BANANADS_MENU_FONT")) { puts("SKIP: no TTF font (set BANANADS_MENU_FONT)"); return 77; }
    }
    if (!mkdtemp(dir)) die("mkdtemp");
    char p[400]; snprintf(p, sizeof p, "%s/settings.conf", dir); setenv("BANANA_SETTINGS", p, 1);
    setenv("BANANA_LANGUAGE", "en", 1);
    setenv("BANANA_LANG_DIR", "/nonexistent", 1);

    bmenu_host h; memset(&h, 0, sizeof h);
    h.rom = "game.nds"; h.canvas = h_canvas; h.show = h_show; h.grab_top = h_grab_top; h.poll = h_poll;
    h.save = h_save; h.load = h_load; h.state_file = h_state_file; h.quit = h_quit; h.log = h_log;
    bmenu_init(&h);

    put_state(2, 100); put_state(5, 200);   /* slot 5 the newest: the Load page opens on it */

    /* X on slot 5, then B: the question, then nothing deleted */
    RUN(2, K(BM_X), K(BM_B), K(BM_START));
    check(seen[1] == SC_DELETE, "X on a used slot asks first");
    check(seen[2] == SC_LOAD, "B keeps it: back on the Load page");
    check(exists(5, 0) && exists(5, 1) && exists(2, 0) && exists(2, 1), "B deletes nothing");

    /* X on slot 5, then A: slot 5 and its picture gone, slot 2 as it was */
    RUN(2, K(BM_X), K(BM_A), K(BM_START));
    check(seen[2] == SC_LOAD, "A deletes it: back on the Load page");
    check(!exists(5, 0) && !exists(5, 1), "A deletes the state and its .pic");
    check(exists(2, 0) && exists(2, 1), "the other slot stays");
    check(!SL[4].used && SL[1].used, "the page shows slot 5 empty, slot 2 used");
    check(newest_slot() == 1, "the newest slot is now slot 2");

    /* X on an empty slot (slot 3: right of slot 2, where the page opens now): nothing asked, nothing deleted */
    RUN(2, K(BM_RIGHT), K(BM_X), K(BM_START));
    check(seen[1] == SC_LOAD && sel_slot == 2 && seen[2] == SC_LOAD, "X on an empty Load slot does nothing");
    RUN(1, K(BM_RIGHT), K(BM_X), K(BM_START));
    check(seen[1] == SC_SAVE && sel_slot == 2 && seen[2] == SC_SAVE, "X on an empty Save slot does nothing");
    check(exists(2, 0) && exists(2, 1), "slot 2 still there");

    /* deleting the slot this session last loaded (Review Focus 2): load slot 5, which keeps the game in slot 9 first;
     * then delete slot 5 and undo the load */
    put_state(5, 200);
    RUN(2, K(BM_A));
    check(last_load == 5 && last_slot == 4 && undo_ok && exists(9, 0), "loading slot 5 keeps the game in slot 9");
    last_load = 0;
    RUN(2, K(BM_X), K(BM_A), K(BM_Y));
    check(seen[1] == SC_DELETE && seen[2] == SC_LOAD, "the page opens on the last loaded slot, and X deletes it");
    check(!exists(5, 0) && !exists(5, 1), "slot 5 deleted");
    check(last_slot != 4, "the deleted slot is no longer the last one");
    check(last_load == 9 && exists(9, 0), "Y after it still undoes the load from slot 9");
    RUN(2, K(BM_START));
    check(sel_slot == 1, "the Load page then opens on the newest slot left (2), not the deleted one");

    /* the Save page, by touch: the footer's X pill, then the question's buttons */
    RUN(1, { T_DEL, 0 }, { T_DLG_B, 0 }, { T_DEL, 0 }, { T_DLG_A, 0 }, K(BM_START));
    check(seen[1] == SC_DELETE && seen[2] == SC_SAVE && seen[3] == SC_DELETE, "the X pill asks, its Keep button keeps");
    check(seen[4] == SC_SAVE && !exists(2, 0) && !exists(2, 1), "its Delete button deletes slot 2 from the Save page");
    check(newest_slot() < 0, "no saves left");
    check(exists(9, 0), "slot 9 (the undo slot) is never deleted");

    printf("%s\n", fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
