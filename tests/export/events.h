/* What the events screen must report, in order. The export harness runs the exported C code, and
 * twin.c runs the same screen in the runtime. Both compare their report with this text, so the
 * two have to agree.
 *
 * The events are, in order: b clicked, b changed, b submitted, c clicked, c submitted, d clicked, e, f and g clicked, Esc.
 * A second `on b.click` replaces the first, so b's click reports 20 and not 10. The `on` for the
 * change event adds a handler, and the submit event keeps the attribute's handler (2). The
 * button c has no click handler, so it reports nothing. The `on` for e sits in a function that runs twice, so e reports once.
 * The one for f sits in an if. The one for g sits in a while, and it reports 100 + i with i = 2, the value when the event
 * arrives. Last, Esc answers the dialog with -1, and its
 * onchoice handler reports 70 - 1 = 69. The dialog is gone afterward, and the script's find("ask")
 * gives 0, which probe() reports. The runtime refuses an `on` for a dialog, so the screen has none. */
#define EVENTS_EXPECTED "35,0,7,35,1,1,0,1,20,31,2,40,50,80,90,102,130,0,0,1,120,0,69,0,"

/* The script adds a button nb and a label nl with add() and append(), so the first two numbers after the store
 * are find() results (1, 1). An append to a parent that doesn't exist reports 0, and an add reports 1 (the anonymous label).
 * Clicking nb reports 130, the `on` handler. Clicking h removes nl (find gives 0), clears the box (nb is gone, 0) and
 * adds a new nb (1). Clicking the new nb reports 120, and then late() adds a label, removes it, adds another in its place, and reports find() of the first (0), the attribute's handler, because the `on` went with the old button.
 *
 * The script writes two numbers to the store, and then tries to write text, which the store refuses. */
#define EVENTS_WRITES 2
#define EVENTS_STORED 35

/* The store that both harnesses give the screen: four numbers in a table. Each write counts, so that a
 * test can see that a write the runtime refuses never reaches the store. */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

static struct { char key[24]; int32_t value; } ev_keys[4];
static int ev_used, ev_writes;

static bool ev_store_get(const char *key, int32_t *value)
{
    for (int i = 0; i < ev_used; i++)
        if (!strcmp(ev_keys[i].key, key)) { *value = ev_keys[i].value; return true; }
    return false;
}

static bool ev_store_set(const char *key, int32_t value)
{
    int i;
    for (i = 0; i < ev_used && strcmp(ev_keys[i].key, key); i++) {}
    if (i == 4 || strlen(key) > 23) return false;
    if (i == ev_used) { strcpy(ev_keys[i].key, key); ev_used++; }
    ev_keys[i].value = value;
    ev_writes++;
    return true;
}
