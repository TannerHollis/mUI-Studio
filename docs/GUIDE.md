# mgui Studio user guide

<img src="../resources/icon/mgui-studio.svg" width="96" alt="The mgui Studio icon">

mgui Studio is an editor for mgui screens. You place elements on a canvas that
draws with the same library that runs on your device, write scripts, and export
the result as C code or as documents for the runtime.

![The Studio window with a thermostat screen open and a slider selected](images/window-dark.png)

This guide takes you from a new build to a working export. For the details of
the C export, see [Export a project as C code](../EXPORT.md). For the document
format, see [Runtime](../../docs/RUNTIME.md). For the script language and the tags,
see the [script language reference](../../docs/RUNTIME_LANGUAGE.md) and the
[tags and attributes reference](../../docs/RUNTIME_TAGS.md).

## Before you begin

You need Windows, Visual Studio 2022 with the C++ workload, and Qt 6.9 for
MSVC 2022 64-bit. Studio also builds with Qt 6.5 or later.

## Build and start Studio

1. Open a command prompt in the `studio` folder.
2. If Qt isn't in `C:\Qt\6.9.0\msvc2022_64`, set `QT_DIR` to your Qt kit:

   ```bat
   set QT_DIR=D:\Qt\6.9.0\msvc2022_64
   ```

3. Run the build. It configures, builds, and runs the tests:

   ```bat
   build.bat
   ```

   The build ends with the line `STUDIO_OK`.
4. Start `out\studio\mgui-studio.exe`. The build copies the Qt DLLs next to it,
   so it starts with a double-click.

To open the example from the command line:

```bat
out\studio\mgui-studio.exe --project studio\examples\thermostat.mguiproj
```

## The window

| Area | What it does |
| --- | --- |
| **Toolbox** (left) | Elements to drag onto the canvas, in the groups Common, Containers, and Layout. |
| **Project Explorer** (left) | The screens and resources of the project. Double-click a screen to open it. |
| **Canvas** (center) | The screen, drawn with the library. Each screen has a tab. |
| **Document Outline** (right) | The tree of elements. Select a row to select the element. |
| **Properties** (right) | The properties of the selected element, in groups. Hover over a name for help. |
| **Build Output, Script, Styles** (bottom) | The memory map and build messages, the script of the screen, and its style rules. |

Every panel is a dock. Drag a title bar to move it, and use the **View** menu
to show or hide it. To find any command, press Ctrl+Shift+P and type part of its
name.

Studio remembers where you put the panels and the size of the window. To put
them back where they start, choose **View > Reset Layout**.

## Create a project

A project holds your screens, your fonts and images, and a description of the
hardware that they run on.

1. Choose **File > New Project** (Ctrl+Shift+N), and pick a name and a folder.
   Studio writes a `.mguiproj` file and an empty first screen, `main.xml`, next to
   it.
2. In the **Project Properties** dialog that opens, go to the **Display** tab and
   set the width, the height, and the color format of your display. The canvas
   shows every screen at this size.
3. On the **Memories** tab, add each memory that holds data: its kind (memory
   mapped, or external with a storage hook), its base address, and its size.
4. Choose **File > Save Project**.

To change these settings later, choose **Project > Project Properties**.

You can also start with **File > New** (Ctrl+N), which is an untitled project. Design
the first screen, and then choose **File > Save** (Ctrl+S). Studio asks for a name
for the project, writes the `.mguiproj` file, and saves the screen next to it as
`main.xml`.

The **File > Open** dialog lists projects first. To work on a single screen, open
its `.xml` file: choose "mgui documents" in the dialog, or drop the file on the
window. When you save it, Studio offers to make a project around it. It saves the
file as it is, and it doesn't change the file until you edit it. You can also
pass a `.mguiproj` file (or an `.xml` file) as the argument when you start
Studio, or drop either on the window.

