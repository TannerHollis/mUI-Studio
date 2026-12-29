# Get started

mUI Studio is an editor for mUI screens. You place elements on a canvas that
draws with the same library that runs on your device, write scripts, and export
the result as C code or as a bundle for the runtime.

![The Studio window with a thermostat screen open and a slider selected](../images/window-dark.png)

This guide takes you from a new build to a working export. For the details of
the C export, see [Export a project as C code](07-export.md). For the runtime,
see [Runtime](https://github.com/TannerHollis/mUI/blob/HEAD/docs/RUNTIME.md). For the script language and the tags,
see the [script language reference](https://github.com/TannerHollis/mUI/blob/HEAD/docs/RUNTIME_LANGUAGE.md) and the
[tags and attributes reference](https://github.com/TannerHollis/mUI/blob/HEAD/docs/RUNTIME_TAGS.md).

## Download Studio

If you only want to use Studio, download it. You don't need Qt or Visual Studio.
Studio is one file for each system, and there is nothing to install.

1. Download the file for your system from the [latest
   release](https://github.com/TannerHollis/mUI-Studio/releases/latest):
   `mUI-Studio-<version>-windows-x64.exe` for Windows, or
   `mUI-Studio-<version>-linux-x86_64.tar.gz` for Linux.
2. On Windows, put the file in any folder. On Linux, unpack it with
   `tar -xzf mUI-Studio-<version>-linux-x86_64.tar.gz`, which makes the
   file `mui-studio`.
3. Start it: double-click `mui-studio.exe`, or run `./mui-studio`.
4. Choose **File > Open Example**, and pick a folder. Studio saves a copy of
   the thermostat example there and opens it.

The Windows file isn't code-signed, so Windows SmartScreen can say "Windows
protected your PC". Choose **More info**, and then **Run anyway**. Each file has
a `.sha256` file on the release page with its checksum. To check it on Windows,
run `certutil -hashfile <file> SHA256`. On Linux, run `sha256sum -c <file>.sha256`.

Studio needs 64-bit Windows 10 version 1809 or newer, or Windows 11, or 64-bit Linux with glibc 2.35 or newer
and an X11 session. On a Wayland desktop, Studio runs through XWayland. A
desktop without XWayland can't open its window. There is no macOS download yet,
so build Studio from source there. **Help > Licenses and Source Code** has the
license texts and says where to get the source code of Studio and of Qt. The rest
of this chapter is for building Studio.

## Before you begin

You need a C and C++ compiler, CMake, Ninja, and Qt 6.5 or later with the SVG
module. Studio is developed and tested with these:

- **Windows:** Visual Studio 2022 or later with the C++ workload, and Qt 6.9 for
  MSVC 64-bit.
- **Linux:** Studio builds and passes its tests on Ubuntu 24.04 with GCC 13 and
  Qt 6.9. Its window opens under WSL, and hasn't been tried on a native Linux
  desktop. The Qt that Ubuntu
  24.04 packages is 6.4, which is older than Studio needs, so install a newer
  one, such as with the Qt online installer. You also need these packages:

  ```sh
  sudo apt install build-essential cmake ninja-build libgl1-mesa-dev libxkbcommon-dev libfontconfig1 libxcb-cursor0
  ```

## Build and start Studio

Studio fetches the mUI library and runtime with CMake, at the tag `v0.4.0`. To build
against a local checkout of mUI instead, set `CMAKE_EXTRA` to `-DFETCHCONTENT_SOURCE_DIR_MUI=<path to mUI>`.

Run the commands from the repository root.

### Windows

1. If Qt isn't in `C:\Qt\6.9.0\msvc2022_64`, set `QT_DIR` to your Qt kit:

   ```bat
   set QT_DIR=D:\Qt\6.9.0\msvc2022_64
   ```

2. Run the build. It configures, builds, and runs the tests:

   ```bat
   build.bat
   ```

   The build ends with the line `STUDIO_OK`.
3. Start `out\studio\mui-studio.exe`. The build copies the Qt libraries next to
   it, so it starts with a double-click.

### Linux

1. If Qt isn't in `~/Qt/6.9.0/gcc_64`, set `QT_DIR` to your Qt kit:

   ```sh
   export QT_DIR="$HOME/Qt/6.8.0/gcc_64"
   ```

2. Run the build. It configures, builds, and runs the tests:

   ```sh
   sh build.sh
   ```

   The build ends with the line `STUDIO_OK`.
3. Start `out/studio/mui-studio`.

### Build the one-file program

The downloads are built with a static Qt, so that Studio is one file. You can do
the same. First build a small static Qt 6.9.0 from the official sources of
`qtbase` and `qtsvg`, with the script for your system. It checks the archives
against the SHA-256 values in `packaging/qt-source.sha256`, and it takes an hour or more:

```bat
packaging\build-qt-static.ps1 -Sources D:\qt\src -Prefix D:\qt\6.9.0-static -Work D:\qt\work
```

```sh
sh packaging/build-qt-static.sh ~/qt/src ~/qt/6.9.0-static ~/qt/work
```

`-Sources` and `~/qt/src` are the folders with the two `.tar.xz` files from
[download.qt.io](https://download.qt.io/archive/qt/6.9/6.9.0/submodules/). On Linux, the
packages in `packaging/linux-packages.txt` must be installed. Then set `QT_DIR`
to the prefix, and run `build.bat` or `build.sh` as above. CMake sees that Qt is
static and builds one file: `out\studio\mui-studio.exe` has no DLLs besides those of
Windows, and `out/studio/mui-studio` links `libstdc++` and `libgcc` in. To make the
files of a release, run `packaging\package-windows.ps1` or `packaging/package-linux.sh`.
They check that the program needs nothing more than they should.

### Open the example

On Windows:

```bat
out\studio\mui-studio.exe --project examples\thermostat.muiproj
```

On Linux:

```sh
out/studio/mui-studio --project examples/thermostat.muiproj
```
