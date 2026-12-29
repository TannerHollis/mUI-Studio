// SPDX-License-Identifier: GPL-3.0-only
// Runs the baker inside this program, when the first argument is the private flag.
//
// Studio is one file, so it has no `mui_bake` beside it. To bake a font or an image, it starts itself with
// `--mui-bake` and the arguments of the baker. This function runs before `main()` and before Qt starts, in every
// program that links the core (Studio, the tools, and the tests), and ends the process when it has baked. A separate
// process keeps what it had before: a crash or a bad file can't take Studio down, and `QProcess` still reads its output.
#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#include <process.h>
#include <windows.h>
#include <shellapi.h>
#include <string>
#include <vector>
#endif

extern "C" int mui_bake_main(int argc, char **argv);     // tools/mui_bake.c, with its main renamed

namespace {

void bakeIfAsked(int argc, char **argv)
{
    if (argc < 2 || std::strcmp(argv[1], "--mui-bake") != 0) return;
    argv[1] = argv[0];
    const int rc = mui_bake_main(argc - 1, argv + 1);
    std::fflush(nullptr);
    std::_Exit(rc);
}

#ifdef _WIN32
// The arguments as UTF-8, so that a path with any character works: the narrow argv has only the code page of the system.
// The baker opens its files by UTF-8 names (see utf8_fopen.h).
struct Hook {
    Hook()
    {
        int n = 0;
        wchar_t **w = CommandLineToArgvW(GetCommandLineW(), &n);
        if (!w || n < 2) return;
        std::vector<std::string> utf8;
        for (int i = 0; i < n; ++i) {
            const int len = WideCharToMultiByte(CP_UTF8, 0, w[i], -1, nullptr, 0, nullptr, nullptr);
            std::string s(len > 0 ? len - 1 : 0, '\0');
            if (len > 1) WideCharToMultiByte(CP_UTF8, 0, w[i], -1, &s[0], len, nullptr, nullptr);
            utf8.push_back(s);
        }
        LocalFree(w);
        if (utf8[1] != "--mui-bake") return;
        std::vector<char *> argv;
        for (auto &s : utf8) argv.push_back(&s[0]);
        argv.push_back(nullptr);
        bakeIfAsked(n, argv.data());
    }
} hook;
#else
// glibc gives a constructor the arguments of the program.
__attribute__((constructor)) void bakeHook(int argc, char **argv, char **) { bakeIfAsked(argc, argv); }
#endif

}  // namespace
