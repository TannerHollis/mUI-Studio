# mUI Studio user guide

<img src="../resources/icon/mui-studio.svg" width="96" alt="The mUI Studio icon">

mUI Studio is an editor for mUI screens. You place elements on a canvas that
draws with the same library that runs on your device, write scripts, and export
the result as C code or as a bundle for the runtime.

![The Studio window with a thermostat screen open and a slider selected](images/window-dark.png)

This guide takes you from a new build to a working export. For the details of
the C export, see [Export a project as C code](../EXPORT.md). For the runtime,
see [Runtime](https://github.com/TannerHollis/mUI/blob/v0.2.0/docs/RUNTIME.md). For the script language and the tags,
see the [script language reference](https://github.com/TannerHollis/mUI/blob/v0.2.0/docs/RUNTIME_LANGUAGE.md) and the
[tags and attributes reference](https://github.com/TannerHollis/mUI/blob/v0.2.0/docs/RUNTIME_TAGS.md).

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

Studio fetches the mUI library and runtime with CMake. The tag that it fetches,
`v0.2.0`, doesn't exist yet, so until it does, point the build at a local checkout of
mUI: set `CMAKE_EXTRA` to `-DFETCHCONTENT_SOURCE_DIR_MUI=<path to mUI>`.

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

## The window

| Area | What it does |
| --- | --- |
| **Toolbox** (left) | Elements to drag onto the canvas, in the groups Common, Containers, and Layout. |
| **Project Explorer** (left) | The screens and resources of the project. Double-click a screen to open it. |
| **Canvas** (center) | The screen, drawn with the library, or a script. Each screen and each script has a tab. |
| **Document Outline** (right) | The tree of elements. Select a row to select the element. |
| **Properties** (right) | The properties of the selected element, in groups. Hover over a name for help. |
| **Build Output, Styles** (bottom) | The memory map and build messages, and the style rules of the screen. |

Every panel is a dock. Drag a title bar to move it, and use the **View** menu
to show or hide it. To find any command, press Ctrl+Shift+P and type part of its
name.

Studio opens where you left it: the position, the size, whether it was maximized,
and where the panels are. If the saved place is smaller than 640 by 400, is
larger than the screen, or is off every screen (for example after you unplug a
monitor), Studio opens centered on the first screen at 80% of it instead, and at
least 1280 by 800 where the screen allows. To put the panels back where they
start, choose **View > Reset Layout**.

## Create a project

A project holds your screens, your scripts, your fonts and images, and a
description of the hardware that they run on. Studio always has a project open,
and every screen belongs to one. The project is one file, `.muiproj`, which
holds all its screens. Scripts that every screen shares, fonts, and images are
files of their own, next to it.

When Studio starts, it opens an untitled project with one empty screen,
`main`, and the root script.

1. Choose **File > New Project** (Ctrl+N), or keep the untitled project that
   Studio started with.
2. In the **Project Properties** dialog, go to the **Display** tab and set the
   width, the height, and the color format of your display. The canvas shows
   every screen at this size. To open the dialog again, choose **Project >
   Project Properties**.
3. On the **Memories** tab, add each memory that holds data: its kind (memory
   mapped, or external with a storage hook), its base address, and its size.
4. Choose **File > Save** (Ctrl+S), and pick a name and a folder. Studio writes
   the `.muiproj` file and the root script there. Save writes every screen.

Studio asks before it closes an untitled project that you changed. Building and
exporting also ask you to save it first, because they write next to the project.

To copy a project to another folder, choose **File > Save Project As**. Studio
doesn't write over other files that are already there.

### Open a project

Choose **File > Open Project** (Ctrl+O), drop a `.muiproj` file on the window, or
pass it as the argument when you start Studio. **File > Open Recent** lists the
last ten projects. A project that is no longer on disk shows in italics with
"(missing)"; choose it to remove it from the list, or choose **Clear Recent** to
empty the list.

A project from an older version lists a file for each screen. Studio opens it,
and the next save puts the screens in the project file. The old files stay where
they are, and Studio doesn't read them again.

If your display isn't 32-bit color, the status bar shows **preview**. The canvas
draws in 32-bit color and then reduces the colors, so a blended pixel can differ
by one step from the device. See
[Canvas and device differences](../EXPORT.md#canvas-and-device-differences).

## Design a screen

1. Choose **Project > Add New Screen**, or double-click a screen in the Project
   Explorer. To rename, duplicate, or remove a screen, right-click it there.
   Renaming a screen also changes each **Go to screen** that names it, but not
   scripts that name it. Undo brings back a removed screen. Closing a tab keeps
   the screen's changes until you save or close the project.
2. Drag an element from the toolbox onto the canvas. Click an element to select
   it.
3. Move the element by dragging it. Drag a handle to resize it. Press the arrow
   keys to move it by 1 pixel, or Shift and an arrow key to move it by 10.
4. Edit the properties in the **Properties** panel. For what the panel shows,
   see [Edit properties](#edit-properties).
5. Press Ctrl+Z to undo any step. Undo covers every change in the window,
   including edits in the script and style panels. Each screen has its own
   history, and Ctrl+Z acts on the screen that you see.

To zoom, press Ctrl and turn the mouse wheel, or choose **View > Zoom In**. To
see the whole screen, choose **View > Fit to Window** (Ctrl+Shift+0).

An element that uses an image or a font that Studio is still building, or that
failed to build, shows a badge. Hover over the badge to read why.

### Name an element

Give an element a **Name** (the `id` attribute) if a script or your C code
refers to it. An id can contain letters, digits, and underscores. In C, the
element becomes a pointer such as `ui_main_title`. Each name is for one element.
If another element has the same name, the **Name** row turns amber.

### Select more than one element

- Shift+click or Ctrl+click an element to add it to the selection, or to take it
  out.
- Drag on an empty part of the screen to draw a rubber band. Every element that
  the band touches joins the selection. Hold Shift or Ctrl to keep what you had.
- Press Ctrl+A to select all the elements in the same container as the primary
  element. Press Ctrl+Shift+A to select every element on the screen.
- Click an empty part of the screen to select the screen itself. Press Esc to clear
  the selection.

The first element that you select is the *primary*. Commands that copy a size
use it as the model. Dragging, the arrow keys, Delete, and the commands in the **Arrange** menu act on
the whole selection, and so do Cut, Copy, Duplicate, and Paste. The **Properties**
panel shows the rows that every selected element has. A value that differs
shows "(mixed)" on its label, and its box is blank with "(mixed)" in it. What you
type applies to every selected element in one undo step. The status bar shows how many are selected.

### Resize and move with the keyboard

| Keys | What they do |
| --- | --- |
| Arrow keys | Move by 1 pixel. In a row, move the child one place along. In a grid, move it one cell. |
| Shift+arrow keys | Move by 10 pixels. |
| Ctrl+arrow keys | Make the element 1 pixel wider or taller (or narrower or shorter). In a grid, change the span by 1. |
| Ctrl+Shift+arrow keys | The same, by 10 pixels. |

### Snap and guides

While you drag an element or one of its handles, it jumps to a line when it is
near one:

- The edges and centers of its neighbors.
- The edges and center of its parent, and the inside edges of the parent's
  padding.
- Your guides.
- The grid, when it shows. A neighbor or the parent wins over the grid.

A line shows what the element snapped to, and a small label shows
the distance to the nearest neighbor on each side. The reach of a snap is 6
pixels *on the screen*, so it gets smaller in design pixels as you zoom in.

| To do this | Do this |
| --- | --- |
| Turn snapping on or off | **View > Snap to Guides** (Ctrl+;). Studio remembers the choice. |
| Drag once without snapping | Hold Alt while you drag. |
| Keep to one axis | Hold Shift while you drag. |
| Show the grid | **View > Show Grid** (Ctrl+'). Choose the size in **View > Grid Size**: 4, 8, 10, 16, or 32 pixels. |
| Show or hide the rulers | **View > Show Rulers and Guides** (Ctrl+Shift+R). |
| Add a guide | Drag from the top ruler (a horizontal guide) or the left ruler (a vertical one) onto the screen. |
| Move a guide | Drag it. |
| Remove a guide | Drag it back onto a ruler or off the screen, or choose **View > Clear Guides** for all of them. |

Guides belong to the screen, and Studio saves them in the project file. They are
never in the screen's markup or in an export, and neither is the grid.

### Arrange elements

The **Arrange** menu, the toolbar, and the right-click menu on the canvas have the
same commands. A command is dimmed when it can't apply to the selection.

| Command | Shortcut | What it does |
| --- | --- | --- |
| Align Left, Center, Right | Ctrl+Alt+L, Ctrl+Alt+H, Ctrl+Alt+R | Lines the elements up on their left edges, on their centers (left to right), or on their right edges. One element lines up with its parent. |
| Align Top, Middle, Bottom | Ctrl+Alt+T, Ctrl+Alt+V, Ctrl+Alt+B | The same, from top to bottom. |
| Distribute Horizontally, Vertically | Ctrl+Alt+Shift+H, Ctrl+Alt+Shift+V | Makes the gaps between three or more elements equal. The two at the ends stay. |
| Same Width, Same Height, Same Size | Ctrl+Alt+W, Ctrl+Alt+E, Ctrl+Alt+Z | Gives every element the size of the primary one. |
| Center in Parent | Ctrl+Alt+C | Puts each element in the middle of its own parent. |
| Fill Width, Fill Height, Fill Parent | Ctrl+Alt+I, Ctrl+Alt+J, Ctrl+Alt+F | Gives each element the left edge and width, the top edge and height, or the whole rectangle of its own parent. |
| Set Gap Between | (menu only) | Asks for a number of pixels, and lays two or more elements one after another, in the order they have now, with that gap. The first one stays. A negative gap makes them overlap. |
| Step and Repeat | Ctrl+Alt+D | Copies the selection a number of times. Each copy is a step further across and down than the one before. The copies keep their own ids (`b2`, `b3`, and so on), and they are the new selection. |
| Group, Ungroup | Ctrl+G, Ctrl+Shift+G | Group puts the selected elements in a panel that draws nothing (`bg="none"`), named `group1`, `group2`, and so on, at the box around them. Each element keeps its place on the screen, and its `x` and `y` are now from the corner of the group. A selected group has a dashed outline. Ungroup takes the elements out and removes the panel. If the group has a class, a name that you chose, or a handler, Studio asks first. Elements of a row, column, or grid can't be grouped, because the container places them. A value in percent stays a percent, of the group. If the group's size is not a whole percent, it can move the element by a pixel, and the status bar says so. |
| Bring Forward, Send Backward | Ctrl+], Ctrl+[ | Moves the selection one place later or earlier among its siblings. A later element covers an earlier one. |
| Bring to Front, Send to Back | Ctrl+Shift+], Ctrl+Shift+[ | Moves the selection to the end or to the start. |

Each command is one undo step, even when it changes many elements. Align,
distribute, and the parent commands work on the *free* elements, the ones that you
place with `x` and `y`. They write numbers, in pixels, relative to the parent.
The screen has no anchors, so an element keeps its numbers if the screen is
another size.

The children of a row, column, or grid have no `x` and `y`, because their container
places them. For them, Align and Distribute change the container instead:

| Container | Align Left, Center, Right | Align Top, Middle, Bottom | Distribute |
| --- | --- | --- | --- |
| Row | Sets `justify` on the row to `start`, `center`, or `end`. | Sets `align` on the row to `start`, `center`, or `end`. | Horizontally sets `justify="between"`. |
| Column | Sets `align` on the column. | Sets `justify` on the column. | Vertically sets `justify="between"`. |
| Grid | Sets `cell` on each selected child to the left, center, or right of its cell. It also writes `row` and `col` (0 when missing), because the runtime ignores `cell` on a child that has neither. | The same, for the top, middle, or bottom of the cell. | None. |

Same size and the parent commands do nothing to the children of a row, column, or
grid. Bring Forward and Send Backward move a child one place along its container.

### Duplicate and copy

Press Ctrl+D to duplicate the selected elements, each next to its original. Press
Ctrl+C and Ctrl+V to copy and paste the selection. Elements that sit inside
another selected element are copied once, with it. Each paste goes a little
further down and right than the one before. Use **Arrange > Step and Repeat**
to make a row of copies in one step.

### Edit properties

The **Properties** panel shows the selected element. The top line gives its name
and its type. The box under it filters the rows: type part of a label, or of the
attribute name in the file (`border-c` finds **Border color**). Studio hides the
groups that have no match and opens the groups that you closed, only while you
search. Clear the box to see every row again.

The rows are in groups: **Design** (name and class), **Layout** (position and
size), **Children** (how a row, column, or grid places its children),
**Appearance**, **Text**, **Data**, **Behavior**, and **Events**. Click a group
name to close or open it. A closed group shows how many values you have set in
it. Studio remembers which groups are closed. To close or open all of them,
right-click the panel.

A row tells you where its value comes from:

| What you see | What it means |
| --- | --- |
| A bold name, and a reset button (â†º) at the end of the row | The file sets this value. |
| A dim name and value | The file doesn't set it. The element gets the default, or a value from a style rule or from a container. |
| An amber name and border | The file sets a value that the runtime limits, such as a size below 0, or a number above the largest that the runtime reads. The hint says what the runtime does. |
| A hint that says "Elements inside it use this" | The element is a container, and its children use this value unless they set their own. |

Click the reset button, press Ctrl+Backspace in the box, or right-click the
name and choose **Reset to default** to take the value out of the file, so that
the default applies again. This is one undo step. Hover over a name for what the value does
and for its default and range.

Studio shows only what the runtime uses for the element. A label has no
**Background**, for example, and a label sends no events, so it has no **On
click**. The table "What a tag draws" in the
[tags reference](https://github.com/TannerHollis/mUI/blob/v0.2.0/docs/RUNTIME_TAGS.md) says which style attributes each tag
uses. **Go to screen** and
**Go back** are only for elements that send a click, a button and a dialog. Studio
never removes a value from the file when it hides a row. A line at the end of the
panel, "Also set in the file", lists the values that the panel hides. Right-click
that line and choose **Remove these from the file** to delete them in one undo
step.

#### Units and numbers

- The boxes for **Left**, **Top**, **Width**, and **Height** take a number of
  pixels (`40`) or a percent of the parent (`50%`). A dim "px" shows at the end of
  the box while the value is in pixels.
- Corner radius, border, shadow, gap, padding, and margin are in pixels, and the box
  says so.
- **Opacity** is a number from 0 to 255, and the box shows the percent next to it:
  `120  (47%)`. You can type `50%` too, which Studio writes as 128.
- A color is a name such as `red`, or `#rgb` or `#rrggbb`. A box with text that is not
  a color turns red, and the element keeps the last good color.

#### Lists

Some values are lists. Studio gives them a list editor with buttons to add (+),
remove (âˆ’), and move a row up or down (â–² and â–¼). Double-click a row to change it.

- **Row heights** and **Column widths** of a grid. A row is a number of pixels, such
  as `28`, or shares of the space that is left, such as `1fr`. The runtime reads
  at most 16 rows or columns. A row that the runtime can't read turns red, and the
  attribute keeps the last good list.
- **Buttons** of a dialog, up to 6 names, and 95 characters in all. A name can't
  contain a comma.
- **Tabs** of a tab view. Each row is a `tab` element. Add, remove, and move them
  here, and the elements inside them go with them.

## Lay out elements

By default, you place an element with a position and a size. For a layout that
adapts, use a layout element from the **Layout** group of the toolbox:

- A **Row** places its children from left to right.
- A **Column** places its children from top to bottom.
- A **Grid** places its children in cells that you define with `rows` and
  `cols`.

Inside a row or a column, a child has no **Left** and **Top**. Studio shows
**Grow**, **Margin**, and **Align self** instead. Inside a grid, a child has **Row**,
**Col**, **Row span**, **Col span**, and **Cell**.

For the rules that the runtime follows, see [Lay out a document](https://github.com/TannerHollis/mUI/blob/v0.2.0/docs/RUNTIME_TAGS.md#lay-out-a-document).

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

For the rules that the runtime accepts, see [Style a document](https://github.com/TannerHollis/mUI/blob/v0.2.0/docs/RUNTIME.md#style-a-document).

A rule can set `bg`, `color`, `radius`, `border`, `border-color`, and `shadow`.
An attribute on the element itself wins over a rule. The panel names the rules
that the runtime would skip, such as a selector that isn't a tag or a class, and
a property that a rule can't set. The canvas applies your rules as you type.

## Write a script

Scripts are in muis, a small language like C. The [script language
reference](https://github.com/TannerHollis/mUI/blob/v0.2.0/docs/SCRIPT_LANGUAGE_DESIGN.md) describes it.

1. Right-click a screen in the Project Explorer and choose **Add Script**, or
   press F4 on a screen that has no script. The script opens in a tab next to
   its screen.
2. Write functions. A function that an element names in `onclick` takes nothing,
   or the element, such as `button *who`.
3. Press Ctrl+Space, or start typing, to see what you can write at the cursor.
   Studio lists variables, functions, and the elements of your screen with their
   members. Inside `template("`, it lists your templates.

![The script editor, with the script of the thermostat screen](images/script-editor.png)

The editor underlines problems as you type.

A new script of a screen starts with banners for its sections: Screen state, Open
and close (`on_open()` and `on_close()`), Event handlers, Helpers, and Templates.
A new script of a template has one section, Parts and handlers. It says that the
script holds functions only, and how a part's `id` and the template's name work
there. Each section has one example that compiles when you remove the two slashes. A second script of a screen starts
with one line. A script that is empty shows these sections when you open it, also
one that an older project has, and they are not a change to the project until you
type. A script that has only comments adds nothing to a build, so you can leave
the sections as they are. A script that has text is never touched. To add the
sections to it, right-click in the editor and choose **Insert Starter Sections**.
They go above your text as comments, and Undo takes them away. If you delete all
the text, the sections come back the next time the script opens.

A script is a tab in the same strip as the screens. Its name has braces before
it, such as `{ } script1 · main`, and a dot marks a change that you have not
saved. Double-click a script in the Project Explorer to open its tab, or to show
it if it is open. Drag a tab to reorder it, and close it with its X, which keeps
the script. Press F4 to switch between a screen and its script. Each script of a
screen uses the Undo history of that screen, because it is part of the screen.
Renaming or removing a script changes or closes its tab.

An older project can have a TinyScript script, which mUI no longer has. The
project opens, but **Build Bundle** and **Export C Code** name the screen and
stop. Rewrite the script in muis. Editing it in Studio makes it a muis script.

## Write the global script

**Project > Global Script** and **Project > Board Declarations** open two files
that all screens share, each in a tab, written in muis (see
[the language design](https://github.com/TannerHollis/mUI/blob/v0.2.0/docs/SCRIPT_LANGUAGE_DESIGN.md)):

- **Global script** (`global.muis`): variables and functions for every screen.
- **Board declarations** (`board.muis`): the functions that your firmware
  provides to scripts.

A new file starts with banners that mark where each kind of code goes, such as
`//====` lines with a title, one line about what goes there, and one example to
uncomment. Write your code under each banner. The global script has Constants and
settings, Shared variables, Shared functions, and Startup and timers. The board
declarations have Structs, Board functions, and Events. A call that does not
match a board declaration is a build error. Build Bundle and Export C Code write
`board_api.h` and `board_api.c` from the declarations. You fill in the
`board_<name>()` functions, and call `board_raise_<name>()` to raise an event. A
file that is empty shows the banners too, and they are not a change until you
type. A file that has text is never touched.

Studio underlines errors as you type. These tabs have their own Undo and Redo.
**Save** writes them next to the project file, and records their names in it.
Build Bundle, Export C Code, and Test Board Events write them first.

**Build Bundle** and **Export C Code** use these files, with the screen
scripts. The editor checks them as you type, and completes the names that
they declare, the elements of your screen, and their members. It colors the
language, and shows the parameters of the call that the cursor is in.

## Organize the scripts of a project

The **Project Explorer** lists the root script, and each screen with its
scripts under it.

- Double-click **Root script (global)** or **Board declarations** to edit them
  in a tab.
- Double-click a script of a screen to edit it in a tab.
- Right-click a screen to **Add Script**. A screen can have several scripts in
  the new language, and they share the screen's scope.
- Right-click a script to rename, remove, or move it. F2 renames, and Delete
  removes. Each change is one step that you can undo.

A script that you add here has the type `muis`. **Build Bundle** and **Export C
Code** include it.

## Design a template

A template is a piece of a screen that you design once, such as a row of a list.
It has a top element, usually a panel, and the elements that it holds.

1. Right-click in the Project Explorer, choose **Add New Template**, and type a
   name of one word, such as `Row`.
2. Design it on the canvas with the same tools as a screen. Keep exactly one top
   element. Names that you give to elements belong to the template, so two
   templates can each have an element called `title`.

To rename, duplicate, or delete a template, right-click it under **Templates**.
Undo brings a deleted template back. Studio saves templates in the project file.

### Add a copy of a template from a script

```c
Row *r = template("Row", list);
r.title.text = "Kitchen";
r.remove();
```

`template("Row", list)` adds a copy of the template `Row` as the last element of
`list`. Without `list`, the copy goes to the screen. A name after the copy, such
as `r.title`, is the element of that name in that copy. A template can have a
script of its own. It holds functions only, and `title` there means the part of
the copy where the event started. From your C code, add a copy with
`mui_rt_add()`.

**Test Events** shows the copies that a script adds. For the exported C code and
its limit of copies, see [Templates](../EXPORT.md#templates).

## Add fonts and images

A project keeps its fonts and images in the `assets` folder next to the
`.muiproj` file.

1. Choose **Project > Add Resource**.
2. Pick a font file or an image, give it a name, and choose the memory that
   holds it.
3. For a font, set the size, the bits per pixel, and the character ranges. For
   an image, choose the pixel type, and whether to compress it with run-length
   encoding.
4. Press F7 (**Project > Build Resources**).

Studio copies the file that you pick into `assets`. It doesn't write over a
file there: a different file with the same name gets a number.

You can also put files into `assets` yourself. The Project Explorer shows each
one that isn't a resource yet as **not set up**, and a build leaves it out and
warns you. Double-click it to set it up.

A `.png` file is an image and a `.ttf` or `.otf` file is a font. Any other file
is a **data** asset, which the build holds as it is. A script reads it by the
name of the resource, with `asset("name")` and the `asset_` functions, and the
editor completes the name and reports one that doesn't exist. **Test Board
Events** reads the file from your project.

Each data asset is followed by its CRC-32. In a bundle, data has its own
section, which you can put in a memory of its own.

In the C export, the memory of the resource decides where the asset goes:

- **Mapped** memory, which the CPU reads directly: a `const` array in
  `ui_assets.c`. To place it, define `UI_DATA_<NAME>_SECTION`.
- **External** memory: the bytes are in the memory's `.bin` file, which you
  program into it, and `ui_assets.h` has `UI_DATA_<NAME>_ADDR` and
  `UI_DATA_<NAME>_SIZE`. Scripts read it through `ui_port_read()`, as fonts and
  images are read.

**Build Resources** puts every data asset in the `.bin` file of its memory. In
`assets.h`, its size includes the 4 bytes of the CRC.

Compiled scripts are assets too. A bundle holds what every screen shares in one
entry and the code of each screen in its own, and the C export marks them with
`MUIS_CODE` and `MUIS_DATA`, which you can define to place them.

**Remove from Project** removes the resource, and keeps the file. A resource
whose file is gone shows **file missing**. A resource of an older project can
point to a file anywhere; it keeps working.

**Save Project As** copies the `assets` folder. Projects in the same folder
share it.

### Build output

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

### Build a screen bundle

A bundle holds the screens, scripts, fonts, and images in one place, and the runtime
finds each one by name. Use it in place of `assets.h`.

1. Choose **Project > Project Properties**, and open the **Output** tab.
2. In **Bundle**, choose one file, or one file for each section.
3. In **Bundle memory**, choose where you program the bundle. For a split bundle,
   you can give each section its own memory.
4. Press Shift+F7.

Studio writes the `bundle` folder inside the output folder:

| File | What it holds |
|---|---|
| `bin/ui.bin` | The whole bundle. |
| `bin/ui_table.bin`, `bin/ui_fonts.bin`, and so on | A split bundle, one file for each section. |
| `bin/ui_bundle.h` | The address and size of each file, and the names of the screens. |
| `bin/ui_bundle.c` | For a split bundle, the descriptor that you give to `mui_rt_set_bundle()`. |
| `bin/ui_storage.c` | For a memory that the CPU can't read, the storage driver that you fill in. Start it after `mui_init()`. Studio doesn't overwrite it. |
| `board_api.h`, `board_api.c` | If the project has board declarations, the functions that you write and the table that joins them to the scripts. |
| `c/ui_bundle_data.c`, `c/ui_bundle_data.h` | The same bundle as `const` arrays. To place an array, define its macro, such as `MUI_FONTS_SECTION`. |

The bundle starts at the base address of its memory, so don't also program the
`.bin` file that **Build Resources** (F7) writes for that memory.

The bundle holds each screen in compiled form, so the device doesn't parse text.
Studio compiles each screen against the target (the switches that are off, and the
limits that you set), through the compiler's own profile check, so a screen that the
firmware would refuse fails the build with its line. A board with lower limits
than the defaults needs them in the Target tab.

To run the scripts, build `rt/sc/mui_rt_sc.c`, `rt/sc/mui_sc_vm.c`, and
`rt/src/mui_rt_assets.c` into your firmware, and call `mui_rt_sc_start()` after `mui_rt_set_bundle()`.

The bundle has two limits:

- The runtime runs one script engine. If the bundle has scripts of type `muis`,
  scripts of other types don't run.
- The runtime doesn't look up fonts and images in the bundle by itself. Your
  resolver gets them with `mui_bundle_find()`.

### Read the memory map

The **Output** tab and the **Build Output** panel show a map of each memory: what
goes where, and how much is free. The map updates as you change a font, an
image, or a setting, so you see an overflow before you build.

## Test your board events

To see what your scripts do when the firmware raises an event, choose
**Project > Test Board Events**. Choose a screen and an event, type a value for
each parameter, and click **Raise Event**. For an array of numbers, put commas
between the values.

To test an **On click** script, choose the element in the same list, such as
**click: go**, and then click **Raise Event**. The list follows the screen, so
it offers the buttons of a copy of a template that a script added.

The window shows the screen as the script leaves it, and lists the calls to your
board functions, the output of `print`, and each change of screen that the script
asks for. Variables keep their values until you click **Restart Screen**.

A test differs from the device in these ways:

- Board functions do nothing, and each returns 0.
- Timers don't run, and the screen doesn't change.
- An animation shows where it ends.
- You can't raise an event that takes a struct, or test a project whose board
  functions take one.

## Choose the style of your screens

Choose **Project > Project Properties**, open the **Display** tab, and set
**Screen style** to **Dark**, **Light**, **Black and white**, **mUI Light**, or
**mUI Dark**. The canvas draws with it, and the C export sets it in `ui_init()`.
A program that loads a bundle sets the style itself, with the matching
`mui_style_...()` function.

## Build for firmware without float

If your firmware has no floating-point code, clear **Scripts can use float** on
the **Display** tab of **Project > Project Properties**, and build the firmware
with `MUI_SC_FLOAT=0`. A script that uses `float` then fails in the editor, in
**Test Board Events**, and in **Build Bundle** and **Export C Code**, with the
line of the first `float`. The setting saves in the project file as
`<target float="false"/>`.

## Set what your board supports

Say what your board can do, and Studio keeps your screens and scripts inside it.
Choose **Project > Target**. A new project opens **Project Properties** on its
own, and **Target** is the last tab.

![The Target tab with the Standard preset](images/target-tab.png)

1. Choose a starting point: **Minimal** (labels, buttons, and simple controls, handled in C, with no
   scripts, pages, or animation), **Standard** (scripts with whole numbers, pages,
   and the common widgets), or **Full** (every widget and feature). A project that you never set is Full.
   Or choose **Match my firmware…** and pick your firmware's config header, a
   file of compiler options such as `-DMUI_USE_CHART=0`, or a report with lines
   such as `MUI_CFG_SHADOW = 0`. Whatever is set to 0 is cleared, and what the file
   does not mention stays on. Studio only reads the file.
2. Clear what your board does not have or what you do not want. The list has
   widgets, drawing features, runtime features, and script features, with the
   flash that leaving each one out saves. A preset is the runtime's own, and the tab
   shows what the runtime measured for it (flash and RAM of a test firmware on a
   Cortex-M0+, without the memory blocks). The sizes next to the items, and the total of a
   profile of your own, are sums, so they are estimates. Clearing an item also clears what needs
   it, such as the border when you clear styles, and a combo box when you clear
   list boxes. The total is an estimate, because items that share code save a bit
   less.
3. Choose the **Memory profile**: where the memory of each feature comes from. There
   are five features: the screen (widgets, records, and template copies), the image
   rows, the display band, the storage buffer, and the script block. A feature is
   **Static**, a block of a size that you set when you build, or **Allocator**, from
   your allocator (`malloc()` on a PC). **Standard**, the default, allocates the
   screen and the image rows and makes the rest static. **Constrained** makes every
   feature static, for a board with no heap. **Everything dynamic** allocates every
   feature. Change a row of the table to differ from the profile, and type a size
   to replace the one that the build report computes. The choice is saved in the
   project, and **Export C Code** writes it to `config.h` (see
   [Memory](../EXPORT.md#memory)). A project from an older Studio, with a Pool,
   Heap, or Arena mode, opens as the closest profile, and the build report says so.
4. Set limits if you want them: the most screens, and the most elements on a
   screen. Below them is the table of the runtime's own limits (tabs of a tab view,
   tracks of a grid, how deep elements nest, timers, and more), each with its
   default. Type the value that your firmware is built with. Studio checks the ones
   that it can see in a screen (tabs, grid tracks, nesting, bytes of an `id`, and
   chart series), and the **Checked** column says where the others take effect. The **RAM each**
   column gives the bytes of RAM that one more unit of a limit takes on a 32-bit
   board, such as 36 for a timer and 44 for an animation, so a small board can
   lower the limits that cost the most. A line under the table adds up what the
   limits that you lowered give back.

What is cleared is out of reach. The Toolbox shows the widget dimmed, and its tooltip
says why. The Properties panel has no row for an attribute that needs a cleared
feature, such as `shadow`. A style rule that sets one is a problem. **Build
Bundle** and **Export C Code** stop with the screen and the widget or feature that
the target leaves out, and with a limit that the project passes. The tab lists these
places before you accept. Nothing is deleted: the file keeps the values, and you
can turn the item on again.

The build log says what the target is and how much it saves. In the C export,
`config.h` repeats it in a comment, and sets the switches for what the screens use.
The target saves in the project file as `<target>`. Studio does not write the
firmware's list of tags. It only keeps you inside what you chose.

Scripts follow the target too. If you clear a script feature, such as strings,
arrays, templates, timers, `animate()`, or `bind`, the first use in a script is an
error at its line, in the editor, in **Test Board Events**, and in the builds, with
the name of the switch. The float setting is the same box as on the **Display**
tab.

## See what the firmware needs

After **Build Bundle** or **Export C Code** succeeds, the build log lists what the
firmware must have for your screens, templates, and scripts. It reads what the
runtime records when it compiles them, so it matches what the device checks at load:

- The `mui_rt_tag_...` objects to pass to `mui_rt_register()`.
- The switches to leave on, such as `MUI_RT_SCRIPTS`, `MUI_RT_IDS`, and
  `MUI_CFG_ANIM`, with the ones that they need, and about how much flash leaving
  each out saves alone. The sizes are not a sum.
- The limits that the project exceeds, such as `MUI_RT_ITEMS_MAX`, when a list has
  more than 32 items.
- The image formats of your resources, such as `MUI_CFG_IMG_RLE`.
- Whether a script uses `float`.
- The memory of each feature (see below).

The log also gives the memory of the five features, for a 32-bit board. For a
feature that is **Static**, it gives the size to set in `MUI_RT_MEM_<FEATURE>_SIZE`.
For one that is **Allocator**, there is nothing to size, and it gives what the
project asks of your allocator.

- The screen: the largest screen counts, because the loader keeps one at a time. Its
  bytes are the document, each element's widget, its text, `id`, handlers, style,
  list rows, chart points, and the like, and 216 bytes of free list. The log says
  how many bytes each copy of a template adds, so add that for each copy that
  scripts can add at once.
- The image rows: what the largest image takes while it draws, by the rules of the
  library. A scaled image takes one more row, which Studio can't know, because the
  factor is in your code.
- The display band: the lines of the band times one line of the display. Studio
  assumes 16 lines and double buffering, as the `ui_port_display()` that it writes
  sets them, so the size is twice the band. With one buffer, halve it.
- The storage buffer, if the project has external memory, and the script block.
- The most bytes of strings that the loader reads of one element.

To check on the board, load your largest screen with its template copies and read
`mui_rt_mem_peak()`. A screen where one element has more than 288 bytes of strings
fails to compile, and the build log shows the line.

You choose what the firmware includes. Studio only tells you what the project
needs (and the target above can keep the project inside what you chose), so that a tag you left out is not a load error on the device. Export C Code
has no script image, so it finds the features of scripts by reading their text,
which can name one that a script does not use.

## The title bar

On Windows, Studio draws its own title bar, with the menus in it, in the colors of
the theme. It works as any other: drag it to move the window or to snap it,
double-click it to maximize, resize at the edges, and point at the maximize button
for the snap layouts of Windows 11. Dialogs have the same bar. The dialogs to open
and save files, and the color picker, belong to Windows and keep its frame. On
other systems, windows keep the title bar of the system, and the menu bar is
inside the window.

## Choose a theme

Choose **View > Theme**, and then **Follow System**, **Dark**, **Light**, **mUI Dark**, or
**mUI Light**. The mUI themes use the colors of the Studio icon.
Studio remembers your choice.

![The Studio window in the light theme, with a button selected](images/window-light.png)

## Keyboard shortcuts

On the canvas and in the menus:

| Action | Shortcut |
| --- | --- |
| New project, open project, save | Ctrl+N, Ctrl+O, Ctrl+S |
| Save project as | Ctrl+Shift+S |
| Undo, redo | Ctrl+Z, Ctrl+Y |
| Cut, copy, paste | Ctrl+X, Ctrl+C, Ctrl+V |
| Select all in the container, select all on the screen | Ctrl+A, Ctrl+Shift+A |
| Reset a property to its default (in its box) | Ctrl+Backspace |
| Duplicate | Ctrl+D |
| Delete | Delete |
| Add to the selection, or take out | Shift+click, Ctrl+click |
| Cancel a drag or a rubber band, or clear the selection | Esc |
| Move the selection by 1 or 10 pixels | Arrow keys, Shift+arrow keys |
| Change the size by 1 or 10 pixels | Ctrl+arrow keys, Ctrl+Shift+arrow keys |
| Drag without snapping, or keep to one axis | Hold Alt, hold Shift |
| Snap to guides, show the grid | Ctrl+;, Ctrl+' |
| Show the rulers and guides | Ctrl+Shift+R |
| Align left, center, right | Ctrl+Alt+L, Ctrl+Alt+H, Ctrl+Alt+R |
| Align top, middle, bottom | Ctrl+Alt+T, Ctrl+Alt+V, Ctrl+Alt+B |
| Distribute horizontally, vertically | Ctrl+Alt+Shift+H, Ctrl+Alt+Shift+V |
| Same width, same height, same size | Ctrl+Alt+W, Ctrl+Alt+E, Ctrl+Alt+Z |
| Center in parent | Ctrl+Alt+C |
| Fill width, fill height, fill parent | Ctrl+Alt+I, Ctrl+Alt+J, Ctrl+Alt+F |
| Step and repeat | Ctrl+Alt+D |
| Group, ungroup | Ctrl+G, Ctrl+Shift+G |
| Bring forward, send backward | Ctrl+], Ctrl+[ |
| Bring to front, send to back | Ctrl+Shift+], Ctrl+Shift+[ |
| Zoom in, zoom out | Ctrl+=, Ctrl+- |
| Actual size, fit to window | Ctrl+0, Ctrl+Shift+0 |
| Zoom with the mouse | Ctrl+wheel |
| Command palette | Ctrl+Shift+P |
| Switch between a screen and its script | F4 |
| Build resources | F7 |
| Build the screen bundle | Shift+F7 |
| Export C code | F8 |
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

The pictures in `docs/images` come from the real window. After you build
Studio, run:

```powershell
powershell -File docs\screenshots.ps1
```

The script is for Windows. It opens the thermostat example three times with the options `--theme`,
`--select`, `--script`, and `--size`, and saves each window with `--grab`.
Close other Studio windows first, and keep the desktop at 100% scaling so that
the pictures keep their size.

## Troubleshooting

**On Windows, the build says it can't find Visual Studio.** Install Visual Studio 2022 with
the **Desktop development with C++** workload. `build.bat` finds it with
`vswhere`.

**On Windows, Studio doesn't start, and Qt DLLs are missing.** Build with the default
`-DSTUDIO_DEPLOY_QT=ON`, which copies the DLLs next to the program, or add the
`bin` folder of your Qt kit to the `PATH`.

**The export stops with an error about a script.** The message names the file
and line. See
[Scripts in C](../EXPORT.md#scripts) for what the export supports.
