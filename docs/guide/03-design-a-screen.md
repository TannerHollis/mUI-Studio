# Design a screen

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
[tags reference](https://github.com/TannerHollis/mUI/blob/HEAD/docs/RUNTIME_TAGS.md) says which style attributes each tag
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
