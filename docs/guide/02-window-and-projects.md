# The window and projects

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

![The Studio window in the light theme, with a button selected](../images/window-light.png)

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
[Canvas and device differences](08-exported-code.md#canvas-and-device-differences).
