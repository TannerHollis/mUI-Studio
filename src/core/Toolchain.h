// Finds a C compiler for "Check against device", which builds the exported code and runs it.
//
// Studio never bundles a compiler and never needs one for anything else, so a missing compiler only turns this one
// command off. The search goes in this order, and the first compiler that works wins:
//   1. The path in the setting `deviceCheck/compiler`, which the Project Properties dialog edits.
//   2. The `CC` environment variable.
//   3. `cl`, `gcc`, `clang`, or `cc` on the `PATH`. A `cl` counts only if the `INCLUDE` variable is set, which a
//      Visual Studio developer prompt does.
//   4. Visual Studio, which Studio finds with `vswhere.exe`, and then sets up with its `vcvars64.bat`.
// Use these functions from the GUI thread only, because the setting is in `QSettings`.
#pragma once

#include <QString>

struct Toolchain {
    enum class Kind { None, Msvc, Gcc };

    Kind kind = Kind::None;
    QString compiler;           // the program to run: the path to cl.exe, or gcc, clang, or cc
    QString vcvars;             // for Msvc: the script that sets up the environment, or empty if it is set up already
    QString description;        // for a person, such as "Visual Studio 2022 (found with vswhere)"
    QString problem;            // for Kind::None: what is missing and how to set it, in plain words

    // True if there is a compiler to run.
    bool ok() const { return kind != Kind::None; }
    // Text that tells two toolchains apart, for the cache.
    QString id() const { return compiler + QLatin1Char('|') + vcvars; }

    // Looks for a compiler. A non-empty `configured` replaces the setting, which is for tests.
    static Toolchain find(const QString &configured = QString());
    // The path in the setting, or an empty string for automatic.
    static QString configuredPath();
    // Stores the path. An empty string means automatic.
    static void setConfiguredPath(const QString &path);
};
