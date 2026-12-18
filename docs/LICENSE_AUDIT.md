# Studio license audit

This note is for the relicensing audit of core and runtime to Apache-2.0, with Studio staying GPL-3.0. It describes the current state and changes no license. Paths are relative to the repository root.

## 1. What Studio takes from core and runtime

Studio **needs the source tree**. It doesn't link an installed or exported package. The CMake variable `MUI_ROOT` (default `studio/..`) points at the tree, and `studio/CMakeLists.txt` compiles the sources itself. There is no `find_package` for mUI, and no install or export rules to consume.

| What | How Studio takes it |
|---|---|
| Core library | `src/*.c` and `src/widgets/*.c` are compiled into `studio_mui` (static), `studio_canvas565` (shared, the canvas), and the test libraries `export_mui*`, `muis_export_mui*`, `data_export_mui`, `studio_firmware_mui`. |
| Runtime | `rt/src/*.c`, `rt/tools/mui_bundle_write.c`, `rt/tools/mui_screen_write.c`, and the script compiler and VM in `rt/sc/` (`mui_sc_compile.c`, `mui_sc_vm.c`, `mui_sc_xml.c`, `mui_sc_emit.c`, plus `mui_rt_sc.c` for the firmware test library) are compiled into `studio_mui`. |
| Include directories | `include/`, `rt/include/`, `rt/tools/`, `rt/sc/`. |
| Headers Studio includes | `mui/mui.h`, `mui/mui_bundle.h`, `mui/mui_rt.h`, `mui/mui_rt_schema.h`, `mui/mui_rt_target.h`, `mui/mui_rt_sc.h`, `mui/mui_rt_lang.h`, `mui_sc.h`, `mui_sc_xml.h`, `mui_sc_bc.h`. |
| Host tool | `tools/mui_bake.c`, `tools/lodepng_c.c`, `third_party/libschrift/schrift.c` and `third_party/lodepng` become `studio_bake`. Studio runs it as a program (`MUI_BAKE` or next to the Studio exe) to bake fonts and images. |
| Data files | `resources/fonts/Ubuntu-Regular.ttf` (the test and default UI font) and `resources/test_image.png`. |
| Schema and tables | Read at run time through functions, not copied: `mui_rt_schema_at()` and `mui_rt_schema_count()` (widgets and properties), `mui_rt_target_tags()`, `_switches()`, `_limits()`, `_presets()`, `_mem_profiles()` (target profiles, with measured sizes), `mui_rt_need_name()`, `mui_rt_error_text()`. |
| Compiler API | `mui_bundle_compile_screen()`, `mui_bundle_write()`, `mui_bundle_open()`, `mui_bundle_set_profile()`, `mui_bundle_profile_without()`, `mui_sc_compile()`, `mui_sc_emit_c()`, `mui_sc_symbols()` and the other `mui_sc_*` calls in `src/core/ScriptIntel.cpp`, `Schema.cpp`, `BundleBuilder.cpp`, `StaticExporter.cpp`. |
| Runtime preview | `mui_rt_load_screen()`, `mui_rt_set_bundle()`, `mui_rt_set_preview()`, `mui_rt_mem_peak()` and others, linked into the Studio exe through `studio_mui`. |

Studio doesn't copy any core or runtime source into `studio/`. Studio is a **combined work** with core and runtime when it is linked: it links `studio_mui` into the exe and `studio_canvas565` into a DLL. This is the part the relicensing has to keep valid: Apache-2.0 code can be combined into a GPL-3.0 program.

Studio would be **buildable against an installed package** only if core and runtime provided one: the headers, a library that includes the runtime compiler, the schema and target tables, and `mui_bake`. They don't today.

## 2. What Studio writes into a user's project

All of this is written by C++ string literals in the Studio tree. **There are no template files** (`studio/templates/` is an empty folder). Edits go in the source file named here.

