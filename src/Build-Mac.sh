#!/bin/bash
# Build a single FL native effect for both macOS CPU families.
set -euo pipefail
cd "$(dirname "$0")"
export LC_ALL=C
if [[ $(uname -s) != Darwin ]]; then
    echo "Use macOS with the Apple Command Line Tools." >&2
    exit 1
fi
mode=${1:-test}
case "$mode" in build|test) ;; *) echo "Usage: ./Build-Mac.sh [build|test]" >&2; exit 2 ;; esac
out="$PWD/build-mac"
mkdir -p "$out"
plugin="$out/RE RAND Tool_x64.dylib"
cxx=(xcrun clang++ -std=c++17 -O2 -ffp-contract=off -Wall -Wextra -Werror
     -mmacosx-version-min=11.0 -arch arm64 -arch x86_64)
"${cxx[@]}" -fvisibility=hidden -fvisibility-inlines-hidden -DNDEBUG -fobjc-arc \
    -dynamiclib -Wl,-dead_strip -Wl,-exported_symbol,_CreatePlugInstance \
    -Wl,-install_name,"@rpath/RE RAND Tool_x64.dylib" \
    -Wl,-current_version,1.8.1 -Wl,-compatibility_version,1.0 \
    -framework AppKit -framework QuartzCore -framework UniformTypeIdentifiers -framework CoreText -framework CoreFoundation \
    macOS/Editor.mm macOS/Fonts.S -o "$plugin"
codesign --force --sign - --timestamp=none --identifier com.ak1nan.rerandtool.flnative "$plugin"
codesign --verify --strict --all-architectures "$plugin"
xcrun lipo "$plugin" -verify_arch arm64 x86_64
for cpu in arm64 x86_64; do
    [[ $(xcrun nm -arch "$cpu" -gjU "$plugin") == _CreatePlugInstance ]] || exit 1
done
file "$plugin"
[[ "$mode" == test ]] || exit 0
ulimit -c 0
"${cxx[@]}" core/tests/Motion.cpp -o "$out/Motion"
"${cxx[@]}" -framework CoreFoundation test/macOS/Checks.cpp -o "$out/Checks"
"${cxx[@]}" -Wno-unused-function -framework CoreFoundation test/macOS/Stress.cpp -o "$out/Stress"
"${cxx[@]}" -Wno-unused-function -fobjc-arc -framework AppKit -framework CoreFoundation \
    test/macOS/Views.mm -o "$out/Views"
"${cxx[@]}" -framework CoreFoundation test/Parity.cpp -o "$out/Parity"
# Test the local architecture first. Rosetta is useful but never required.
native=$(uname -m)
other=x86_64
[[ "$native" == arm64 ]] || other=arm64
for cpu in "$native" "$other"; do
    if [[ "$cpu" != "$native" ]] && ! /usr/bin/arch "-$cpu" /usr/bin/true 2>/dev/null; then
        echo "Skipping runtime checks for $cpu on this Mac."
        continue
    fi
    echo "Testing $cpu"
    mkdir -p "$out/$cpu"
    (
        cd "$out/$cpu"
        for name in Motion Checks Views Stress; do
            /usr/bin/arch "-$cpu" "$out/$name" "$plugin"
        done
        /usr/bin/arch "-$cpu" "$out/Parity" "$plugin" parity.bin
        # SHA-256 of test/Parity.cpp's output for the supplied 1.5.1 Windows DLL.
        echo "8be14ee80c3582f6e6aff6b3fa2a4debc5d735442a3b4f92d3d53c7a307b9e94  parity.bin" | shasum -a 256 -c -
        if [[ "$cpu" != "$native" ]]; then cmp "$out/$native/parity.bin" parity.bin; fi
    )
done
echo "RE RAND Tool 1.8.1 tests completed."
