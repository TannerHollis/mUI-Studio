# Scripts

## Write a script

Scripts are in muis, a small language like C. The [script language
reference](https://github.com/TannerHollis/mUI/blob/HEAD/docs/SCRIPT_LANGUAGE_DESIGN.md) describes it.

1. Right-click a screen in the Project Explorer and choose **Add Script**, or
   press F4 on a screen that has no script. The script opens in a tab next to
   its screen.
2. Write functions. A function that an element names in `onclick` takes nothing,
   or the element, such as `button *who`.
3. Press Ctrl+Space, or start typing, to see what you can write at the cursor.
   Studio lists variables, functions, and the elements of your screen with their
   members. Inside `template("`, it lists your templates.

![The script editor, with the script of the thermostat screen](../images/script-editor.png)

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
[the language design](https://github.com/TannerHollis/mUI/blob/HEAD/docs/SCRIPT_LANGUAGE_DESIGN.md)):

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