| Output | Where it comes from |
|---|---|
| `config.h` (the `MUI_CFG_*`, `MUI_USE_*`, `MUI_RT_MEM_*` macros) | `StaticExporter::configH()` in `studio/src/core/StaticExporter.cpp` |
| `ui.h`, `ui.c` (screens, styles, the `ui_alloc` arenas, `ui_init`) | `uiH()`, `uiC()` in the same file |
| `ui_hooks.h`, `ui_port.h` | `hooksH()`, `portH()` |
| `ui_port.c` (written once, never overwritten, with TODOs) | `portCText()` |
| Script glue (`kElementGlue`, `kSystemGlue`) and the C from `mui_sc_emit_c()` | `StaticExporter.cpp` (top of file), `rt/sc/mui_sc_emit.c` |
| Assets: `ui_assets.c`, the font and image arrays | `StaticExporter` with `mui_bake` output (`src/core/Exporter.cpp`) |
| Bundle files: `ui_bundle.h`, `ui_bundle.c`, `ui_*.bin`, `ui_table.bin`, `ui_bundle_data.{h,c}` | `src/core/BundleBuilder.cpp`, built with `mui_bundle_write()` |
| `ui_storage.c` (stub, written once) | `kStorageStub` in `BundleBuilder.cpp` |
| Bundle loader code and the board hooks | The comment texts in `BundleBuilder.cpp` and `portCText()` |

Each generated file has a header comment, and none states a license today. The generated code calls the core API and includes `mui/mui.h`, so what license the user gets depends on core and runtime (Apache-2.0 would be permissive for users' firmware). The text of these templates is Studio's, so **their license is the audit's decision**: the code is GPL-3.0 as it stands, and GPL-3.0 doesn't normally apply to the *output* of a program, but the large pieces of code written into the output (glue, `ui_port.c`) are copied from Studio's own source. **Decision for the owner:** whether the templates carry an explicit grant (for example, "this generated code may be used under any license") or a more permissive license than the rest of Studio.

## 3. Third-party code and assets inside `studio/`

| Item | Where | License / note |
|---|---|---|
| Qt 6.5 or later (Widgets, Svg, Test) | `find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Svg Test)`; also `Gui` and `Core` implicitly | Linked dynamically from the user's own Qt install: LGPL-3.0 (and GPL, commercial). GPL-3.0 for Studio is compatible. Studio's builds used Qt 6.9.0 (MSVC). Qt isn't copied into the repository. |
| Icons | `studio/resources/icons/*.svg`, `studio/resources/icon/*.svg` | Written for mUI Studio (this repository). Their origin isn't recorded; I haven't compared them against any outside icon set. **Please confirm with the owner.** |
| Fonts in `studio/` | None. | Studio's UI uses the system font. The font files are in `resources/fonts/` (Ubuntu Regular, FiraGO Regular), outside `studio/`, and `resources/fonts/README.md` lists their own licenses (Ubuntu Font Licence 1.0, SIL OFL 1.1). |
| Copied code | None found in `studio/src`. | I haven't diffed `studio/src` against any other project. |
| Tools Studio builds from outside `studio/` | `third_party/lodepng` (zlib license), `third_party/libschrift` (ISC), both at the root | Only linked into `studio_bake`, which is a separate program. Not copied into Studio's own tree. |
| Tests | `studio/tests/` | Use `resources/test_image.png` and the same Ubuntu font; the test `.screen` files are Studio's own. |
| Examples and docs | `studio/examples/thermostat.muiproj`, `studio/docs/` | Studio's own; docs images are screenshots of Studio. |

## Not checked

- I didn't read the full text of any file for a license or copyright line other than the ones named here. The repository's `LICENSE` is GPL-3.0 and I found no file in `studio/` with its own license header.
- I didn't check whether the SVG icons were drawn by hand or taken from an icon set.
- I didn't check that the generated code of a user's project contains no other tool's output.
