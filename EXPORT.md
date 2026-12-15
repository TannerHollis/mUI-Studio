# Export a project as C code

Studio can write a project as C code that you compile into your firmware. The
code needs no XML parser and no script interpreter on the device.

To export, choose **Project > Export C Code** (F8). Studio writes the files to
the `c` folder inside the project's output folder.

## What you get

| File | What it holds |
| --- | --- |
| `config.h` | The library features that your screens use, and nothing else. Studio writes it again on every export. |
| `ui.c`, `ui.h` | The widget tree of each screen, `ui_init()`, `ui_show()`, and `ui_tick()`. Elements with an `id` are global pointers such as `ui_main_title`. |
| `ui_script.c`, `ui_script.h` | Your Elk scripts, turned into C. |
| `mgs.c`, `mgs.h` | A small support layer for the scripts. |
| `ui_assets.c`, `assets.h` | Your fonts and images, at the addresses where Studio placed them. |
| `ui_hooks.h` | The functions that you write. |
| `ui_port.c`, `ui_port.h` | The functions that only your board can provide. Studio writes `ui_port.c` once and never overwrites it. |

## What you write

- **Board functions** in `ui_port.c`: send a band of pixels to the display, and
  read external memory.
- **Handlers** that a screen names but no script defines. For `onclick="save"`,
  write `void ui_on_save(mg_obj_t *obj, mg_event_t event)`.
- **Native functions** that a script calls. For `call("backlight", 80)`, write
  `int32_t ui_native_backlight(const char *argument)`. The argument arrives as
  text, and the return value goes back to the script as a number.

## Build and run

1. Compile the library (`src/*.c` and `src/widgets/*.c`) and the exported files
   with `-DMG_CONFIG_FILE=\"config.h\"`. Put the `c` folder and the library's
   `include` folder on the include path.
2. Program each `.bin` file at its base address. See `assets.h`.
3. Call `ui_init()` once, and then call `ui_tick()` and `mg_refresh_step()` from
   your main loop.

## Scripts in C

Studio supports the part of Elk that works without a heap: numbers, text,
booleans, `let`, functions at the top level, `if`, `for`, `break`, `continue`,
and the script functions `get`, `set`, `str`, `log`, `call`, `after`, `every`,
`cancel`, `animate`, `navigate`, and `back`. Studio reports anything else with
the file and line.

- `after()` and `every()` take the name of the handler as a string, so that
  Studio can find it at export time.
- `append()` and `remove()` aren't supported yet.
- In **Project Properties > Output**, turn off floating-point numbers for a chip
  without an FPU. Then numbers are 32-bit integers, and `7 / 2` is 3.
- Text that a script builds lives in a small buffer that each handler gets
  again. Change `MG_SCRIPT_ARENA` and `MG_SCRIPT_STRVAR` if you need more.
