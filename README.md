<div align="center">

<img src="resources/icon/mui-studio.svg" alt="" width="120">

# mUI Studio

**Draw the screen. Write what it does. Put it on your device.**

A desktop editor for [mUI](https://github.com/TannerHollis/mUI), the user interface library for microcontrollers.

**[Get started](#get-started)** &nbsp;·&nbsp; [User guide](https://tannerhollis.github.io/mUI-Studio/) &nbsp;·&nbsp; [PDF](docs/guide/mUI-Studio-Guide.pdf) &nbsp;·&nbsp; [The mUI library guide](https://tannerhollis.github.io/mUI/)

<br>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/window-dark.png">
  <img src="docs/images/window-light.png" alt="mUI Studio with a thermostat screen on the canvas, a toolbox on the left, and the properties of a slider on the right.">
</picture>

</div>

## What you see is what the device draws

Drag widgets onto the canvas, arrange them, and set their properties. The canvas draws with the real mUI library, not an imitation of it, so the screen on your desktop is the screen on your board. Design a row once as a template, and copy it from a script.

## Write what it does

<img src="docs/images/script-editor.png" alt="The script editor in mUI Studio, with a short muis function that copies the value of a slider to a progress bar.">

Scripts are written in muis, a small C-like language. Each screen has its own, and the project has one that all screens share:

```c
// Apply copies the target to the heating bar.
void on_ok() {
    heat->value = target->value * 3;
}
```

## Stay inside what your board can do

<table>
  <tr>
    <td width="52%" valign="top">
      Say what your board supports, and Studio keeps your screens and scripts inside it.
      <br><br>
      Pick a starting point, or match your firmware's configuration. Then clear what you don't need, and see about how much flash each widget and feature costs. You also choose where the memory comes from, and set the limits.
      <br><br>
      Nothing is deleted: a screen that goes outside the target is listed when you build.
    </td>
    <td width="48%" valign="top">
      <img src="docs/images/target-tab.png" alt="The Target tab of the project properties, with a list of widgets and the flash that leaving each one out saves, and tables for memory and limits.">
    </td>
  </tr>
</table>

## Two ways to the device

| Export | What you get | Choose it when |
| --- | --- | --- |
| **C code** (F8) | C files and a configuration header that you compile into your firmware. The device needs no screen loader and no script VM. | You want the smallest firmware. |
| **Screen bundle** (Shift+F7) | Screens, scripts, fonts, and images in one place, which the runtime finds by name. | You want to change screens without a new firmware. |

## Get started

You need Qt 6.5 or later, CMake 3.21 or later, and a C and C++ compiler. CMake fetches the mUI library and runtime.

On Windows:

```bat
build.bat
out\studio\mui-studio.exe --project examples\thermostat.muiproj
```

On Linux:

```sh
sh build.sh
out/studio/mui-studio --project examples/thermostat.muiproj
```

If Qt isn't in the default folder, set `QT_DIR` first. See [Build and start Studio](https://tannerhollis.github.io/mUI-Studio/get-started.html).

CMake fetches the library at the tag `v0.4.0`. To build against a local checkout of mUI instead, set `CMAKE_EXTRA` to `-DFETCHCONTENT_SOURCE_DIR_MUI=/path/to/mUI`.

## Learn more

| If you want to | Read |
| --- | --- |
| Learn the editor | [User guide](https://tannerhollis.github.io/mUI-Studio/) |
| Look up a key or a mouse action | [Keyboard and mouse reference](https://tannerhollis.github.io/mUI-Studio/shortcuts.html) |
| Compile the exported C code | [Export a project as C code](https://tannerhollis.github.io/mUI-Studio/exported-code.html) |
| Change the program | [How Studio works](https://tannerhollis.github.io/mUI-Studio/how-studio-works.html) |
| Understand the library | [The mUI guide](https://tannerhollis.github.io/mUI/) |

## License

mUI Studio is licensed under [GPL-3.0-only](LICENSE). The code that it writes into your project is licensed under Apache-2.0 (see [templates](templates/README.md)), and so is the mUI library and runtime. Studio uses Qt under the LGPL-3.0, linked dynamically.
