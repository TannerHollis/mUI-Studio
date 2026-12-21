# mUI Studio

A visual editor for [mUI](https://github.com/TannerHollis/mUI) user interfaces. The
design surface draws with the same library that runs on your device, and Studio
exports a project as C code or as a screen bundle.

## Build

You need Qt 6.5 or later, CMake 3.21 or later, and a C and C++ compiler. CMake
fetches the mUI library and runtime.

The tag that CMake fetches, `v0.2.0`, doesn't exist yet. Until it does, build
against a local checkout of mUI:

```sh
CMAKE_EXTRA=-DFETCHCONTENT_SOURCE_DIR_MUI=/path/to/mUI sh build.sh
```

On Windows, set `CMAKE_EXTRA` the same way and run `build.bat`.

## Documents

- [User guide](docs/GUIDE.md)
- [Keyboard and mouse reference](docs/SHORTCUTS.md)
- [Export a project as C code](EXPORT.md)
- [How Studio works](docs/HOW_STUDIO_WORKS.md), for changes to the program

## License

mUI Studio is licensed under [GPL-3.0-only](LICENSE). The code that it writes into
your project is licensed under Apache-2.0 (see [templates](templates/README.md)),
and so is the mUI library and runtime. Studio uses Qt under the LGPL-3.0, linked
dynamically.
