#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Makes the release files of the Linux program from a build that used a static Qt.
#
#   QT_DIR=$HOME/mui-qt/6.9.0-static sh build.sh && sh packaging/package-linux.sh
#
# Studio is one file, mui-studio. The script strips it, checks that it needs only the system libraries that
# packaging/check_binary.py allows (and says which glibc it needs), checks it for private data, and makes a .tar.gz that holds
# the one file with its executable permission. It also writes the SHA-256 and the build record of Qt.
set -eu
cd "$(dirname "$0")/.."
build=${BUILD_DIR:-out/studio}
out=${OUT_DIR:-out/package}
version=$(sed -n 's/^project(mui_studio VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
[ -n "$version" ] || { echo "Can't read the version from CMakeLists.txt" >&2; exit 1; }
name=mUI-Studio-$version-linux-x86_64
[ -f "$build/mui-studio" ] || { echo "$build/mui-studio isn't there. Build first (build.sh)." >&2; exit 1; }

mkdir -p "$out"
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
cp "$build/mui-studio" "$stage/mui-studio"
strip --strip-all "$stage/mui-studio"
chmod 755 "$stage/mui-studio"

python3 -I packaging/check_binary.py "$stage/mui-studio"
python3 -I packaging/scan_private.py "$stage/mui-studio"

# One file, owned by root in the archive, with a fixed time, so that the same build gives the same archive.
(cd "$stage" && tar --owner=0 --group=0 --numeric-owner --mtime=@0 -cf - mui-studio | gzip -9n) > "$out/$name.tar.gz"
(cd "$out" && sha256sum "$name.tar.gz" > "$name.tar.gz.sha256")
if [ -n "${QT_DIR:-}" ] && [ -f "$QT_DIR/BUILD-INFO.txt" ]; then
    cp "$QT_DIR/BUILD-INFO.txt" "$out/qt-static-build-linux.txt"
else
    echo "No BUILD-INFO.txt in QT_DIR: build Qt with packaging/build-qt-static.sh" >&2
fi
echo "Program: $out/$name.tar.gz ($(du -h "$out/$name.tar.gz" | cut -f1); the program is $(du -h "$stage/mui-studio" | cut -f1))"
cat "$out/$name.tar.gz.sha256"
