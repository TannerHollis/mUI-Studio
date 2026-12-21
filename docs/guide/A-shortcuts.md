# Keyboard and mouse reference

This page lists the keys and the mouse actions of mUI Studio, grouped by the
part of the window that they work in. It is taken from the source code: the menu commands from
`src/ui/MainWindow.cpp`, the canvas from `DesignCanvas.cpp`, and the script editor from
`ScriptEdit.cpp`, `ScriptAssist.cpp`, and `ScriptFindBar.cpp`. For what each command does, see
the [mUI Studio user guide](01-get-started.md), and for how Studio works, see
[How Studio works](11-how-studio-works.md). The keys were checked on Windows only. On macOS, Qt uses **Command** where
a table says **Ctrl**.

The menu shortcuts belong to the whole window. The tables name the places where a panel keeps
a key for itself. Every menu command is also in the command palette.

## Files and projects

The following table lists the commands of the **File** menu.

| Action | Menu command | Shortcut |
| --- | --- | --- |
| Start an untitled project | **File > New Project** | Ctrl+N |
| Open a project | **File > Open Project** | Ctrl+O |
| Open one of the last projects | **File > Open Recent** | None |
| Save the project and its screens. An untitled project asks for a folder. | **File > Save** | Ctrl+S |
| Copy the project to another folder | **File > Save Project As** | Ctrl+Shift+S |
| Close Studio | **File > Exit** | Alt+F4 |

## Editing

The following table lists the commands of the **Edit** menu that change the screen.

| Action | Menu command | Shortcut |
| --- | --- | --- |
| Undo | **Edit > Undo** | Ctrl+Z |
| Redo | **Edit > Redo** | Ctrl+Y |
| Cut | **Edit > Cut** | Ctrl+X |
| Copy | **Edit > Copy** | Ctrl+C |
| Paste | **Edit > Paste** | Ctrl+V |
| Duplicate the selection | **Edit > Duplicate** | Ctrl+D |
| Delete the selection | **Edit > Delete** | Delete |

Undo and redo act on one history at a time: the screen that you see, or the project settings.
The history that changed last is the active one, and so is the one whose part of the window you
click.

## Selection and moving

The following table lists the keys that select, move, and resize elements. The arrow keys and
Esc work when the canvas has the keyboard focus. Click the canvas to give it the focus.

| Action | Shortcut |
| --- | --- |
| Select all the elements in the same container as the primary element | Ctrl+A (**Edit > Select All**) |
| Select every element on the screen | Ctrl+Shift+A (**Edit > Select All on the Screen**) |
| Cancel a drag, a rubber band, or a guide that you are dragging | Esc |
| Clear the selection, when you are not dragging | Esc |
| Move the selection by 1 pixel | Arrow keys |
| Move the selection by 10 pixels | Shift+arrow keys |
| Make the selection 1 pixel wider, narrower, taller, or shorter | Ctrl+arrow keys |
| The same, by 10 pixels | Ctrl+Shift+arrow keys |

In a row or a column, an arrow key moves the child one place along. In a grid, an arrow key
moves the child by one cell, and Ctrl and an arrow key changes its span.

## Arranging

The following table lists the commands of the **Arrange** menu. The align, distribute, size,
and parent commands are also on the arrange toolbar. The right-click menu of the canvas has
every command of the table except the two gap commands.

