#!/usr/bin/env bash
# Cross-build the native x64 Fruity DLL. Tests use a Windows PE host via Wine.
set -euo pipefail
cd "$(dirname "$0")"
mode=${1:-build}
case "$mode" in build|test) ;; *) echo 'Usage: bash Build-Windows.sh [build|test]' >&2; exit 2;; esac
out=${OUT:-"$PWD/build"}
mkdir -p "$out"
out=$(cd "$out" && pwd -P)
cxx=${CXX:-x86_64-w64-mingw32-clang++}
rc=${WINDRES:-x86_64-w64-mingw32-windres}
opts=(-std=c++17 -O2 -ffp-contract=off -fstack-protector-strong -DUNICODE -D_UNICODE
      -D_WIN32_WINNT=0x0A00 -D_CRT_SECURE_NO_WARNINGS -fdata-sections -ffunction-sections
      -Wl,--gc-sections,--no-insert-timestamp -static -I.)
libs=(-luser32 -lgdi32 -lcomctl32 -lole32 -lshell32 -lshlwapi -luuid -ladvapi32)
plugin='RE RAND Tool_x64.dll'
"$rc" RERand.rc -O coff -o "$out/RE.res.o"
"$cxx" "${opts[@]}" -DNDEBUG -Wall -Wextra -Werror -mguard=cf -shared -s windows/WinEditor.cpp \
  "$out/RE.res.o" -o "$out/$plugin" "${libs[@]}"
cp assets/* skins/* "$out/"
echo "Built $out/$plugin"
[[ "$mode" == test ]] || exit 0
function compile_test() {
    local target="$1"
    shift
    "$cxx" "${opts[@]}" -UNDEBUG "$@" -o "$out/$target.exe" "${libs[@]}" -lgdiplus
}
compile_test Motion core/tests/Motion.cpp
compile_test StrayAudit core/tests/StrayAudit.cpp
compile_test WindowsCore -municode test/WindowsCore.cpp
compile_test Parity test/Parity.cpp
compile_test EngineMatch test/EngineMatch.cpp
compile_test WindowsUI -municode test/WindowsUI.cpp "$out/RE.res.o"
compile_test PresetExchange test/PresetExchange.cpp
compile_test LegacyImport -municode test/LegacyImport.cpp
python3 test/Upgrade.py
cd "$out"
wine=${WINE_RUNNER:-wine}
"$wine" Motion.exe
"$wine" StrayAudit.exe
"$wine" WindowsCore.exe ".\\$plugin"
"$wine" WindowsUI.exe ".\\$plugin"
"$wine" Parity.exe ".\\$plugin" parity.bin
"$wine" EngineMatch.exe ".\\$plugin" wave-matrix.bin
mkdir -p exchange
(cd exchange && "$wine" '..\PresetExchange.exe' write && "$wine" '..\PresetExchange.exe' read)
echo '8be14ee80c3582f6e6aff6b3fa2a4debc5d735442a3b4f92d3d53c7a307b9e94  parity.bin' | shasum -a 256 -c -
echo '67e3d9d29f5a164a66bf6c7874036a819698f8579fbe9f31380bc460924f4a55  wave-matrix.bin' | shasum -a 256 -c -
echo 'All cross-build checks passed.'
