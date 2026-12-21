# Text that goes into your project

The files in this folder are the parts of the generated code that don't depend on a
project. They are licensed under [Apache-2.0](LICENSE), not under the GPL-3.0 of the
rest of mUI Studio, and every file of code that Studio generates from them starts with
`SPDX-License-Identifier: Apache-2.0`.

The first line of each template holds its license, and Studio leaves it out when it
puts the file into your project.

Studio also builds text from C++ literals that are too tied to the project's settings
to live in files. Those parts of these files are offered under Apache-2.0 too:

| File | What it writes |
|---|---|
| `src/core/StaticExporter.cpp` | `config.h`, the code of each screen and template in `ui.c`, single lines of `ui.h`, `ui_hooks.h`, `ui_port.*` and `ui_assets.*`, and `README.txt` |
| `src/core/BundleBuilder.cpp` | `ui_bundle.h`, `ui_bundle.c`, and `ui_bundle_data.h` and `.c` |
| `src/core/Exporter.cpp` | `assets.h` |
| `src/core/ScriptStarter.cpp` | the comments that a new script starts with |

Files that hold font or image data aren't Studio's to license. `ui_assets.c` has no
SPDX line, and it and `ui_bundle_data.c` say that the data keeps the license of the
font or image it came from.
