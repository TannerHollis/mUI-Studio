# Troubleshooting

## Troubleshooting

**On Windows, the build says it can't find Visual Studio.** Install Visual Studio 2022 with
the **Desktop development with C++** workload. `build.bat` finds it with
`vswhere`.

**On Windows, Studio doesn't start, and Qt DLLs are missing.** Build with the default
`-DSTUDIO_DEPLOY_QT=ON`, which copies the DLLs next to the program, or add the
`bin` folder of your Qt kit to the `PATH`.

**The export stops with an error about a script.** The message names the file
and line. See
[Scripts in C](08-exported-code.md#scripts) for what the export supports.
