/* The steps that drive the binds screen. twin.c runs them in the runtime and harness.c runs them in the
 * exported C code, and both compare what the script reported with BINDS_EXPECTED in binds.h.
 *
 * The including file defines these first:
 *   void bd_tick(void)              runs one tick of the screen and its bindings
 *   void bd_call(const char *fn)    runs the script function `fn(0, 0)` outside any callback
 *   mui_obj_t *bd_slider(void)      the slider `sl`
 * Each step ends with rep(), which reports the members that the bindings write, ending with "|". */

static void bd_step(void) { bd_tick(); bd_call("rep"); }

static void bd_slide(int value)
{
    mui_obj_t *sl = bd_slider();
    mui_slider_set(sl, (int16_t)value);         /* the library's setters are quiet, so the user's change is an event */
    mui_emit(sl, MUI_EV_CHANGED);
}

static void bd_run(void)
{
    bd_step();                                  /* 1  what the bindings wrote when the screen loaded */
    bd_slide(20); bd_step();                    /* 2  the user changes an element that a binding reads */
    bd_call("h_write"); bd_step();              /* 3  a script writes a member */
    bd_call("h_set"); bd_step();                /* 4  set() */
    bd_call("h_hide"); bd_step();               /* 5  hide() and disable() */
    bd_call("h_show"); bd_step();               /* 6  show() and enable() */
    bd_call("h_var"); bd_step();                /* 7  script code ran, and a binding reads a variable */
    bd_call("h_store"); bd_step();              /* 8  a script writes the store, which counts as a variable */
    bd_tick();                                  /* the end of the last script marked the bindings that read a variable, so run them first */
    ev_store_set("vol", 9);
    mui_rt_changed(NULL);
    bd_step();                                  /* 9  C code wrote the store, and said so */
    mui_slider_set(bd_slider(), 60);
    bd_step();                                  /* 10 a quiet setter alone changes nothing */
    mui_rt_changed(bd_slider());
    bd_step();                                  /* 11 and mui_rt_changed(obj) makes the bindings run */
    bd_call("h_anim"); bd_step();               /* 12 an animation that a script started, when it ends */
    bd_call("h_rm");                            /* 13 a removed element's binding goes at once, and a new element */
    bd_call("h_add");                           /*    that takes its memory and its id doesn't inherit it */
    bd_slide(70); bd_step();
    bd_call("h_rebind"); bd_step();             /* 14 binding the same member again replaces the binding */
    bd_slide(80); bd_step();
    bd_call("h_many"); bd_step();               /* 15 too many sources drops the binding, and the script stops */
    bd_slide(90); bd_step();
}
