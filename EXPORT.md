# Export a project as C code

Studio can write a project as C code that you compile into your firmware. The
code needs no parser and no script VM on the device.

To export, choose **Project > Export C Code** (F8). Studio writes the files to
the `c` folder inside the project's output folder.

## What you get

| File | What it holds |
| --- | --- |
| `config.h` | The library features that your screens use, and nothing else. Studio writes it again on every export. |
| `ui.c`, `ui.h` | The widget tree of each screen, `ui_init()`, `ui_show()`, and `ui_tick()`. Elements with an `id` are global pointers such as `ui_main_title`. |
| `muis_scripts.c`, `muis_scripts.h` | Your scripts, turned into C. |
| `ui_assets.c`, `assets.h` | Your fonts and images, at the addresses where Studio placed them. |
| `ui_hooks.h` | The functions that you write. |
| `ui_port.c`, `ui_port.h` | The functions that only your board can provide. Studio writes `ui_port.c` once and never overwrites it. |

## What you write

- **Board functions** in `ui_port.c`: send a band of pixels to the display, and
  read external memory.
- **Handlers** that a screen names but no script defines. For `onclick="save"`,
  write `void ui_on_save(mui_obj_t *obj, mui_event_t event)`.
- **The functions that your scripts use**, which [Scripts](#scripts) lists.

## Build and run

1. Compile the library (`src/*.c` and `src/widgets/*.c`) and the exported files
   with `-DMUI_CONFIG_FILE=\"config.h\"`. Put the `c` folder and the library's
   `include` folder on the include path.
2. Program each `.bin` file at its base address. See `assets.h`.
3. Call `ui_init()` once, and then call `ui_tick()` and `mui_refresh_step()` from
   your main loop.

## Scripts

Scripts are in muis, and the export turns them into `muis_scripts.c` and
`muis_scripts.h`, with no VM and no bytecode. Add `muis_scripts.c` to your
build. A project that still has a TinyScript script doesn't export: rewrite the
script in muis. The [script language
reference](https://github.com/TannerHollis/mUI/blob/v0.2.0/docs/SCRIPT_LANGUAGE_DESIGN.md) describes muis.

A handler that a screen names, as in `onclick="save"`, runs the script function
of that name, if there is one. The function takes nothing, or the element, such
as `button *who`. A name that no script has stays a function that you write, in
`ui_hooks.h`.

You write the functions that the end of `muis_scripts.h` lists and your scripts
use: the `board` functions, `muis_print()`, and `muis_load()` and `muis_save()` for
`persist` variables. `ui.c` reads and writes the elements for the scripts. To
raise an event, call `muis_call()` from your main loop:

```c
const int32_t code = 42;
muis_call("alarm_raised", "vi", &code);
```

## What the build log says about the firmware

When a bundle or a C export succeeds, the log lists the tags to register, the
switches to leave on, the limits that the project exceeds, the image formats, and
whether a script uses `float`. If **Scripts can use float** is off in the project
properties, a script with `float` fails the export and the bundle, and the project
needs firmware built with `MUI_SC_FLOAT=0`. A bundle reads the needs that the
compiler records. The C export reads the text of the scripts, so it can list a
feature that a script does not use.

## Limits of what scripts attach

The generated code keeps what `items()` and `on()` give it in two small tables,
which a change of screen clears.

| Table | Holds | Default |
| --- | --- | --- |
| `UI_ROWS` | List boxes, combo boxes, and rollers that have rows from `items()`. A list takes at most 32 rows. | 8 |
| `UI_ON` | Elements that have a handler from `on()`. A handler name has at most 31 characters. | 8 |

Past a limit, the call returns false and `muis_print()` names the macro to set
when you compile, such as `-DUI_ON=16`. A script that uses `items()` needs
`mui_malloc()`.

## Memory

The memory profile of the project (Project > Target) decides where the memory of
each feature comes from. `config.h` has, for the screen, the image rows, the display
band, the storage buffer, and the script block, `MUI_RT_MEM_<FEATURE>` (0 for a
static block, 1 for your allocator) and `MUI_RT_MEM_<FEATURE>_SIZE`. The sizes are
what the build report computes, or the ones that you set, for a 32-bit board. A
64-bit host doubles them in `ui.c`. `MUI_CFG_STDLIB_ALLOC` is 1 if a feature is
allocated.

`ui.c` has a static block for each feature that is static, and routes the library's
memory by its kind, through `mui_set_allocator()`. A feature that is allocated uses
`UI_MALLOC()` and `UI_FREE()`, which are `malloc()` and `free()` until you define them
(with a compiler option) to call your own heap. `config.h` always writes the display size, because the default of the runtime, 4096 bytes,
is too small for most displays. It counts 16 lines and double buffering, as the
`ui_port_display()` that Studio writes sets them. The default profile, Standard,
allocates the screen and the image rows. Choose Constrained for a board with no heap.

## The build report

The build log of **Build Bundle** and **Export C Code** gives the memory of each
feature (see [Memory](#memory)): for a static feature, the size to set, and for an
allocated one, what the project asks of your allocator. It follows the runtime's
formula for a 32-bit board, where a block takes 4 bytes of header and its size
rounded up to 4. The code is in `src/core/PoolEstimate.cpp`.

## Templates

The C code has one function that builds each template of the project. A script
adds a copy with `template("Name")`, or `template("Name", parent)`. Without a
parent, the copy goes to the screen. Your firmware can call
`ui_add(parent, "Row")`, `ui_part(copy, "title")`, and `ui_copy_of(obj)`, which
`ui.h` declares. A `NULL` parent is the current screen.

- **A screen holds up to 32 copies at a time.** An add past that gives 0 to a
  script and `NULL` to C code, and calls `muis_print()` with a message that names
  `UI_COPIES`. A project without scripts has no `muis_print()`, so check for
  `NULL`. To change the limit, compile with `-DUI_COPIES=64`, for example. A
  removed copy frees its place.
- A template has exactly one top element, without `grow`, `margin`, `self`,
  `row`, `col`, `row-span`, `col-span`, or `cell`. Put those on an element inside.
- A template can hold a `dialog` with `open="true"`, so that adding a copy opens
  it. A change of screen closes it.
- A template can't add a `tooltip`. Put the tooltip in the screen.

## Layout and styles

For the attributes of each tag, see the [tags and attributes
reference](https://github.com/TannerHollis/mUI/blob/v0.2.0/docs/RUNTIME_TAGS.md). For the order in which the runtime applies
rules, see [Style a document](https://github.com/TannerHollis/mUI/blob/v0.2.0/docs/RUNTIME.md#style-a-document).

The elements `row`, `column`, and `grid` export as flex and grid containers. Each
child gets its `grow`, `margin`, and `self` values, or its place in the grid, in
the order that the runtime applies them. `config.h` turns on the layout code only
when a screen uses it.

The runtime applies `class` attributes and the rules of a `<style>` element when
it loads a document. C code has no rules, so Studio folds them in when it
exports: it writes the value of each matching rule into the attributes of the
element, in the order that the runtime uses (the attribute of the element, then
the rules of its classes, then the rules of its tag, and later rules win). The
canvas and the exported code draw the same picture. The exported code has no
`class` attributes and no style rules.

The compiler that builds a bundle applies every matching rule and every
declaration, with no limit, and so does Studio. A bundle is made by the compiler
and holds the result, so a board does not read the rules at all.

## Find elements in scripts

A script finds the elements of its own screen. `find("id")` for an id that
belongs to another screen of the project gives nothing in the runtime, and
Studio reports it in the editor. An id that no screen has is reported too, as a
problem for the export only, because the runtime allows a script to add elements
that the exported code can't.

## List boxes and scroll views

- **`listbox`.** The rows are in `items`, separated by `|`, up to 32.
  `selected` is the row that is picked, starting at 0, and `onchange` runs when
  the user picks another. Scripts read and write `selected`.
- **`scrollview`.** The user drags it to see the elements that don't fit.

The C export needs nothing from you. With a bundle, your firmware registers the
tags, so add `mui_rt_tag_listbox` and `mui_rt_tag_scrollview` to your list for
`mui_rt_register()`, and compile `rt/src/mui_rt_widgets.c`.

## More widgets

- **`combobox` and `roller`.** They take `items` and `selected` as a list box
  does. A combo box starts with none selected, and a roller with the first.
- **`radio`.** Buttons in the same container with the same `group` number
  exclude each other. A script can set `checked`, but can't clear it.
- **`textarea`.** It has no script member and no `onsubmit`.
- **`arc`.** A dial with `min`, `max`, and `value`.
- **`spinner`.** `period` is the time of one turn in milliseconds.

- **`scrollbar`.** Name a scroll view in `for` to link them. The view must
  come before the bar, in the same container.
- **`tooltip`.** `for` names the element that it explains, which must come
  before it. The canvas doesn't draw tooltips.
- **`chart`.** `values` holds up to three series, such as `1,5,3|2,2,4`.

Every element has **Touch**: **(auto)**, **block**, or **pass**.

With a bundle, register `mui_rt_tag_` and the tag's name for each one that you
use, as for a list box.

## Tab views, dialogs, and the keyboard

Three more elements export as C, and `config.h` turns on their widgets only when
a screen uses them.

- **`tabview` and `tab`.** Each `tab` is a page, and the elements inside it are
  the content of the page. The `selected` attribute picks the tab that shows
  first. A script reads and writes `tabs->selected`, and `onchange` runs when the
  user picks a tab.
- **`keyboard`.** It types into the element that has the focus.
- **`dialog`.** Studio draws every dialog open on the canvas, and exports a dialog
  that has `open="true"`. The code opens it when the screen opens. Name the
  handler in `onchoice`, and read `who->choice` inside it: the number of the
  button, starting at 0, or -1 for Esc. A dialog deletes itself when the user answers, so the
  exported code sets its `id` pointer, such as `ui_main_ask`, to `NULL` right after
  your handler runs. Check the pointer before you use it in your own code. Studio
  skips a closed dialog in a screen and warns you. To open a dialog while the
  screen is shown, put it in a [template](#templates).

## Canvas and device differences

For a 16-bit (RGB565) display, the canvas draws with the library built for
RGB565, so it blends as the device does. The export test compares the two pixel
for pixel.

For the other displays, the canvas draws in 32-bit color, and then reduces the
colors to the format of your display. For 32-bit displays, the canvas and the
device are identical. On the others, a flat color and a picture agree exactly,
and a pixel that *blends* two colors can differ:

- On a 1-bit display, a blended pixel is either on or off. A blend that lands on the
  threshold can go either way, so a few edge pixels of the text can be on in one
  and off in the other. Fewer than 0.5% of the pixels of a screen differ.
- An element with `opacity` blends every pixel it covers, so a large element with
  an opacity can differ over its whole area. On a 1-bit display, a 50% blend of
  white over black falls exactly on the threshold, so the device shows the image
  black where the canvas shows it white.

The exact result is what the exported build draws, on the device or in the export
test harness (`tests/export/harness.c`), which writes the framebuffer to a file.
