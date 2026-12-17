# Export a project as C code

Studio can write a project as C code that you compile into your firmware. The
code needs no parser and no script interpreter on the device.

To export, choose **Project > Export C Code** (F8). Studio writes the files to
the `c` folder inside the project's output folder.

## What you get

| File | What it holds |
| --- | --- |
| `config.h` | The library features that your screens use, and nothing else. Studio writes it again on every export. |
| `ui.c`, `ui.h` | The widget tree of each screen, `ui_init()`, `ui_show()`, and `ui_tick()`. Elements with an `id` are global pointers such as `ui_main_title`. |
| `ui_script.c`, `ui_script.h` | Your scripts, turned into C. One script per screen, with names of its own. |
| `muis.c`, `muis.h` | A small support layer for the scripts. |
| `ui_assets.c`, `assets.h` | Your fonts and images, at the addresses where Studio placed them. |
| `ui_hooks.h` | The functions that you write. |
| `ui_port.c`, `ui_port.h` | The functions that only your board can provide. Studio writes `ui_port.c` once and never overwrites it. |

## What you write

- **Board functions** in `ui_port.c`: send a band of pixels to the display, and
  read external memory.
- **Handlers** that a screen names but no script defines. For `onclick="save"`,
  write `void ui_on_save(mui_obj_t *obj, mui_event_t event)`.
- **Native functions** that a script calls. For `call("backlight", 80)`, write
  `int32_t ui_native_backlight(const char *argument)`. The argument arrives as
  text, and the return value goes back to the script as a number.

## Build and run

1. Compile the library (`src/*.c` and `src/widgets/*.c`) and the exported files
   with `-DMUI_CONFIG_FILE=\"config.h\"`. Put the `c` folder and the library's
   `include` folder on the include path.
2. Program each `.bin` file at its base address. See `assets.h`.
3. Call `ui_init()` once, and then call `ui_tick()` and `mui_refresh_step()` from
   your main loop.

## Scripts in the typed language

A project whose scripts are of type `muis`, or that has a global script, exports
them as `muis_scripts.c` and `muis_scripts.h`, with no VM and no bytecode. Add
`muis_scripts.c` to your build. The export takes one script language, so change
any other script of the project to `muis`.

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

The next section is about TinyScript.

## Scripts in C

Write scripts in the language of the runtime, in a `<script type="tinyscript">`
element. The [script language reference](../docs/RUNTIME_LANGUAGE.md) describes the
language, and [The subset for a static export](../docs/RUNTIME_EXPORT.md) lists what
the export accepts. Studio turns each screen's script into C, so the device doesn't run an
interpreter. A script behaves the same way in C as it does in the runtime.

Studio supports the stable core of the language:

- Integers, strings, and arrays. The length of an array must be a number that
  you write in the script, as in `array a[8]`. The runtime accepts any
  expression, as in `array a[n + 1]`, but the export needs the size when it
  builds, so it stops with the error “An array's length must be a number, so
  that Studio knows its size.”
- `var`, `func`, `if`, `elseif`, `else`, `while`, `return`, and `print`.
- Elements by id, with their members (`status.text = "Ready"`) and the methods
  `show()`, `hide()`, `enable()`, `disable()`, and `animate()`.
- The functions `get`, `set`, `find`, `begin`, `text`, `log`, `call`, `navigate`,
  `back`, `animate`, `after`, `every`, and `cancel`.
