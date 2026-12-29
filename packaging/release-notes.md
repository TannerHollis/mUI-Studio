This is a draft. Read it, write what changed, and then publish it.

## Download

Studio is one file for each system. There is nothing to install, and you don't need Qt or Visual Studio.

- **Windows 64-bit:** `mUI-Studio-@VERSION@-windows-x64.exe`. Put it in any folder and run it.
- **Linux 64-bit:** `mUI-Studio-@VERSION@-linux-x86_64.tar.gz`. Run `tar -xzf` on it, and start `./mui-studio`.
  It needs glibc 2.35 or newer, X11 (on Wayland, XWayland), and the system libraries `libxcb`,
  `libX11`, `libxkbcommon`, `libxkbcommon-x11`, `libfontconfig`, and `libfreetype`, which a desktop has.

Choose **File > Open Example** to save the thermostat example and open it. **Help > Licenses and Source
Code** has the license texts. The `.sha256` files have the checksums.

The Windows file isn't code-signed. Windows SmartScreen can say "Windows protected your PC". Choose
**More info**, and then **Run anyway**.

## What changed

- (write the changes here)

## Source and licenses

mUI Studio is free software under the GNU GPL, version 3. The source code is the tag `v@VERSION@` of
this repository. Qt is built into the programs as a static library, under the GNU LGPL, version 3. So
that you can build Studio with a Qt that you changed, this release has:

- `qtbase-everywhere-src-6.9.0.tar.xz` and `qtsvg-everywhere-src-6.9.0.tar.xz`, the official sources of
  the two Qt modules, as The Qt Company publishes them, with the same SHA-256 values.
- `qt-static-build-windows.txt` and `qt-static-build-linux.txt`, the exact options and compilers that built
  the Qt of each program. The scripts are `packaging/build-qt-static.ps1` and `packaging/build-qt-static.sh`
  in the source.
- `mUI-Studio-@VERSION@-notices.txt` and `mUI-Studio-@VERSION@-licenses.zip`, the notices and the texts of
  all licenses. The same texts are inside the programs.

macOS builds aren't published yet: build from source.
