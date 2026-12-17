#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
if [ "$(uname -s)" != Darwin ] || [ "$(uname -m)" != arm64 ]; then
    echo 'This build requires an Apple silicon Mac.' >&2
    exit 1
fi
PATH="/opt/homebrew/bin:$PATH"
export PATH
cmake -S . -B build-macos -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-macos --parallel 6
