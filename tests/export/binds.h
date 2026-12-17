/* What the binds screen must report, in order. binds_run.h drives the screen. The export harness runs the
 * exported C code, twin_binds.c runs the same screen in the runtime, and both compare their report with
 * this text, so the two have to agree.
 *
 * Each step reports lab.text, bar.w, hid.text, st.text, an.text, pa.w, pb.w, and the text of tt (or -),
 * and then "|". The numbers of the steps are the ones in binds_run.h.
 *
 * Things to read in it:
 *  - Step 1: pa and pb feed each other. They stop at 19 and 20, after 8 rounds, and the log says "bind: loop dropped".
 *  - Step 5 and 6: hid is hidden * 10 + enabled, so hide() and disable() give 10, and show() and enable() give 1.
 *  - Step 10: lab reads the variable n, so the end of the script marks it, and it sees the new slider value (220).
 *    bar reads only elements, so it stays at 41 until step 11 calls mui_rt_changed(sl).
 *  - Step 13: the script removes tt and appends a new tt, which can take the old one's memory. The new one keeps
 *    its text ("new") when the slider moves, so it didn't inherit the binding.
 *  - Step 15: a binding with four sources fails, which also drops the binding of lab, so lab stays at 240. */
#define BINDS_EXPECTED "25,11,1,0,0,19,20,10,|,45,21,1,0,0,19,20,20,|,65,31,1,0,0,19,20,30,|,85,41,1,0,0,19,20,40,|,85,41,10,0,0,19,20,40,|,85,41,1,0,0,19,20,40,|,180,41,1,0,0,19,20,40,|,180,41,1,7,0,19,20,40,|,180,41,1,9,0,19,20,40,|,220,41,1,9,0,19,20,40,|,220,61,1,9,0,19,20,60,|,220,61,1,9,50,19,20,60,|,240,71,1,9,50,19,20,new,|,210,71,1,9,50,19,20,new,|,240,81,1,9,50,19,20,new,|,240,81,1,9,50,19,20,new,|,240,91,1,9,50,19,20,new,|,"

