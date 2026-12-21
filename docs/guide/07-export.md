# Export a project

Studio can write a project as C code that you compile into your firmware. The
code needs no parser and no script VM on the device.

To export, choose **Project > Export C Code** (F8). Studio writes the files to
the `c` folder inside the project's output folder.

Studio has two kinds of export.

## Export C code

Choose **Project > Export C Code** (F8). Studio writes the C files and the
`config.h` and `mui_conf.h` files to the `c` folder inside the output folder of the project. The
code needs no parser and no script interpreter on the device. For what you
compile and what you write yourself, see
[Export a project as C code](07-export.md).

## Build a screen bundle

A bundle holds the screens, scripts, fonts, and images in one place, and the runtime
finds each one by name. Use it in place of `assets.h`.

1. Choose **Project > Project Properties**, and open the **Output** tab.
2. In **Bundle**, choose one file, or one file for each section.
3. In **Bundle memory**, choose where you program the bundle. For a split bundle,
   you can give each section its own memory.
4. Press Shift+F7.

Studio writes the `bundle` folder inside the output folder:

| File | What it holds |
|---|---|
| `bin/ui.bin` | The whole bundle. |
| `bin/ui_table.bin`, `bin/ui_fonts.bin`, and so on | A split bundle, one file for each section. |
| `bin/ui_bundle.h` | The address and size of each file, and the names of the screens. |
| `bin/ui_bundle.c` | For a split bundle, the descriptor that you give as the `bundle` of your `mui_rt_app_t`. |
| `bin/ui_storage.c` | For a memory that the CPU can't read, the storage driver that you fill in. Give it to the library in `mui_config_t.storage`. Studio doesn't overwrite it. |
| `mui_conf.h` | The switches, limits, and color format that the bundle needs. Build the library with `-DMUI_CONFIG_FILE=\"mui_conf.h\"`. |
| `board_api.h`, `board_api.c` | If the project has board declarations, the functions that you write and the table that joins them to the scripts. |
| `c/ui_bundle_data.c`, `c/ui_bundle_data.h` | The same bundle as `const` arrays. To place an array, define its macro, such as `MUI_FONTS_SECTION`. |

The bundle starts at the base address of its memory, so don't also program the
`.bin` file that **Build Resources** (F7) writes for that memory.

The bundle holds each screen in compiled form, so the device doesn't parse text.
Studio compiles each screen against the target (the switches that are off, and the
limits that you set), through the compiler's own profile check, so a screen that the
firmware would refuse fails the build with its line. A board with lower limits
than the defaults needs them in the Target tab.

To start the firmware, build the library (`src/`) and the runtime (`rt/src/`)
with that `mui_conf.h`, call `mui_begin()` with your display, and then call
`mui_rt_begin()` with the bundle. Call `mui_tick()` from your main loop. Fonts
and images come from the bundle by name. A name that the bundle doesn't have is
the error `MUI_RT_E_RESOURCE`. The build report gives the memory that the screens,
images, and scripts need.

A board function must not call `mui_deinit()` or `mui_rt_end()`, because the
script that called it is still running.

## Read the memory map

The **Output** tab and the **Build Output** panel show a map of each memory: what
goes where, and how much is free. The map updates as you change a font, an
image, or a setting, so you see an overflow before you build.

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
- **The functions that your scripts use**, which [Scripts](08-exported-code.md#scripts) lists.

## Build and run

1. Compile the library (`src/*.c` and `src/widgets/*.c`) and the exported files
   with `-DMUI_CONFIG_FILE=\"config.h\"`. Put the `c` folder and the library's
   `include` folder on the include path.
2. Program each `.bin` file at its base address. See `assets.h`.
3. Call `ui_init()` once, and then call `ui_tick()` and `mui_refresh_step()` from
   your main loop.
