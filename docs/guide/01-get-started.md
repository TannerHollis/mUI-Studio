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

## Download Studio for Windows

If you only want to use Studio, download it. You don't need Qt or Visual Studio.

1. Download `mUI-Studio-<version>-windows-x64.zip` from the [latest
   release](https://github.com/TannerHollis/mUI-Studio/releases/latest).
2. Unpack the whole zip into a folder that you can write to. Don't run Studio
   from inside the zip.
3. Start `mui-studio.exe`. To open the example, choose **File > Open**, and pick
   `examples\thermostat.muiproj`.

The download isn't code-signed, so Windows SmartScreen can say "Windows
protected your PC". Choose **More info**, and then **Run anyway**. To see the
message less often, open the **Properties** of the zip before you unpack it, and
select **Unblock**. The `.sha256` file on the release page has the checksum of
the zip. To check it, run `certutil -hashfile <zip> SHA256`.

Studio needs 64-bit Windows 10 or 11. There are no Linux or macOS downloads yet,
so build Studio from source on those systems. The rest of this chapter is
for building it.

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

### Open the example

On Windows:

```bat
out\studio\mui-studio.exe --project examples\thermostat.muiproj
```

On Linux:

```sh
out/studio/mui-studio --project examples/thermostat.muiproj
```
