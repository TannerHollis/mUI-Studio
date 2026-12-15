/* Runs the C that studio_tsc made from basic.ts and checks what it logs. */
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
void ui_navigate_request(const char *name) { (void)name; }

int main(void)
{
    const char *expected =
        "add 5|fib 55|loops 13|arr 139|eq 1|n 14|nor 0|"
        "tick 1|tick 2|tick 3|a|script: index out of bounds|";
    mgs_set_log(logger);
    mgs_load(&ui_script_main);
    mgs_tick(50);
    mgs_tick(50);
    mgs_tick(100);
    mgs_dispatch("stop", 0, 0);
    mgs_tick(500);
    mgs_dispatch("bad", 0, 0);
    if (strcmp(g_log, expected)) {
        printf("expected: %s\n     got: %s\n", expected, g_log);
        return 1;
    }
    return 0;
}
