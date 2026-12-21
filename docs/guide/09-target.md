# Fit your board

## Set what your board supports

Say what your board can do, and Studio keeps your screens and scripts inside it.
Choose **Project > Target**. A new project opens **Project Properties** on its
own, and **Target** is the last tab.

![The Target tab with the Standard preset](../images/target-tab.png)

1. Choose a starting point: **Minimal** (labels, buttons, and simple controls, handled in C, with no
   scripts, pages, or animation), **Standard** (scripts with whole numbers, pages,
   and the common widgets), or **Full** (every widget and feature). A project that you never set is Full.
   Or choose **Match my firmware…** and pick your firmware's config header, a
   file of compiler options such as `-DMUI_USE_CHART=0`, or a report with lines
   such as `MUI_USE_SHADOW = 0`. Whatever is set to 0 is cleared, and what the file
   does not mention stays on. Studio only reads the file.
2. Clear what your board does not have or what you do not want. The list has
   widgets and the features of the library, the runtime, and scripts, with the
   flash that leaving each one out saves. A preset is the runtime's own, and the tab
   shows what the runtime measured for it (flash and RAM of a test firmware on a
   Cortex-M0+, without the memory blocks). The sizes next to the items, and the total of a
   profile of your own, are sums, so they are estimates. Clearing an item also clears what needs
   it, such as the border when you clear styles, and a combo box when you clear
   list boxes. The total is an estimate, because items that share code save a bit
   less.
3. Choose the **Memory**: **Fixed buffers**, or **Your allocator** (`malloc()` on
   a PC). With fixed buffers, you can type a size for the screen, the image rows,
   the display lines, or the storage buffer to replace the one that the build report
   computes. The choice is saved in the project (see
   [Memory](08-exported-code.md#memory)).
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
`config.h` repeats it in a comment, and `mui_conf.h` sets the switches for what the screens use
and turns off what the target leaves out.
The target saves in the project file as `<target>`.

Scripts follow the target too. If you clear a script feature, such as strings,
arrays, templates, timers, `animate()`, or `bind`, the first use in a script is an
error at its line, in the editor, in **Test Board Events**, and in the builds, with
the name of the switch. The float setting is the same box as on the **Display**
tab.

## Build for firmware without float

If your firmware has no floating-point code, clear **Scripts can use float** on
the **Display** tab of **Project > Project Properties**, and build the firmware
with `MUI_USE_FLOAT=0`. A script that uses `float` then fails in the editor, in
**Test Board Events**, and in **Build Bundle** and **Export C Code**, with the
line of the first `float`. The setting saves in the project file as
`<target float="false"/>`.

## See what the firmware needs

After **Build Bundle** or **Export C Code** succeeds, the build log lists what the
firmware must have for your screens, templates, and scripts. It reads what the
runtime records when it compiles them, so it matches what the device checks at load:

- The elements that your screens use.
- The switches that they need, such as `MUI_USE_SCRIPTS` and `MUI_USE_ANIM`,
  and about how much flash leaving each out saves alone. The sizes are not a sum.
  `mui_conf.h` turns these on for you.
- The limits that the project exceeds, such as `MUI_MAX_ITEMS`, when a list has
  more than 32 items.
- Whether a script uses `float`.
- The memory of each need (see below).

The log gives the memory for a 32-bit board. With fixed buffers, it gives the size
of each buffer. With your allocator, it gives what the project asks of it.

- The screen: the largest screen counts, because the runtime loads one at a time.
  For a C export, the size includes room for 32 copies of the largest template. For
  a bundle, the log says how many bytes each copy adds.
- The image rows: what the largest image takes while it draws. A scaled image takes
  one more row, at the scaled width, which Studio can't know, because the factor is
  in your code.
- The display band: the lines of the band times one line of the display. Studio
  assumes 16 lines and double buffering, as the `ui_port_display()` that it writes
  sets them, so the size is twice the band. With one buffer, halve it.
- The storage buffer, if the project has external memory.
- For a bundle with scripts, the script memory.

A screen where one element has more than 288 bytes of strings fails to compile,
and the build log shows the line.

The C export has no script image, so it finds the features of scripts by reading
their text, which can name one that a script does not use.

