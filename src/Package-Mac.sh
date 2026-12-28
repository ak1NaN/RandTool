#!/bin/bash
# Build and test the native effect. Produce a copy-only release folder.
set -euo pipefail
export COPYFILE_DISABLE=1
root=$(cd "$(dirname "$0")" && pwd -P)
dest="$root/dist-mac/RAND-Tool-1.7.0-macOS"
if [[ $# -gt 1 ]]; then echo "Usage: bash Package-Mac.sh [new-folder]" >&2; exit 2; fi
if [[ $# -eq 1 ]]; then dest=$1; fi
if [[ -z "$dest" || -e "$dest" || -L "$dest" ]]; then
    echo "Choose a new, unused release folder." >&2; exit 1
fi
case "$dest" in /*) ;; *) dest="$PWD/$dest" ;; esac
cd "$root"
bash Build-Mac.sh test
mkdir -p "$(dirname "$dest")"
mkdir "$dest"
fx="$dest/RAND Tool"
mkdir "$fx"
install -m 755 "build-mac/RAND Tool_x64.dylib" "$fx/"
install -m 644 assets/Plugin.nfo "assets/RAND Tool.fst" LICENSE-fpsdk.txt "$fx/"
install -m 644 README-macOS.txt "$dest/README.txt"
cmp "assets/RAND Tool.fst" "$fx/RAND Tool.fst"
cmp README-macOS.txt "$dest/README.txt"
cmp "build-mac/RAND Tool_x64.dylib" "$fx/RAND Tool_x64.dylib"
codesign --verify --strict --all-architectures "$fx/RAND Tool_x64.dylib"
xcrun lipo "$fx/RAND Tool_x64.dylib" -verify_arch arm64 x86_64
echo "Copy-only release ready in $dest"
shasum -a 256 "$fx/RAND Tool_x64.dylib"
