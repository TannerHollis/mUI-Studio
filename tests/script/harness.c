/* Runs the C that studio_elkc made from basic.js and checks what it logs. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui_script.h"

static char g_log[1024];

static void logger(const char *text)
{
    strcat(g_log, text);
    strcat(g_log, "|");
}

int32_t ui_native_beep(const char *argument) { return atoi(argument) * 2; }

static void run(const char *name)
{
    for (const mgs_entry_t *e = ui_script_functions; e->name; e++)
        if (!strcmp(e->name, name)) { mgs_run(e->fn, mgs_undef(), mgs_undef()); return; }
    strcat(g_log, "missing function|");
}

int main(void)
{
    const char *expected =
        "add 5|fib 55|loops 13|xyz|number|0|7|n 14|"
        "tick 1|tick 2|tick 3|a|script: no element 'nope'|";
    mgs_set_log(logger);
    mgs_run_init(ui_script_init_main);
    mgs_tick(50);
    mgs_tick(50);
    mgs_tick(100);
    run("stop");
    mgs_tick(500);
    run("bad");
    if (strcmp(g_log, expected)) {
        printf("expected: %s\n     got: %s\n", expected, g_log);
        return 1;
    }
    return 0;
}
