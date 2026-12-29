# Troubleshooting

**On Windows, the build says it can't find Visual Studio.** Install Visual Studio 2022 with
the **Desktop development with C++** workload. `build.bat` finds it with
`vswhere`.

**On Windows, Studio doesn't start, and Qt DLLs are missing.** This happens only to
a build with a shared Qt, which is what you use to develop Studio. Build with the default
`-DSTUDIO_DEPLOY_QT=ON`, which copies the DLLs next to the program, or add the
`bin` folder of your Qt kit to the `PATH`. The downloaded program is one file and needs no DLLs.

**On Linux, the downloaded Studio says "could not connect to display" or "no Qt platform plugin".**
The program opens its window through X11. On a Wayland desktop it needs XWayland,
which most desktops start by default. If the program also says that a library such
as `libxkbcommon-x11.so.0` is missing, install the package of your distribution
that has it, such as `libxkbcommon-x11-0`.

**The export stops with an error about a script.** The message names the file
and line. See
[Scripts in C](08-exported-code.md#scripts) for what the export supports.
