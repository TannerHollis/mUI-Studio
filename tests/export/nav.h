/* What the navigation test must report. nav_run.h drives two screens, each with a binding, and the runtime
 * (twin_nav.c) and the exported C code (harness.c) must both report this text.
 *
 * A: the binding gives the slider's value * 2 (20), and follows the slider (40).
 * B: its own binding gives value + 1 (6), and follows its slider (8).
 * Back to A: the screen starts clean, so the slider is at 10 again and the binding is new (20), and it follows
 * the slider (60). The log must not say that a binding was dropped. */
#define NAV_EXPECTED "20,A|,40,A|,6,B|,8,B|,20,A|,60,A|,"
