#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Build mUI Studio on Linux, then run its tests.
# Set QT_DIR to your Qt kit if it isn't $HOME/Qt/6.9.0/gcc_64.
set -e
: "${QT_DIR:=$HOME/Qt/6.9.0/gcc_64}"
cd "$(dirname "$0")"
cmake -S . -B out/studio -G Ninja $CMAKE_EXTRA -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$QT_DIR"
cmake --build out/studio
QT_QPA_PLATFORM=offscreen ctest --test-dir out/studio --output-on-failure
echo STUDIO_OK