If your display isn't 32-bit color, the status bar shows **preview**. The canvas
draws in 32-bit color and then reduces the colors, so a blended pixel can differ
by one step from the device. See
[Canvas and device differences](../EXPORT.md#canvas-and-device-differences).

## Design a screen

1. Choose **Project > Add New Screen**, or double-click a screen in the Project
   Explorer.
2. Drag an element from the toolbox onto the canvas. Click an element to select
   it.
3. Move the element by dragging it. Drag a handle to resize it. Press the arrow
   keys to move it by 1 pixel, or Shift and an arrow key to move it by 10.
4. Edit the properties in the **Properties** panel. A name in bold is a value
   that you have set. Clear a field to remove the value.
5. Press Ctrl+Z to undo any step. Undo covers every change in the window,
   including edits in the script and style panels.

To zoom, press Ctrl and turn the mouse wheel, or choose **View > Zoom In**. To
see the whole screen, choose **View > Fit to Window** (Ctrl+Shift+0).

An element that uses an image or a font that Studio is still building, or that
failed to build, shows a badge. Hover over the badge to read why.

### Name an element

Give an element a **Name** (the `id` attribute) if a script or your C code
refers to it. An id can contain letters, digits, and underscores. In C, the
element becomes a pointer such as `ui_main_title`.

## Lay out elements

By default, you place an element with a position and a size. For a layout that
adapts, use a layout element from the **Layout** group of the toolbox:

- A **Row** places its children from left to right.
- A **Column** places its children from top to bottom.
- A **Grid** places its children in cells that you define with `rows` and
  `cols`.

Inside a row or a column, a child has no **Left** and **Top**. Studio shows
**Grow**, **Margin**, and **Self** instead. Inside a grid, a child has **Row**,
**Col**, **Row span**, **Col span**, and **Cell**.

For the rules that the runtime follows, see [Lay out a document](../../docs/RUNTIME_TAGS.md#lay-out-a-document).

To reorder the children of a row or a column, drag a child along the row. A line
shows where it lands. To add an element at a specific place, drop it where you
want it. Resizing a child changes only its width and height.

## Style elements with rules

A style rule sets the look of every element that has a tag or a class. Rules
live in the `<style>` element of a screen.

1. Choose **View > Styles**, and then click **Add style rules**.
2. Write rules, one per block:

   ```text
   button { bg: #3e7cb1; color: #f5f7fa; radius: 6 }
   .dim { color: #7b8794 }
   ```

3. Select an element, and type a class name in its **Class** property. Studio
   suggests the classes that your rules define.

For the rules that the runtime accepts, see [Style a document](../../docs/RUNTIME.md#style-a-document).

A rule can set `bg`, `color`, `radius`, `border`, `border-color`, and `shadow`.
An attribute on the element itself wins over a rule. The panel names the rules
that the runtime would skip, such as a selector that isn't a tag or a class, and
a property that a rule can't set. The canvas applies your rules as you type.

## Write a script

A screen can have one script, in the language of the runtime. The
[script language reference](../../docs/RUNTIME_LANGUAGE.md) describes every
function and member.

1. Choose **View > Script**, and then click **Add a script**.
2. Write functions and statements. A function that an element names in
   `onclick` takes two parameters: the element and the event.
3. Press Ctrl+Space, or start typing, to see what you can write at the cursor.
   Studio lists variables, functions, the elements of your screen with their
   members, and events. Inside `find("`, it lists the ids of your screen.

![The script editor, with the script of the thermostat screen](images/script-editor.png)

The editor underlines problems as you type. It reports mistakes in the script
and the few things that the C export can't do, such as a template that the script
builds at run time. [What the export doesn't do](../EXPORT.md#what-the-export-doesnt-do)
lists them, with a way around each. A `find` for an id
on another screen of the project is reported too, because a script finds only
the elements of its own screen.

A script can attach a handler with `on`, keep numbers with `store`, add or
remove elements with `add`, `append`, `remove`, and `clear`, and keep a member in
step with an expression with `bind`. The C export supports all of them. For the rules, see [Attach a handler with `on`](../EXPORT.md#attach-a-handler-with-on),
[Keep numbers with `store`](../EXPORT.md#keep-numbers-with-store),
[Add and remove elements](../EXPORT.md#add-and-remove-elements), and
[Keep a member in step with `bind`](../EXPORT.md#keep-a-member-in-step-with-bind).

## Add fonts and images

1. Choose **Project > Add Resource**.
2. Pick a font file or an image, give it a name, and choose the memory that
   holds it.
3. For a font, set the size, the bits per pixel, and the character ranges. For
   an image, choose the pixel type, and whether to compress it with run-length
   encoding.
4. Press F7 (**Project > Build Resources**).

Studio builds each resource into a `.bin` file for its memory and writes
`assets.h` with the addresses. The **Build Output** panel shows how full each
memory is. If a memory is too small, the panel says by how much.

To use a resource, type its name in the **Font** or **Image** property of an
element.

## Export

Studio has two kinds of export.

### Export C code

Choose **Project > Export C Code** (F8). Studio writes the C files and the
`config.h` file to the `c` folder inside the output folder of the project. The
code needs no parser and no script interpreter on the device. For what you
compile and what you write yourself, see
[Export a project as C code](../EXPORT.md).

### Export documents for the runtime

If your program loads screens when it runs, store the screens as documents:

1. Choose **Project > Project Properties**, and open the **Output** tab.
2. In **Store screens as documents in**, choose the memory that holds them.
3. To save space, select **Compress the documents**. The decoder takes about 1,016
   bytes of flash, so compression pays off above about 2.9 KB of documents. See
   [Packed documents](../../docs/RUNTIME.md#packed-documents).
4. Press F7.

Studio writes the screens into the `.bin` file of that memory, and `assets.h`
gets the address and size of each one. For the format and for loading a
document, see [Compressed documents](../../docs/COMPRESSED_DOCUMENTS.md).

### Read the memory map

The **Output** tab and the **Build Output** panel show a map of each memory: what
goes where, and how much is free. The map updates as you change a font, an
image, or a setting, so you see an overflow before you build.

## Choose a theme

Choose **View > Theme**, and then **Follow System**, **Dark**, or **Light**.
Studio remembers your choice.

![The Studio window in the light theme, with a button selected](images/window-light.png)

## Keyboard shortcuts

| Action | Shortcut |
| --- | --- |
| New (untitled project), open (project or screen), save | Ctrl+N, Ctrl+O, Ctrl+S |
| Save as (asks for the project name when there is no project) | Ctrl+Shift+S |
| New project, open project | Ctrl+Shift+N, Ctrl+Shift+O |
| Undo, redo | Ctrl+Z, Ctrl+Y |
| Cut, copy, paste | Ctrl+X, Ctrl+C, Ctrl+V |
| Duplicate | Ctrl+D |
| Delete | Delete |
| Bring to front, send to back | Ctrl+Shift+], Ctrl+Shift+[ |
| Zoom in, zoom out | Ctrl+=, Ctrl+- |
| Actual size, fit to window | Ctrl+0, Ctrl+Shift+0 |
| Zoom with the mouse | Ctrl+wheel |
| Command palette | Ctrl+Shift+P |
| Build resources | F7 |
| Export C code | F8 |
| Move the selection by 1 or 10 pixels | Arrow keys, Shift+arrow keys |
| Cancel a drag, or clear the selection | Esc |
| Exit | Alt+F4 |

In the script editor:

| Action | Shortcut |
| --- | --- |
| Show completions | Ctrl+Space |
| Accept a completion | Tab or Enter |
| Close the list | Esc |
| Find, replace | Ctrl+F, Ctrl+H |
| Next match, previous match | F3, Shift+F3 |
| Go to line | Ctrl+G |
| Indent, unindent | Tab, Shift+Tab |

## Regenerate the pictures

The pictures in `studio/docs/images` come from the real window. After you build
Studio, run:

```powershell
powershell -File studio\docs\screenshots.ps1
```

The script opens the thermostat example three times with the options `--theme`,
`--select`, `--script`, and `--size`, and saves each window with `--grab`.
Close other Studio windows first, and keep the desktop at 100% scaling so that
the pictures keep their size.

## Troubleshooting

**The build says it can't find Visual Studio.** Install Visual Studio 2022 with
the **Desktop development with C++** workload. `build.bat` finds it with
`vswhere`.

**Studio doesn't start, and Qt DLLs are missing.** Build with the default
`-DSTUDIO_DEPLOY_QT=ON`, which copies the DLLs next to the program, or add the
`bin` folder of your Qt kit to the `PATH`.

**The export stops with an error about a script.** The message names the file
and line. See
[Scripts in C](../EXPORT.md#scripts-in-c) for what the export supports.
