<div align="center">

<img src="resources/icon/mui-studio.svg" alt="" width="120">

# mUI Studio

**Draw the screen. Write what it does. Put it on your device.**

A desktop editor for [mUI](https://github.com/TannerHollis/mUI), the user interface library for microcontrollers.

**[Download](#download)** &nbsp;·&nbsp; [Build from source](#build-from-source) &nbsp;·&nbsp; [User guide](https://tannerhollis.github.io/mUI-Studio/) &nbsp;·&nbsp; [PDF](docs/guide/mUI-Studio-Guide.pdf) &nbsp;·&nbsp; [The mUI library guide](https://tannerhollis.github.io/mUI/)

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

## Download

For Windows, download `mUI-Studio-<version>-windows-x64.zip` from the [latest release](https://github.com/TannerHollis/mUI-Studio/releases/latest). Unpack the whole zip into a folder, and run `mui-studio.exe`. You don't need Qt or Visual Studio. The zip has the thermostat example, in `examples`.

The download isn't code-signed, so Windows SmartScreen can say "Windows protected your PC". Choose **More info**, and then **Run anyway**. The `.sha256` file on the release page has the checksum of the zip.

There are no Linux or macOS downloads yet. Build from source.

## Build from source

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

## Make a release

For maintainers. When you push a version tag, GitHub builds, tests, and packs a Windows zip, and leaves a draft release with the zip, its checksum, and the source code of the two Qt modules that the zip uses. You publish the draft by hand.

1. Set the version in `CMakeLists.txt` (`project(mui_studio VERSION x.y.z`) and commit it. If the Qt version changed, also change `QT_VERSION` and the two SHA-256 values in `.github/workflows/release.yml` (Qt publishes them in the `.sha256` file next to each source file on download.qt.io), run `packaging/gen_notices.py`, and update `packaging/windows/SOURCE.txt`.
2. Dry run: GitHub shows **Run workflow** only for a workflow file that is on the default branch, so `release.yml` must be on `main` first. In **Actions**, choose **Release** and **Run workflow**. It builds, tests, and packs, checks the Qt sources, and keeps the zip as a workflow artifact. It makes no release. Fix what it finds before you tag.
3. Push the tag, such as `git tag v0.1.0` and `git push origin v0.1.0`. The workflow stops if the tag and the CMake version differ.
4. When it succeeds, open the draft release under **Releases**. Check the zip, the checksum, and the Qt sources, write what changed, and choose **Publish release**.

To make the zip on your own computer, build Release with `build.bat`, and then run `packaging\package-windows.ps1`. It writes `out\package`. [packaging/windows](packaging/windows) has the texts that go into the zip.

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
