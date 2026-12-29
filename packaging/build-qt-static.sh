#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Builds a small static Qt 6.9.0 (qtbase and qtsvg) for Linux. Studio's single program links this Qt.
#
#   sh packaging/build-qt-static.sh <folder with the two .tar.xz files> <install prefix> [work folder] [jobs]
#
# The script checks the archives against packaging/qt-source.sha256, builds in release mode, and writes BUILD-INFO.txt into
# the prefix, with the exact configure options. Set QT_XCB=0 to build a Qt that has only the offscreen platform, for a machine
# that lacks the X11 development packages. The packages for the real build are listed in packaging/linux-packages.txt.
#
# The xcb helper libraries (xcb-cursor, xcb-icccm, and so on) are linked into Qt from their static files, so the program
# doesn't need them on the target. libxcb, libX11, libxkbcommon, fontconfig, and freetype stay system libraries (Qt finds the fonts
# of the system through fontconfig, which brings its own freetype).
set -eu
src=$(cd "$1" && pwd)
prefix=$2
work=${3:-$prefix/../work}
jobs=${4:-$(( $(nproc) / 2 ))}
version=6.9.0
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$prefix" "$work"
prefix=$(cd "$prefix" && pwd)
work=$(cd "$work" && pwd)

(cd "$src" && sha256sum -c "$here/qt-source.sha256")
for m in qtbase qtsvg; do
    [ -d "$work/$m-everywhere-src-$version" ] || tar -xf "$src/$m-everywhere-src-$version.tar.xz" -C "$work"
done

xcb_options="-xcb -xcb-xlib"
# The program must not hold the path of the build folder, so Qt's sources are named by a short fixed path.
extra_cmake="-DCMAKE_C_FLAGS=-ffile-prefix-map=$work=/qt -DCMAKE_CXX_FLAGS=-ffile-prefix-map=$work=/qt"
if [ "${QT_XCB:-1}" = 0 ]; then
    xcb_options="-no-xcb"
else
    # Put the static files of the xcb helper libraries first, so that find_library takes them and not the shared files.
    static_dir="$prefix/xcb-static"      # inside the prefix, so Studio's build finds it too (see CMakeLists.txt)
    rm -rf "$static_dir"; mkdir -p "$static_dir"
    libdir=$(dirname "$(gcc -print-file-name=libxcb.a)")
    for lib in xcb-cursor xcb-icccm xcb-image xcb-keysyms xcb-render-util xcb-util xcb-xkb xcb-xinput xcb-randr xcb-shape xcb-sync xcb-xfixes xcb-xinerama xcb-render xcb-shm; do
        if [ -f "$libdir/lib$lib.a" ]; then cp "$libdir/lib$lib.a" "$static_dir/"; else echo "no static lib$lib.a: it stays a system library"; fi
    done
    extra_cmake="$extra_cmake -DCMAKE_LIBRARY_PATH=$static_dir"
fi

options="-static -release -opensource -confirm-license -nomake examples -nomake tests -no-opengl -no-dbus -no-glib
 -no-feature-sql -no-feature-network -no-feature-printsupport -no-feature-concurrent -no-feature-zstd -no-feature-xcb-sm -no-icu
 -qt-zlib -qt-libpng -qt-libjpeg -qt-harfbuzz -qt-pcre -system-freetype -fontconfig $xcb_options -prefix $prefix"
mkdir -p "$work/build-qtbase" && cd "$work/build-qtbase"
# shellcheck disable=SC2086
"$work/qtbase-everywhere-src-$version/configure" $options -- $extra_cmake
cmake --build . --parallel "$jobs"
cmake --install .

mkdir -p "$work/build-qtsvg" && cd "$work/build-qtsvg"
"$prefix/bin/qt-configure-module" "$work/qtsvg-everywhere-src-$version" -- $extra_cmake
cmake --build . --parallel "$jobs"
cmake --install .

{
    echo "Qt $version, static, built by packaging/build-qt-static.sh"
    echo "configure $options -- $extra_cmake"
    echo "qtsvg: qt-configure-module with the defaults"
    gcc --version | head -1
    ldd --version | head -1
} > "$prefix/BUILD-INFO.txt"
echo "QT_STATIC_OK $prefix"
