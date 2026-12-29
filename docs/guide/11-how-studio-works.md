# How Studio works

mUI Studio is the desktop editor for mUI screens. It is written in C++ with
Qt 6, for Windows and Linux. You place elements on a canvas, set their properties, write scripts, and export the result
for your firmware.

This page explains how Studio works inside and why it is built that way. Read it if you want
to understand what you see in the window, or if you want to change the program. For the steps
of each task, see the [mUI Studio user guide](01-get-started.md), which this page
doesn't repeat.

> **In this chapter:** You learn the following:
>
> - What each part of the window does, and which class is behind it.
> - Why the canvas shows what the device draws, and where the two can differ.
> - How a screen is kept in memory, how an edit reaches it, and how undo works.
> - What a project file holds, and how Studio builds fonts and images.
> - What the script editor knows about the two script languages, and where it gets that from.

## What Studio is for

Studio is where you make mUI screens. It saves you three kinds of work:

- **Layout by eye.** You see the screen at the size and color depth of your display while you
  move and resize elements.
- **Checks while you type.** Studio offers only the properties that the runtime reads for an
  element, underlines problems in scripts and style rules, and shows how full each memory is.
- **The build steps.** Studio runs the baker for fonts and images, places them in your memories,
  and writes the C code or the bundle.

Studio doesn't talk to a board. It writes files, and you compile or program them with your own
tools. Nothing that Studio exports has run on a physical board: the tests run on a PC.

## The window and its parts

The following picture shows the window with the thermostat example open.

![The Studio window in the light theme, with the toolbox and the Project Explorer on the left, the canvas in the center, and the Document Outline and the Properties panel on the right](../images/window-light.png "The Studio window in the light theme")

Each part of the window is one class in `src/ui/`. The following table lists them.

| Part | Class | What it does |
| --- | --- | --- |
| Title bar and menus | `TitleBar.cpp` | On Windows, Studio draws its own title bar, with the menus in it. On other systems, the window has the title bar of the system. |
| **Toolbox** | `Toolbox` | Lists the tags from the schema. You drag one onto the canvas. |
| **Project Explorer** | `ProjectExplorer` | Lists the global script, the board declarations, the screens with their scripts, and the resources. Double-click a script to open it in a tab. |
| Tab strip and canvas | `MainWindow`, `DesignCanvas` | One tab for each open screen and each open script. A screen tab shows the canvas. F4 switches between a screen and its script. |
| **Document Outline** | `Outline` | The tree of elements. Dragging a row moves the element. |
| **Properties** | `PropertyGrid` | The properties of the selection, in groups. |
| **Build Output** | `BuildPanel` | The memory map and the messages of a build. |
| **Styles** | `StylePanel` | The text of the `<style>` element. |

The panels are Qt dock widgets, so you can move them. Studio saves the layout in its settings,
and **View > Reset Layout** puts every panel back. Studio also opens the window where you left it. If the saved
place is smaller than 640 by 400, bigger than its screen, or has its top edge off every screen, Studio ignores it
and opens centered at 80% of the first screen, and at least 1280 by 800 where that fits.

The panels don't connect to a screen directly. They connect to one `Session` object
(`src/core/Session.h`), which holds the screen that is on show and the selection in it.
When you choose another tab, the session points at another document and every panel reads it
again. That is why a panel needs no code for switching screens.

The same window in the dark theme looks like this.

![The Studio window in the dark theme, with a slider selected on the canvas](../images/window-dark.png "The Studio window in the dark theme")

> **Tip:** Every menu command is also in the command palette. Press **Ctrl+Shift+P** and type
> part of its name.

## Why the canvas shows what the device draws

Studio has no drawing code of its own for widgets. The Studio build compiles the mUI library
and the runtime from `src/` and `rt/` into a static library, `studio_mui`, and the canvas calls
it. The class that does this is `Renderer` in `src/render/Renderer.cpp`.

The following figure shows the path from the document to the picture.

![The document becomes a compiled screen, the real library loads and draws it into a 32-bit frame, the quantizer reduces the colors, and the canvas gets the picture and the rectangle of each element](../figures/canvas-render.svg "How the canvas gets its picture")