| Action | Menu command | Shortcut |
| --- | --- | --- |
| Align left | **Arrange > Align > Align Left** | Ctrl+Alt+L |
| Align centers, left to right | **Arrange > Align > Align Center** | Ctrl+Alt+H |
| Align right | **Arrange > Align > Align Right** | Ctrl+Alt+R |
| Align top | **Arrange > Align > Align Top** | Ctrl+Alt+T |
| Align centers, top to bottom | **Arrange > Align > Align Middle** | Ctrl+Alt+V |
| Align bottom | **Arrange > Align > Align Bottom** | Ctrl+Alt+B |
| Distribute horizontally | **Arrange > Distribute > Distribute Horizontally** | Ctrl+Alt+Shift+H |
| Distribute vertically | **Arrange > Distribute > Distribute Vertically** | Ctrl+Alt+Shift+V |
| Same width | **Arrange > Make Same Size > Same Width** | Ctrl+Alt+W |
| Same height | **Arrange > Make Same Size > Same Height** | Ctrl+Alt+E |
| Same size | **Arrange > Make Same Size > Same Size** | Ctrl+Alt+Z |
| Center in parent | **Arrange > In Parent > Center in Parent** | Ctrl+Alt+C |
| Fill width | **Arrange > In Parent > Fill Width** | Ctrl+Alt+I |
| Fill height | **Arrange > In Parent > Fill Height** | Ctrl+Alt+J |
| Fill parent | **Arrange > In Parent > Fill Parent** | Ctrl+Alt+F |
| Set the gap between elements | **Arrange > Set Gap Between (Horizontally)**, **(Vertically)** | None |
| Step and repeat | **Arrange > Step and Repeat** | Ctrl+Alt+D |
| Group | **Arrange > Group** | Ctrl+G |
| Ungroup | **Arrange > Ungroup** | Ctrl+Shift+G |
| Bring forward | **Arrange > Bring Forward** | Ctrl+] |
| Send backward | **Arrange > Send Backward** | Ctrl+[ |
| Bring to front | **Arrange > Bring to Front** | Ctrl+Shift+] |
| Send to back | **Arrange > Send to Back** | Ctrl+Shift+[ |

**Bring to Front** and **Send to Back** are also in the **Edit** menu.

> **Note:** While the keyboard focus is in the script editor, the editor keeps Ctrl+G and
> Ctrl+Shift+G for itself. Both open **Go to line** there, and neither groups or ungroups
> elements.

## View

The following table lists the commands of the **View** menu.

| Action | Menu command | Shortcut |
| --- | --- | --- |
| Turn snapping on or off | **View > Snap to Guides** | Ctrl+; |
| Show or hide the grid | **View > Show Grid** | Ctrl+' |
| Show or hide the rulers and guides | **View > Show Rulers and Guides** | Ctrl+Shift+R |
| Remove all the guides of the screen | **View > Clear Guides** | None |
| Choose the grid size | **View > Grid Size** | None |
| Zoom in | **View > Zoom In** | Ctrl+= |
| Zoom out | **View > Zoom Out** | Ctrl+- |
| Show at 100% | **View > Actual Size** | Ctrl+0 |
| Fit the screen to the window | **View > Fit to Window** | Ctrl+Shift+0 |
| Choose the theme of Studio | **View > Theme** | None |
| Open the command palette | **View > Command Palette** | Ctrl+Shift+P |
| Put every panel back | **View > Reset Layout** | None |

The **View** menu also shows or hides each panel. Those commands have no shortcut.

The zoom commands and the zoom box of the toolbar step through 100%, 200%, 300%, 400%, 600%,
and 800%. The mouse wheel goes two steps further, to 1200% and 1600%.

In the command palette, type part of a command's name. Press the Up and Down arrow keys to
choose a command, and Enter to run it.

## Project and build

The following table lists the commands of the **Project** menu that have a shortcut.

| Action | Menu command | Shortcut |
| --- | --- | --- |
| Bake the fonts, images, and data into the memories | **Project > Build Resources** | F7 |
| Build the bundle | **Project > Build Bundle** | Shift+F7 |
| Export C code | **Project > Export C Code** | F8 |

The other commands of the menu have no shortcut: **Add New Screen**,
**Add Resource**, **Test Board Events**, **Global Script**, and **Project Properties**.

## Properties panel and Project Explorer

The following table lists the keys that work inside these two panels.

| Where | Action | Shortcut |
| --- | --- | --- |
| A property box | Reset the property to its default | Ctrl+Backspace |
| A group name in the **Properties** panel | Open or close the group | Space or Enter |
| A group name in the **Properties** panel | Open the group, close the group | Right arrow, Left arrow |
| A script in the **Project Explorer** | Rename the script | F2 |
| A script in the **Project Explorer** | Remove the script | Delete |

> **Note:** While a script is selected in the **Project Explorer** and the panel has the
> keyboard focus, Delete removes the script and not the element that is selected on the canvas.

## Script editor

The following table lists the keys of the script editor. They work in the **Script** panel and
in the **Global Script** dialog.

| Action | Shortcut |
| --- | --- |
| Switch between a screen and its script | F4 |
| Show the completion list | Ctrl+Space |
| Move in the completion list by one row | Up arrow, Down arrow |
| Move in the completion list by seven rows | Page Up, Page Down |
| Accept a completion | Tab or Enter |
| Close the completion list | Esc |
| Find | Ctrl+F |
| Find and replace | Ctrl+H |
| Next match, previous match | F3, Shift+F3 |
| Go to line | Ctrl+G |
| Close the find bar | Esc |
| Indent to the next stop, or indent the selected lines | Tab |
| Unindent the line or the selected lines | Shift+Tab |
| In the indent of a line, go back to the last stop | Backspace |
| Between an empty pair of brackets or quotes, delete both | Backspace |

An indent is four spaces. The list also opens while you type a name, a dot, or a quote.

The following table lists the keys that work while the cursor is in a box of the find bar.

| Box | Action | Shortcut |
| --- | --- | --- |
| **Find** | Next match, previous match | Enter, Shift+Enter |
| **Replace with** | Replace this match | Enter |
| **Go to line** | Go to the line | Enter |
| Any box | Close the bar and go back to the text | Esc |

The mouse does the following in the script editor:

- To select a whole line, click its line number.
- To read a problem, hover over a line that has one.
- To read help for a function, a member, or a keyword, hover over the word.

## Mouse actions on the canvas

The following table lists what the mouse does on the canvas.

| Action | Mouse |
| --- | --- |
| Select an element | Click it. |
| Add an element to the selection, or take it out | Shift+click or Ctrl+click it. |
| Select the screen itself | Click an empty part of the screen. |
| Select every element that a rectangle touches | Drag from an empty part of the screen. |
| Add what the rectangle touches to the selection | Hold Shift or Ctrl while you start the drag. |
| Move the selection | Drag one of the selected elements. |
| Move along one axis only | Hold Shift while you drag. |
| Resize the selected element | Drag one of its eight handles. |
| Move or resize without snapping | Hold Alt while you drag. |
| Move a child of a row or a column to another place | Drag it along its container. |
| Open the menu of the arrange commands | Right-click. If the element under the pointer isn't selected, the click selects it first. |
| Zoom in or out | Hold Ctrl and turn the wheel. |
| Scroll the canvas | Turn the wheel. |
| Add a guide | Drag from the top ruler or the left ruler onto the screen. |
| Move a guide | Drag it. |
| Remove a guide | Drag it off the screen or back onto a ruler. |
| Read why an element has a badge | Hover over the badge. |

The following table lists the mouse actions that start outside the canvas.

| Action | Mouse |
| --- | --- |
| Add an element at a place on the screen | Drag it from the **Toolbox** and drop it. In a row, column, or grid, a line shows where it lands. |
| Add an element to the selected container, or to the screen | Double-click it in the **Toolbox**. |
| Open a screen | Double-click it in the **Project Explorer**. |
| Edit a script of a screen | Click it in the **Project Explorer**. |
| Move an element to another parent or another place | Drag its row in the **Document Outline**. |
| Open a project | Drop its `.muiproj` file on the window. |