- Handlers that a script attaches, with `on element.event { ... }`. See [Attach a
  handler with `on`](#attach-a-handler-with-on).
- Numbers that outlive a screen, with `store`. See [Keep numbers with
  `store`](#keep-numbers-with-store).
- The `goto` and `back` attributes, which need no script.
- Elements that a script adds and removes, with `add`, `append`, `remove`, and
  `clear`. See [Add and remove elements](#add-and-remove-elements).
- Members that follow an expression, with `bind`. See [Keep a member in step
  with `bind`](#keep-a-member-in-step-with-bind).

Studio reports anything else with the file and line. See [What the export doesn't
do](#what-the-export-doesnt-do).

Keep these rules in mind:

- **Each screen has its own names.** A screen starts with a clean script, as it
  does in the runtime.
- **A function can't use its caller's variables.** The runtime lets a function
  see the variables of the function that calls it. C can't, so Studio stops with
  an error and tells you to pass the value as an argument.
- **Call a function only after the script defines it.** A statement outside any
  function runs when the screen opens, in order.
- **`after()` and `every()` take the name of a function as a string.** The
  function takes no parameters. A handler named in `onclick`, `onchange`, or
  `onsubmit` takes two: the element and the event.
- **`call()` takes the name of your C function as a string in quotes.** Studio
  declares `ui_native_<name>` in `ui_hooks.h` for you.
- **A mistake in a running script is logged, and it stops that handler.** Set the
  log function with `muis_set_log()`.
- Text that `begin()` and `print` build, and text that a script reads from an
  element, live in buffers of `MUI_SCRIPT_TEXT` bytes (96 by default), as in the
  runtime.

### Attach a handler with `on`

`on element.event { ... }` runs its body when the event happens. The events are
`click`, `change`, and `submit`. The body is a function with the parameters `who`
and `event`, and the element is an id or a variable that holds an element.

```
on toggle.change { panel.hidden = 1 - toggle.checked }
```

Studio turns the body into a function and attaches it when the screen opens. In
the generated code, it keeps these rules, which are the runtime's rules:

- A second `on` for the same event of the same element replaces the first.
- `on` replaces the handler that an attribute such as `onclick` names for that
  event. The other events of the element keep their handlers.
- You can use `on` anywhere in a script, including inside a function, an `if`, or a
  `while`. Running the same `on` again replaces the handler, so it never adds a
  second one.
- The body sees the global variables when the event arrives. It doesn't see the
  local variables of the function that ran `on`, so Studio reports a name that it
  can't find.
- **Limit:** you can't use `on` for a `dialog`, and Studio reports an error. The runtime
  refuses it too. A dialog answers through its `onchoice` attribute, so name a
  function there.
- A script's own change to an element sends no event, so
  `slider.value = 5` doesn't run an `on slider.change` handler. Only the user does.

The generated code keeps one small record for each element that has an `on`, and
it is 24 bytes on a 32-bit chip. `config.h` sets `MUI_SCRIPT_ON` to the number of
records, and it is 0 when no screen uses `on`, so a program that doesn't use it
doesn't pay for it. On a Cortex-M0+ with GCC 13 at `-Os`, the support code for `on` is
221 bytes of flash and 4 bytes of RAM, and each record adds 24 bytes of RAM. Each
handler adds a function of its own and one call when the screen opens.

### Keep numbers with `store`

`store.volume = 30` keeps a number, and `store.volume` reads it. The store keeps
numbers. If a script writes text to it, the generated code stops the script and
logs the reason. `store.get("key", 7)` gives the default when
the key isn't there, and `store.volume` gives 0 for a missing key.

The store lives in your code. When a script uses `store`, Studio declares two
functions in `ui_hooks.h` for you to write over flash, EEPROM, or a file:

```c
bool ui_store_get(const char *key, int32_t *value);   /* false when the key isn't there */
bool ui_store_set(const char *key, int32_t value);    /* false when it can't write */
```

Keep these rules in mind:

- A key has at most 23 characters, as in the runtime.
- A write reaches `ui_store_set()` at once, and every read calls
  `ui_store_get()`. The generated code keeps no copy.
- If `ui_store_set()` returns false, the script stops and the log says why.
- Changing screens doesn't change the store.
- A variable named `store` in your script takes the place of the store.

A program with no script that uses `store` doesn't need these functions, and its
`config.h` sets `MUI_SCRIPT_STORE` to 0. The support code is 125 bytes of flash
on a Cortex-M0+ with GCC 13 at `-Os`, and it uses no RAM.

### Add and remove elements

A script can build elements from markup, and take them away again:

```
box.add("<button id='ok' x='10' y='10' w='60' h='20' onclick='saved'/>")
append("box", "<label id='note' text='Saved'/>")
remove(find("note"))
box.clear()
```

`element.add(markup)` and `append("id", markup)` add the elements under a parent, and
`append("", markup)` adds them to the screen's root. Both give 1 when they work and
0 when they don't. `remove(element)` and `element.remove()` delete one element
with everything in it, and `element.clear()` deletes its children.

Studio turns each markup text into a C function, so the markup has to be a string that
the script writes out. Keep these rules in mind:

- A template that the script builds at run time isn't supported. Put the part
  that changes in a variable, and set it after you add the element:
  `box.add("<label id='n'/>")` and then `n.text = name`.
- `add` doesn't support the `$1` to `$9` slots that the runtime fills. Studio
  reports them when it builds. `$$` still gives a single `$`.
- A template can't add a `dialog`. Put the dialog in the screen with `open="true"`.
- Don't put `grow`, `margin`, `self`, `row`, `col`, `row-span`, `col-span`, or `cell` on an
  element at the top level of a template. The export doesn't know the parent.
  Put the attribute on an element inside, or in the screen.
- An element that a template adds has its id like any other. A name in the script
  finds it, and a second element with the same id takes the name over. The
  generated code declares `ui_<screen>_<id>` for it, as for an element in the screen.
- When `add` can't build every element, it deletes the ones that it built, puts the id
  pointers back, and gives 0. `append` also writes "append: the text or the parent is wrong" to the log.
- `remove` forgets the ids and the `on` handlers of the element and of everything in it.
  The pointers that you keep in your own C code aren't cleared, so clear them
  yourself. A deleted element's memory can belong to a new element later, so
  don't keep an element in a variable across a `remove()`. The runtime has the
  same rule.
- A screen's root can't be removed. `remove` gives 0 for it.

Programs that don't use these functions set `MUI_SCRIPT_DYN` to 0 in `config.h`.
The support code is 104 bytes of flash on a Cortex-M0+ with GCC 13 at `-Os`, and it
uses no RAM. Each template is a function of its own: 96 to 228 bytes for templates
of one to three elements.

### Keep a member in step with `bind`

`bind lab.text = slider.value * 2 + n` keeps a member true. The generated code
evaluates the expression when the binding is made, and again when something that
the expression reads changes. It writes the result only when it changed.

```
bind progress.value = slider.value
bind panel.w = slider.value * 2 + width
bind total.text = store.count
```

The generated code follows the runtime's engine, so a binding runs again when:

- The user changes an element that it reads. The element sends a change event,
  and the element's own `onchange` handler runs first.
- A script writes a member of an element that it reads, with `el.member = v`,
  `set()`, `show()`, `hide()`, `enable()`, or `disable()`.
- Script code ran, and the expression reads a variable, an array, the `store`,
  or calls a function. Any script code counts: the statements outside a function, a
  handler, an `on` body, and a timer function. It counts even when the code fails.
- Your C code calls `mui_rt_changed(obj)`. The library's setters, such as
  `mui_slider_set()`, are quiet, so call it after you set a value that a binding
  reads. Call `mui_rt_changed(NULL)` after C code changes the store or removes an
  element.
- An animation that a script started on an element that it reads ends. A binding
  doesn't follow an animation frame by frame.

The work happens in `ui_tick()`, after the timers and a change of screen. A binding
that writes an element marks the bindings that read it, and they run in the next round.
The rounds repeat until nothing is marked, up to 8 in one tick. Then the bindings
that are still marked are dropped, and the log says "bind: loop dropped". Two
bindings that settle on one answer, such as `bind a.x = b.y` and `bind b.y = a.x`, do.

Keep these rules in mind:

- A binding sees the global variables and the elements, not the locals of a function.
  Studio reports a local when it builds. The target of `bind` can be a local.
- A binding reads at most 3 different elements. If it reads more, the generated
  code drops it, logs "bind: too many sources", and stops the script. The runtime does
  the same.
- Binding the same member again replaces the binding.
- A binding whose element is gone is dropped, and the log says "bind: dropped". A script
  that removes an element drops its bindings at once, so a new element with the same id
  doesn't inherit them. After C code removes an element, call `mui_rt_changed(NULL)`.
- A change of screen drops all the bindings.
- `MUI_SCRIPT_BINDS` is the number of bindings that can be live. Studio sets it to the
  number of `bind` statements in the screen with the most, and at most 8, as in the
  runtime. `MUI_SCRIPT_WATCH` is the number of elements that the user's changes reach
  (3 for each binding). It costs 12 bytes each. An element that doesn't fit works, except
  that a change from the user doesn't run the binding.
- `mui_rt_changed()` has the same name and meaning as in the runtime, so the same firmware
  code works with both.

Programs without a `bind` set `MUI_SCRIPT_BINDS` to 0 in `config.h`. On a Cortex-M0+ with
GCC 13 at `-Os`, the engine is about 1,340 bytes of flash and 560 bytes of RAM for 8
bindings and 24 watched elements. Each binding is also a small function.

### What the export doesn't do

The runtime accepts these, and the C export doesn't. Studio reports each one when it
builds, and the script editor marks it with a yellow "C export" warning. All of them
have a way around.

| The script does | Why | What to do |
|---|---|---|
| Builds the markup of `add()` or `append()` at run time, for example `box.add("<label id='" + n + "'/>")` | Studio turns each markup text into a C function when it builds. | Write the markup out in full. Put the part that changes in a variable, and set it after you add the element: `box.add("<label id='n'/>")` and then `n.text = name`. |
| Uses `$1` to `$9` in `add()` | There are no slots in the generated function. `$$` still gives a single `$`. | Set the member after you add the element, as above. |
| Adds a `dialog` in a template | A dialog belongs to the screen. | Put the dialog in the screen with `open="true"`. It opens when the screen opens. |
| Puts `grow`, `margin`, `self`, `row`, `col`, `row-span`, `col-span`, or `cell` on an element at the top of a template | The export doesn't know the parent. | Put the attribute on an element inside the template, or in the screen. |
| Uses `on` for a `dialog` | A dialog answers through `onchoice`. The runtime refuses this too. | Name a function in `onchoice`, and read `who.choice` inside it. |
| Keeps an element in a variable across a `remove()` | A deleted element's memory can belong to a new element later. The runtime has the same rule. | Look the element up again with `find()` after the `remove()`. |
| Uses a local variable of a function in a `bind` expression | A binding runs later, when the local is gone. | Keep the value in a global variable, or in the `store`. |

Two limits aren't refusals, and the runtime has them too. A binding that reads more than
3 different elements is dropped when it runs, and at most 8 bindings are live at once.

## Layout and styles

For the attributes of each tag, see the [tags and attributes
reference](../docs/RUNTIME_TAGS.md). For the order in which the runtime applies
rules, see [Style a document](../docs/RUNTIME.md#style-a-document).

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

Two limits come from the runtime: it keeps the last 8 matching rules for an
element, and it reads 8 declarations from a rule. Studio applies the same limits
and reports a ninth declaration.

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
  first. A script reads and writes `tabs.selected`, and `onchange` runs when the
  user picks a tab.
- **`keyboard`.** It types into the element that has the focus.
- **`dialog`.** Studio draws every dialog open on the canvas, and exports a dialog
  that has `open="true"`. The code opens it when the screen opens. Name the
  handler in `onchoice`, and read `who.choice` inside it: the number of the
  button, starting at 0, or -1 for Esc. A dialog deletes itself when the user
  answers, so the exported code sets its `id` pointer, such as `ui_main_ask`, to
  `NULL` right after your handler runs. Check the pointer before you use it in your
  own code. A script that names the closed dialog gets the error “no such element”,
  and a script that kept a handle to it gets 0 and an error from `get()`. Studio
  skips a closed dialog and warns you, because the export can't add a dialog
  at run time.


## Canvas and device differences

The canvas draws every screen in 32-bit color, and then reduces the colors to the
format of your display. A device draws in its own format. Where a pixel is one
flat color, the two agree exactly, and so do images: the baker and the canvas
convert a picture to 16-bit or 1-bit color in the same way.

They can differ by one step where a pixel *blends* two colors:

- The edge of a letter, a rounded corner, or the thumb of a slider blends the
  shape with what is behind it. On a device, each blend rounds to the colors of
  the display. On the canvas, the blend is exact and the rounding comes after.
  The largest difference that Studio measured on a 16-bit display is 9 out
  of 255 in one channel, and fewer than 2% of the pixels of a screen differ.
- On a 1-bit display, a blended pixel is either on or off. A blend that lands on the
  threshold can go either way, so a few edge pixels of the text can be on in one
  and off in the other. Fewer than 0.5% of the pixels of a screen differ.
- An element with `opacity` blends every pixel it covers, so a large element with
  an opacity can differ over its whole area. A 50% image on a 16-bit display
  differs by up to 9 in about one pixel in three, and on a 1-bit display the
  50% blend of white over black falls exactly on the threshold, so the device
  shows the image black where the canvas shows it white.

The exact result is what the exported build draws, on the device or in the export
test harness (`tests/export/harness.c`), which writes the framebuffer to a file.
For 32-bit displays, the canvas and the device are identical.