Each time the document changes, the renderer does the following:

1. It writes the tree as markup. In this copy, the `id` of each element is `u` followed by the
   element's internal number, so that the renderer can find each element again.
2. It compiles the markup with `mui_bundle_compile_screen()`, as a bundle build does.
3. It calls `mui_rt_load_screen()`, the same function that a device calls, on the compiled screen
   in memory, with `MUI_ASSET_MEM`.
4. It calls `mui_refresh()`, which draws one frame into a framebuffer that Studio owns.
5. It asks the library for the screen rectangle of each element, with `mui_rt_find()` and
   `mui_obj_screen_rect()`.
6. It unloads the document.

The canvas paints the frame, and it uses the rectangles for everything else: the selection
outline, the handles, hit tests, snapping, and the rubber band. Studio never computes a layout
by itself. If a row places a child at x 37, the canvas knows because the library said so.

> **Key idea:** The picture on the canvas is not a simulation of mUI. It is mUI, run on the PC
> with your document.

### Where the canvas and the device differ

The canvas is the same code as the device, with these differences that you need to know:

- **Color depth.** `studio_mui` is built for 32-bit color (`MUI_FORMAT=MUI_FMT_ARGB8888`). For
  an RGB565 display, a second build of the library, the static library `studio_canvas565`, draws
  the canvas in RGB565, so it blends as the device does, pixel for pixel. For the other formats,
  `Quantizer` (`src/render/Quantizer.cpp`) reduces the finished 32-bit frame to the colors of
  that format, so a blended pixel can differ by one step. The status bar shows **preview** when
  this applies. The Studio tests compare the canvas and the device for RGB565 and for 1-bit
  displays. For the details, see
  [Canvas and device differences](08-exported-code.md#canvas-and-device-differences).
- **Dialogs.** The renderer calls `mui_rt_set_preview(true)`, so every dialog is drawn open. On a
  device, a dialog is closed until something opens it.
- **Scripts.** The renderer sets no script engine, so the scripts of a screen don't run on the
  canvas. You see the screen as the document describes it. To see what a script does, use the
  board event test that this page describes later.
- **Fonts.** Text without a font resource uses a font that the Studio build bakes from
  `resources/fonts/Ubuntu-Regular.ttf` at 13 pixels. If the project has a font resource, the
  first one is the default font, as in the exported C code.
- **Missing images.** An image that isn't ready, or that the project doesn't have, shows as a
  checkered stand-in with a cross, and the element gets a badge.

## The document model

A screen in memory is a `Document` (`src/core/Document.h`). It owns a tree of `Node`
objects and one undo history.

### Nodes

A `Node` is one element or one comment. It holds the tag, the attributes in the order that the
file has them, the element's own text, the children, and a `uid`, a number that is never used
again during a session.

The model mirrors the file one to one. It keeps comments and the order of attributes, so saving
a file doesn't reshuffle it. The model knows nothing about widgets. A `slider` is a node with
the tag `slider` and some attributes, and only the schema and the renderer give that a meaning.

`XmlIO` (`src/core/XmlIO.cpp`) reads and writes the tree as the screen's markup in the
project file. The display settings of the project give the size and color format of the canvas,
so every screen of a project has the same size.

### Commands, undo, and redo

No panel changes a node directly. Every edit is a command object that Studio pushes on the undo
stack of the document. The commands are in `src/core/Commands.h`:

| Command | What it does |
| --- | --- |
| `SetAttrCommand` | Sets or removes one attribute. |
| `SetTextCommand` | Sets the text of an element, such as a script or the style rules. |
| `InsertCommand` | Adds a node to a parent. |
| `RemoveCommand` | Takes a node out, and keeps it so that undo can put it back. |
| `MoveCommand` | Moves a node to another parent or another position. |
| `SetDeviceCommand` | Changes the size and format that the canvas uses. |

The following figure shows how an edit travels.

![An edit from the Properties panel, the canvas, or a text panel becomes a command, the command goes on the undo stack of the document and changes the tree, and the session tells every view to update](../figures/edit-flow.svg "How an edit reaches the document and the views")

A command stores the `uid` of its node and not a pointer. A node that you delete and bring back
with undo is found again by its number, so older commands in the history still apply to it.

Three details make undo feel right:

- **Typing merges.** Two `SetAttrCommand` objects for the same attribute of the same element
  become one undo step if they are less than 1.5 seconds apart (`kMergeWindowMs`). Typing
  `120` in the **Width** box is one step, not three.
- **Many changes can be one step.** A command that changes several elements, such as an align
  command, wraps its commands in a macro on the stack. One **Ctrl+Z** takes all of it back.
- **A drag is recorded at the end.** While you drag, the canvas changes the attributes directly
  so that you see the element move. When you release the button, it puts the old values back
  and pushes one command with the new ones. If you press **Esc** during the drag, only the
  first half happens.

Each open screen has its own undo stack, and the project settings have one more (in `Project`).
`MainWindow` joins them in a `QUndoGroup`, and **Edit > Undo** acts on the active one: the
stack that changed last, or the one whose part of the window you clicked. Whether a screen has
unsaved changes is the "clean" state of its stack, so a screen that you undo back to the last
save counts as saved again.

### Worked example: change the width of a button

This example follows one edit through the code. The thermostat screen is open, and the button
`ok` is selected. Its width is 84.

1. You type `120` in the **Width** box. The `PropertyGrid` calls
   `Edit::setAttr(doc, node, "w", "120", ...)` on each key.
2. `Edit::setAttr()` makes a `SetAttrCommand` and pushes it on `doc->undo()`. The stack calls
   the command's `redo()`, and the next two keys merge into the same command.
3. `redo()` calls `Document::setAttr()`, which changes the attribute in the node and emits
   `attrChanged()` and `changed()`.
4. The `Session` passes both signals on. The `DesignCanvas` hears `changed()` and asks the
   `Renderer` for a new frame. The library loads the document again and reports the new
   rectangle of the button, 120 pixels wide.
5. You press **Ctrl+Z**. The stack calls `undo()`, which sets `w` back to `84`, and the same
   signals update the views.

## The schema

The schema decides what the toolbox offers and which rows the **Properties** panel shows. It
has two halves, and the split matters.

**The runtime's half** is a table in `rt/src/mui_rt_schema.c`, declared in
`rt/include/mui/mui_rt_schema.h`. It is part of the runtime's sources, and it lists, for each
tag, the attributes with their types, defaults, and ranges, the members that a script can
read or write, the events that the tag sends, and the properties that a style rule can set.

**Studio's half** is `src/core/Schema.cpp`. For each tag, it holds what only an editor
needs: the title and group in the toolbox, the size of a new element, the label and group of
each property in the panel, and the help text.

When the panel asks for the properties of an element, `Schema::propertiesFor()` builds the list
from Studio's half, and then takes the default and the range of each property from the
runtime's table. The comment in the code gives the reason: the runtime's table is the one place
that knows these numbers, so a number that changes in the runtime changes in the panel too.

The schema also hides rows. `Schema::notUsedBy()` returns the attributes that the runtime
doesn't use for a tag:

- The style attributes that the widget doesn't draw. A label draws `color` and `font` only, so
  it has no **Background** row.
- The handlers for events that the tag never sends, read from the runtime's table. A label
  sends no click, so it has no **On click**, **Go to screen**, or **Go back** row.

Hiding a row never removes a value from the file. The panel lists such values at its end, under
"Also set in the file".

The parent matters too. A child of a `row`, `column`, or `grid` has no **Left** and **Top**,
because the container places it. It gets the properties that the layout reads instead, such as
**Grow** in a row or **Row** and **Col** in a grid.

> **Note:** To teach Studio a new attribute, add it to the runtime's table first, and then give
> it a label and a group in `Schema.cpp`. For the full list of tags and attributes, see the
> [tags and attributes reference](https://github.com/TannerHollis/mUI/blob/HEAD/docs/RUNTIME_TAGS.md).

## Projects

A project is one file with the extension `.muiproj`, and it holds every screen. The class is `Project`
in `src/core/Project.h`. The file holds XML-like text, and Studio reads it with the same reader as a
screen. The following file is the thermostat example, `examples/thermostat.muiproj`, with
the body of its screen left out:

```xml
<muiproj name="Thermostat" output="build">
  <display width="320" height="240" format="rgb565"/>
  <memory name="flash" kind="mapped" base="0x08040000" size="65536" align="16"/>
  <memory name="qspi" kind="external" base="0x90000000" size="8388608" align="4096"/>
  <screen name="demo">
    <mui>
      ...
    </mui>
  </screen>
  <resource name="ui_font" kind="font" src="../../resources/fonts/Ubuntu-Regular.ttf" memory="flash" size="14" bpp="4" ranges="ascii,latin1" kerning="true"/>
  <resource name="logo" kind="image" src="../../resources/test_image.png" memory="qspi" type="native"/>
  <resource name="logo_mask" kind="image" src="../../resources/test_image.png" memory="qspi" type="a8" rle="true"/>
</muiproj>
```

The following table says what each element of the file means.

| Element | What it holds |
| --- | --- |
| `muiproj` | The name of the project, and the output folder (`build` by default), relative to the file. |
| `display` | The width, the height, and the color format: `rgb565`, `rgb888`, `argb8888`, `gray8`, `gray4`, or `mono1`. Optional: `swap-bytes` for RGB565 with swapped bytes, and `style` for the style of the screens. |
| `memory` | One memory of the device that holds data: a name, a kind (`mapped` if the CPU reads it as memory, `external` if a storage hook reads it), a base address, a size in bytes, and an alignment. |
| `screen` | One screen, known by its name. It holds the `mui` element of the screen, and the `guide` elements, which are your guides on the canvas. |
| `resource` | One font or image: a name, the source file, the memory that holds it, and the settings for the baker. |
| `bundle` | The layout of the bundle: one file or split, and the memories. |
| `scripts` | The file names of the global script and the board declarations. |
| `target` | The target profile: what the board supports, with its widgets, features, and limits. `float="false"` means a firmware built with `MUI_USE_FLOAT=0`, so a script that uses `float` is an error in the editor and in the build. |

Paths in the file are relative to the file. An older project names a file for each screen, as in
`<screen src="main.screen"/>`, whatever the suffix of the file. Studio still opens it, and saves it in the new form. The screen files
stay on disk. The names of memories and resources must be C
identifiers. A change to the project is also an undo step: `Project::edit()` records the whole
state of the project before and after the change, and undo puts the old state back.

For the steps to create a project, see
[Create a project](02-window-and-projects.md#create-a-project).

### The assets folder

A project keeps its fonts and images in the `assets` folder next to the `.muiproj` file. Projects
in the same folder share it, and **Save Project As** copies it.

- **Project > Add Resource** copies the file that you pick into `assets`. It doesn't write over a
  file there. A different file with the same name gets a number.
- A file that you put into `assets` yourself shows as **not set up** in the **Project Explorer**.
  A build leaves it out and warns you until you set it up.
- **Remove from Project** removes the resource and keeps the file.
- A resource of an older project can point to a file anywhere, as the thermostat example does. It
  keeps working.

For the steps, see [Add fonts and images](06-templates-and-assets.md#add-fonts-and-images).

## How fonts and images are baked

Studio doesn't convert fonts and images itself. It runs `mui_bake`, the same command-line tool
that you can run by hand. Studio is one file, so the baker is inside it: the Studio build compiles
`tools/mui_bake.c` into `studio_core` with its `main` renamed, and Studio starts itself with the
private first argument `--mui-bake`. A static constructor (`src/core/BakerHook.cpp`) sees the
argument before `main()` and before Qt starts, bakes, and exits. It is a separate process, as the
baker always was, so a bad file can't take Studio down, and `QProcess` reads its output and its exit
code. To use another baker, set the environment variable `MUI_BAKE` to its path. It gets the
arguments of the baker, without the private one.

Studio runs the baker in three places, for three purposes:

| Where | Why | How |
| --- | --- | --- |
| `Renderer` | To draw your fonts and images on the canvas. | In the background. Images are baked as 32-bit, and also as RGB565 for an RGB565 project. |
| `MemoryMap` | To know the size of each resource for the memory map, before you build. | In the background. |
| `Exporter` | To write the real files. | When you choose **Project > Build Resources** (**F7**), in the format of your display. |

The canvas never waits for the baker. An element whose resource is still baking shows a
stand-in and a badge, and the canvas draws again when the baker finishes. The renderer keeps
each result in memory and in a cache folder on disk. The key of a cached result includes the
source file's time and size, the settings of the resource, and the baker itself, so a change to
any of them bakes again.

**Build Resources** bakes every resource, packs the resources of each memory into one `.bin`
file for that memory, and writes `assets.h` with the addresses. For the steps, see
[Add fonts and images](06-templates-and-assets.md#add-fonts-and-images). For the file formats,
see [Rendering](https://tannerhollis.github.io/mUI/rendering.html) and the [asset reference](https://github.com/TannerHollis/mUI/blob/HEAD/docs/ASSETS.md).

## Arranging tools

The geometry of arranging is in `src/core/Arrange.h`, apart from the window. Its
functions take rectangles and return rectangles: where a dragged element snaps, how a set
aligns, how three elements spread out. They use no widgets and no document, so the tests run
them without a window.

`MainWindow` and `DesignCanvas` do the rest. They take the rectangles that the renderer
reported, call a function in `Arrange`, and write the result back as `x`, `y`, `w`, and `h`
attributes in one undo step.

Two rules explain most of what the tools do:

- **The tools write numbers.** mUI has no anchors. Align Right sets an `x`, and the element
  keeps that `x` if the screen is another size. A value in percent stays a percent.
- **A container places its children.** The children of a `row`, `column`, or `grid` have no `x`
  and `y`. For them, an align or distribute command changes an attribute of the container, such
  as `justify`, or the `cell` of a grid child.

For every command and its shortcut, see
[Arrange elements](03-design-a-screen.md#arrange-elements) and
[Snap and guides](03-design-a-screen.md#snap-and-guides).

## The script editor

Each script opens as a tab in the strip of screens: the script of a screen or a template
(`ScriptPanel`), and the global script and the board declarations (`SharedScriptPage`). The
editor is the class `ScriptEdit`, a plain text editor with line numbers, automatic
indent, bracket pairs, find and replace, and three kinds of help: colors, completion, and
problems.

![The script editor in a tab of the screen strip, with the script of the thermostat screen](../images/script-editor.png "The script editor with the script of the thermostat screen")

The scripts are in `muis`: the `<script type="muis">` elements of the screens, the global script
`global.muis`, and the board declarations `board.muis`. A project that still has a script of
another type opens, and a build or an export names the screen and asks for `muis`. A new or empty script
starts with banner sections: a `//====` line with a title, a line that says what goes there, one
commented example, and blank lines for your code.

- **The board declarations:** structs, board functions, and events. Studio generates `board_api.h`
  and `board_api.c` from this file.
- **The global script:** constants and settings, shared variables, shared functions, and startup and
  timers.
- **A screen script:** screen state, open and close, event handlers, helpers, and templates.
- **A template script:** parts and handlers.

Each example compiles once you remove its comment marks, and a script with only comments adds
nothing to a build.

An empty script, new or from an older project, shows these sections when it opens, and they aren't
saved until you type. Studio never changes a script that has text. To add the sections to one,
right-click in the editor and choose **Insert Starter Sections**, which puts them above the text and
can be undone. The tabs of the global script and the board declarations work the same way.

The following table shows where each kind of help gets its knowledge.

| Help | Source |
| --- | --- |
| Colors (`ScriptSyntax.cpp`) | Lists of words in `ScriptSyntax.cpp` itself. |
| Completion and call hints (`ScriptIntel.cpp`) | The names that the compiler reports for your scripts, the members of each tag, the names of the templates, and lists of the language's own words. |
| Problems (`ScriptCheck.cpp`) | The compiler, `rt/sc/mui_sc_compile.c`. |

The check and the names come from the real compiler, which is built into Studio. The colors and
the built-in words are the exception: they are lists in Studio's code, and a new built-in function
needs a line there.

The editor also knows your screen. The ids of the elements are colored, completion offers them,
and after a dot it offers the members of that element's tag.

For the languages, see [The script language](https://tannerhollis.github.io/mUI/script-language.html). For the steps in the
editor, see [Write a script](05-scripts.md#write-a-script) and
[Write the global script](05-scripts.md#write-the-global-script).

## Testing board events

A script can react to events that your firmware raises, such as a new
sensor value. **Project > Test Board Events** lets you raise such an event on the PC.

The class behind it is `EventTester` (`src/core/EventTester.h`). It does the following:

1. It compiles the scripts of the project with the compiler in `rt/sc`.
2. It starts the virtual machine `rt/src/mui_sc_vm.c`, the same one that a device runs, on a copy
   of the screen.
3. When you click **Raise Event**, it passes your values to the handler in the script.
4. The script reads and writes elements through hooks, and the tester applies each write to its
   copy of the document. The dialog then draws that copy with the renderer.

The same list offers each element that has an **On click** script, as **click:** and the element,
such as **click: go**, so you can run a click handler too. The list follows the screen, so it also
offers the buttons of a copy of a template that a script added.

So the script runs in the real virtual machine, and the picture comes from the real library.
What is not real is the board:

> **Limitation:** In a test, each board function does nothing and returns 0, timers don't run,
> an animation shows where it ends, and you can't raise an event that takes a struct. The test
> reads the saved files, so save before you test.

For the steps, see
[Test your board events](05-scripts.md#test-your-board-events).

## Themes of the program and the style of the screens

Studio has two settings with similar names, and they are not related:

| Setting | Where | What it changes | Where it is stored |
| --- | --- | --- | --- |
| Theme | **View > Theme** | The colors of the Studio window: **Follow System**, **Dark**, **Light**, **mUI Dark**, or **mUI Light**. | In Studio's settings on your PC. |
| Screen style | **Project > Project Properties**, **Display** tab | The mUI style that your screens are drawn with: dark, light, black and white, mUI light, or mUI dark. | In the project file, as `style` on `display`. |

The theme is code in `src/ui/Theme.cpp` and `ThemeManager.cpp`. It never changes a
project, and two people can work on one project with different themes.

The screen style is one of the library's style presets. The renderer calls the matching
function, such as `mui_style_mui_light()`, before it draws, and the C export calls the same
function in `ui_init()`. For what a style is, see
[Widgets and style](https://tannerhollis.github.io/mUI/widgets-and-style.html).

## Exports in brief

Studio writes two outputs from one project:

- **C code** (**Project > Export C Code**, **F8**), written by `StaticExporter.cpp`.
- **A bundle** (**Project > Build Bundle**, **Shift+F7**), written by `BundleBuilder.cpp`.

**Project > Build Resources** (**F7**), written by `Exporter.cpp`, bakes the fonts, images, and
data into the memories that both outputs use.

After **Build Bundle** or **Export C Code**, the build log lists what the firmware needs: the elements,
the switches that they need, the limits, and whether a script uses
`float`. It reads the runtime's own tables and the compiled screens. You choose what the firmware
includes; [Choose what your firmware includes](https://tannerhollis.github.io/mUI/build-test-extend.html#choose-what-your-firmware-includes)
explains the errors for anything left out.

### Set what your board supports

A project has a *target profile*, which says what your board supports. Choose **Project > Target**,
the last tab of **Project Properties**. Start from a preset, **Minimal**, **Standard**, or **Full**,
and clear the widgets and the drawing, runtime, and script features that your board doesn't have.
Each item shows the flash that leaving it out saves, as an estimate. To start from your
firmware's real settings, click **Match my firmware…** and choose its config header, its `-D`
options, or a report of its `MUI_*` settings. Studio only reads the file. You can also limit the number
of screens and the elements on a screen. A project that you never set is **Full**.

![The Target tab of Project Properties, with a preset, a checklist of widgets and features with the flash that each saves, the memory choice with a size for each buffer, and the limits with the RAM of each](../images/target-tab.png "The Target tab")

Studio then keeps the project inside the profile:

- The Toolbox dims a cleared widget, and the Properties panel has no row for an attribute that
  needs a cleared feature, such as `shadow`. A style rule that sets one is a problem.
- **Build Bundle** and **Export C Code** stop with the screen and the widget, feature, or limit that
  the profile leaves out.
- Nothing is deleted: the file keeps the values, and you can turn the item on again.

The profile also has the **Memory** choice: **Fixed buffers**, the default, or **Your allocator**.
With fixed buffers, type a size to replace the one that the build report computes. **Export C Code**
declares the buffers in `ui.c`, or sets `alloc` and `free` to `malloc()` and `free()`. For more
information, see [Memory](08-exported-code.md#memory).

The build log says what the profile is and what it saves, and the `config.h` of the C export repeats
it in a comment. The profile saves in the project file as `<target>`. The `mui_conf.h` that both
exports write turns on what the project uses, and turns off what the profile leaves out. The
**Scripts can use float** box on the **Display** tab is the same setting as float in the profile.
A script that uses a script feature that the profile turns off, such as strings or arrays, is an
error in the editor and in the builds. For the
details, see [the target profile](../TARGET_PROFILE.md) and
[Set what your board supports](09-target.md#set-what-your-board-supports).

To choose between them, and for what each one costs on the device, see
[The two outputs](https://tannerhollis.github.io/mUI/two-outputs.html).

## How Studio is built and tested

Studio needs Qt 6.5 or later. To build and test it, run `build.bat` on Windows, or
`build.sh` on Linux. [Before you begin](01-get-started.md#before-you-begin) says what each one
needs, and what has been tested. Both scripts do three things:

1. They configure `CMakeLists.txt` into `out/studio`, with Ninja.
2. They build everything.
3. They run the tests with `ctest`, and print `STUDIO_OK` if all of them pass.

The build downloads a fixed version of mUI with CMake's `FetchContent`, and compiles the library and
the runtime from it, so Studio always draws with that version. To build Studio with a checkout of
your own, set the CMake variable `FETCHCONTENT_SOURCE_DIR_MUI` to its folder.

The build makes the following targets:

| Target | What it is |
| --- | --- |
| `studio_mui` | The library, the runtime, and the compiler and virtual machine of `muis`, for 32-bit color. |
| `studio_canvas565` | A second build of the library and the runtime for RGB565, which draws the canvas of an RGB565 project. It is a static library, and `studio_symtool` gives every name in it the prefix `c565_`, from the object files, and checks that none is missed. |
| `studio_bake` | The baker, `mui_bake`, for the build. The same code is inside `studio_core`. |
| `studio_symtool` | Lists and checks the global names of object files (`tools/symtool.cpp`). |
| `studio_core` | Everything in `src/core/` and `src/render/`: the model, the exporters, and the renderer. No window. |
| `mui-studio` | The program: `studio_core` and `src/ui/`. |
| `studio_export_c`, `studio_tsc` | Command-line tools that the tests use to export a project without the window. |

Most tests link `studio_core` only, so they need no window.

The tests in `tests/` are of three kinds:

- **Unit tests** (`test_core.cpp`, `test_project.cpp`, `test_sc.cpp`, `test_undo.cpp`,
  `test_bundle.cpp`, `test_docs.cpp`) check the model, the round trip of the file, undo, the project
  file, the script check, the bundle settings, and the docs.
- **Export tests** export a fixture project, compile the generated C with the library, and run
  it on the PC. `test_export.cpp` then compares the frame of the exported program with what the
  renderer draws for the same screen, for 32-bit color, RGB565, and 1-bit. Other programs run
  the same script in the runtime and as exported C and compare what each one reports.
- **The window test** (`tests/window/test_window.cpp`) drives the real main window on Qt's
  offscreen platform, so no window shows.

One more test, `test_docs.cpp`, checks the links in these documents.

> **Limitation:** All of these tests run on a PC. They show that the exported code compiles and
> draws the same pixels as the canvas on a PC. They don't show that it runs on a board.

For the steps and for problems with the build, see
[Build and start Studio](01-get-started.md#build-and-start-studio). For the tests of
the library itself, see [Build, test, and extend](https://tannerhollis.github.io/mUI/build-test-extend.html).

## Files saved under the old name

mUI was called mgui before, and the typed script language was called mgs. Studio still opens files
from that time:

- A project file with the extension `.mguiproj` opens as a project. The **Open Project** dialog lists
  both extensions.
- A screen whose root element is `<mgui>`, and a project file whose root element is
  `<mguiproj>`, are read as `<mui>` and `<muiproj>`. The same applies to text that you paste
  from the clipboard. The `mui_screen` tool and the device don't accept `<mgui>`, so save such a
  screen in Studio before you compile it elsewhere.
- A script of type `mgs` is read as type `muis`. A project that names `global.mgs` and `board.mgs`
  keeps those files.
- The first time that the renamed Studio starts, it copies its settings, such as the recent
  projects and the window layout, from the old name.

Studio writes the new names only. When you save, the root element becomes `<mui>` or
`<muiproj>`. Studio keeps the file name, so a project that you opened as `.mguiproj` is saved
with that extension.

> **Limitation:** The C names changed too, from `mg_` to `mui_`, and there are no aliases. Studio never
> overwrites your `ui_port.c`, so change the names in it yourself, and export the rest again.

## Where the code is

The following table lists the folders and files that this page names.

| Folder or file | What it holds |
| --- | --- |
| `build.bat`, `build.sh` | The build scripts for Windows and Linux: configure, build, and test. |
| `CMakeLists.txt` | The targets and the tests. |
| `src/core/Document.h`, `XmlIO.cpp` | The model of one screen, and reading and writing it. |
| `src/core/Commands.h` | The undo commands, and the `Edit` functions that push them. |
| `src/core/Session.h` | The open screen and the selection, shared by the panels. |
| `src/core/Schema.cpp` | Studio's half of the schema: tags, labels, groups, and help. |
| `src/core/Project.h` | The project file: display, memories, screens, resources. |
| `src/core/Arrange.h` | The geometry of snapping, aligning, and distributing. |
| `src/core/ScriptSyntax.cpp` | The colors of the script editor. |
| `src/core/ScriptIntel.cpp` | Completion, call hints, and help for a word. |
| `src/core/ScriptCheck.cpp` | The problems that the editor underlines. |
| `src/core/EventTester.cpp` | The board event test. |
| `src/core/Exporter.cpp`, `MemoryMap.cpp` | **Build Resources**, and the memory map before a build. |
| `src/core/StaticExporter.cpp` | **Export C Code**. |
| `src/core/BundleBuilder.cpp` | **Build Bundle**. |
| `src/render/` | `Renderer`, which draws a document with the real library, and `Quantizer`, which reduces the colors. |
| `src/ui/` | The window: `MainWindow`, `DesignCanvas`, and one class for each panel and dialog. |
| `tools/` | The command-line exporters for the tests, and the program that makes the icon. |
| `tests/` | The tests and their fixture projects. |
| `docs/GUIDE.md` | The user guide, with the steps for every task. |
| `rt/src/mui_rt_schema.c` | The runtime's half of the schema. |
| `rt/sc/` | The compiler and virtual machine of the typed script language. |
| `tools/mui_bake.c` | The baker for fonts and images. |
| `src/core/BakerHook.cpp`, `baker_inner.c` | The baker inside Studio, started with `--mui-bake`. |
| `src/core/Embedded.cpp`, `resources/embedded.qrc` | The example project and the license texts that are inside the program. |
| `tools/symtool.cpp` | Gives the names of the RGB565 library their prefix, and checks them. |
| `packaging/` | The scripts that build a static Qt and the release files, and the notices. |

## What to remember

- The canvas runs the real library and the real runtime on your document. It differs from a
  device in color depth, in dialogs that are drawn open, and in scripts that don't run.
- A screen is a tree of `Node` objects that mirrors its markup in the project file. Every edit is a command on
  the undo stack of that screen.
- The runtime's schema table gives the defaults, the ranges, and the events of each tag.
  Studio adds labels and groups, and hides what the runtime doesn't use.
- The theme colors the Studio window. The screen style is part of the project and colors your
  screens.

## Regenerate the pictures

The pictures in `docs/images` come from the real window. After you build
Studio, run:

```powershell
powershell -File docs\screenshots.ps1
```

The script is for Windows. It opens the thermostat example three times with the options `--theme`,
`--select`, `--script`, and `--size`, and saves each window with `--grab`.
Close other Studio windows first, and keep the desktop at 100% scaling so that
the pictures keep their size.
