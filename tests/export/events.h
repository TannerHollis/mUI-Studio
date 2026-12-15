/* What the events screen must report, in order. The export harness runs the exported C code, and
 * twin.c runs the same screen in the runtime. Both compare their report with this text, so the
 * two have to agree.
 *
 * The events are, in order: b clicked, b changed, b submitted, c clicked, c submitted, d clicked.
 * A second `on b.click` replaces the first, so b's click reports 20 and not 10. The `on` for the
 * change event adds a handler, and the submit event keeps the attribute's handler (2). The
 * button c has no click handler, so it reports nothing. */
#define EVENTS_EXPECTED "20,31,2,40,50,"
