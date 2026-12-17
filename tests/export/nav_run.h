/* The steps of the navigation test, for twin_nav.c (the runtime) and harness.c (the exported C code).
 *
 * The including file defines these first:
 *   void nv_tick(void)              runs one tick, which applies a change of screen and runs the bindings
 *   void nv_call(const char *fn)    runs the script function `fn(0, 0)` of the screen that shows
 *   mui_obj_t *nv_find(const char *id)  the element with that id on the screen that shows */

static void nv_step(void) { nv_tick(); nv_call("rep"); }

static void nv_slide(const char *id, int value)
{
    mui_obj_t *s = nv_find(id);
    mui_slider_set(s, (int16_t)value);
    mui_emit(s, MUI_EV_CHANGED);
}

static void nv_run(void)
{
    nv_step();                          /* screen A */
    nv_slide("sl", 20); nv_step();
    nv_call("go"); nv_step();           /* a change of screen drops A's bindings, and B makes its own */
    nv_slide("s2", 7); nv_step();
    nv_call("back_"); nv_step();        /* back to A, which starts clean */
    nv_slide("sl", 30); nv_step();
}
