/* The in-game Microphone page's words for mic.threshold (BananaLinux #441): BananaOS's Settings > Mic sensitivity has
 * High 0.02, Medium 0.05, Low 0.15, and since #441 Lower 0.5 and Blow only 1.5 (the mic is multiplied by 10, and on an
 * RG DS button clicks got through at Low). The page named everything from 0.1 up "low", and its meter's red line, on a
 * scale that ends at 0.4, sat at the far end for the two new steps. A value typed by hand gets the nearest name. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "menu.h"
#include "ra.h"

/* ra.c, as stubs (menu.c links against it) */
int ra_progress(unsigned *unlocked, unsigned *total) { *unlocked = *total = 0; return 0; }
int ra_recent(ra_recent_t *out, int max) { (void)out; (void)max; return 0; }
int ra_popup_take(char *l1, int n1, char *l2, int n2, char *badge, int nb, uint32_t *accent, int *ms) {
    (void)l1; (void)n1; (void)l2; (void)n2; (void)badge; (void)nb; (void)accent; (void)ms; return 0;
}

static int fails;
static void name(float th, const char *want) {
    const char *got = bmenu_mic_sensitivity(th);
    int ok = got && !strcmp(got, want);
    printf("%s %.3f is \"%s\" (want \"%s\")\n", ok ? "PASS" : "FAIL", th, got ? got : "(null)", want);
    if (!ok) fails++;
}
static void top(float line, float lo, float hi, const char *what) {
    float t = bmenu_mic_meter_top(line);
    int ok = t >= lo && t <= hi;
    printf("%s the meter for a line at %.3f ends at %.3f: %s\n", ok ? "PASS" : "FAIL", line, t, what);
    if (!ok) fails++;
}

int main(void) {
    name(0.02f, "high");
    name(0.05f, "medium");
    name(0.15f, "low");
    name(0.5f, "lower");
    name(1.5f, "blow only");
    /* by hand: the nearest step's name */
    name(0.03f, "high");
    name(0.3f, "lower");
    name(5.0f, "blow only");
    /* Settings' three steps keep the meter they had; the new ones' line lands inside it, not at its end */
    top(0.02f, 0.4f, 0.4f, "as before");
    top(0.15f, 0.4f, 0.4f, "as before");
    top(0.5f, 0.55f, 2.0f, "Lower's line inside");
    top(1.5f, 1.6f, 6.0f, "Blow only's line inside");
    top(5.0f, 5.1f, 20.0f, "a hand-typed 5's line inside");
    printf("%s\n", fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
