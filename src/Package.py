"""Package a tested native FL effect. No writes to FL Studio or user presets."""
from hashlib import sha256
from pathlib import Path
from struct import unpack_from
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo
import sys

src = Path(__file__).resolve().parent
out = Path(sys.argv[1]).resolve() if len(sys.argv) == 2 else src / "dist"
build = src / "build"
name = "RAND-Tool-1.7.0"
win = name + "-Windows-x64"
code = name + "-Source-Win-Mac"
baseline = "8be14ee80c3582f6e6aff6b3fa2a4debc5d735442a3b4f92d3d53c7a307b9e94"

# Use a positive list. Do not include local tests, builds, OS metadata,
# sample projects, toolchains or files from another version.
sources = """BUILD.txt
Build-Mac.sh
Build.cmd
Check-Windows.cmd
Engine.hpp
FL.hpp
LICENSE-fpsdk.txt
Package-Mac.sh
Package.py
Preset.py
README-macOS.txt
README.txt
RunTool.rc
SyncClock.hpp
assets/Plugin.nfo
assets/RAND Tool.fst
core/Display.hpp
core/Parameters.hpp
core/Random.hpp
core/Repeat.hpp
core/Resize.hpp
core/Scope.hpp
core/tests/Motion.cpp
core/windows/WinDraw.hpp
core/windows/WinEditor.cpp
core/windows/WinHost.hpp
core/windows/WinWidgets.hpp
macOS/Bridge.hpp
macOS/Draw.hpp
macOS/Editor.mm
macOS/Panel.hpp
test/Benchmark.hpp
test/Checks.cpp
test/ControllerCases.hpp
test/FLReference.hpp
test/Parity.cpp
test/Portable.hpp
test/StressCases.hpp
test/Sync.hpp
test/WindowsCore.cpp
test/WindowsViews.hpp
test/macOS/Benchmark.hpp
test/macOS/Checks.cpp
test/macOS/MemoryStream.hpp
test/macOS/RepeatChecks.hpp
test/macOS/Stress.cpp
test/macOS/Views.mm
test/macOS/WaveChecks.hpp""".splitlines()


def validate_quick():
    if len(sys.argv) > 2:
        raise SystemExit("Usage: python Package.py [new output directory]")
    dll = (build / "RAND Tool_x64.dll").read_bytes()
    offset = unpack_from("<I", dll, 0x3c)[0]
    if not (dll[:2] == b"MZ" and dll[offset:offset+6] == b"PE\0\0\x64\x86"
            and b"CreatePlugInstance\0" in dll and "1.7.0\0".encode("utf-16le") in dll):
        raise ValueError("Build the 1.7.0 Windows x64 DLL first.")
    # SendMessageW and GetWindowTextW are needed only for the local Seed EDIT.
    for marker in ("SendInput", "PostMessage", "SetWindowsHook", "keybd_event", "mouse_event",
                   "SetCursorPos", "GetAsyncKeyState", "PrintWindow", "GetForegroundWindow",
                   "EnumChildWindows", "RegisterHotKey", "BitBlt", "CreateProcess",
                   "ShellExecute", "native-map.log", "SetForegroundWindow", "GetCursorPos"):
        if marker.encode() in dll or marker.encode("utf-16le") in dll:
            raise ValueError("Unexpected marker: " + marker)
    if sha256((build / "parity.bin").read_bytes()).hexdigest() != baseline:
        raise ValueError("Run Build.cmd test first.")
    files = {"RAND Tool/RAND Tool_x64.dll": dll}
    for f in ("Plugin.nfo", "RAND Tool.fst"):
        content = (build / f).read_bytes()
        if content != (src / "assets" / f).read_bytes():
            raise ValueError("Check " + f)
        files["RAND Tool/" + f] = content
    for f in ("README.txt", "LICENSE-fpsdk.txt"):
        files["RAND Tool/" + f] = (src / f).read_text(encoding="utf-8").replace("\n", "\r\n").encode("utf-8")
    return files


def archive(stem, files):
    path = out / (stem + ".zip")
    if not path.exists():
        with ZipFile(path, "x") as z:
            for key, content in sorted(files.items()):
                info = ZipInfo(key, (2026, 12, 28, 0, 0, 0))
                info.create_system = 3
                info.external_attr = (0o100755 if key.endswith(".sh") else 0o100644) << 16
                z.writestr(info, content, compress_type=ZIP_DEFLATED, compresslevel=9)
    with ZipFile(path) as z:
        if (z.testzip() is not None or sorted(z.namelist()) != sorted(files)
                or any(z.read(k) != v for k, v in files.items())):
            raise FileExistsError(f"{path} has different data. Select a new output directory.")
    print(path.name, len(files), "files", path.stat().st_size, "bytes", sha256(path.read_bytes()).hexdigest())


def main():
    runtime = validate_quick()
    archive_sources = {code + "/src/" + f: (src / f).read_bytes() for f in sources}
    out.mkdir(parents=True, exist_ok=True)
    root = out / win
    if root.exists() and {f.relative_to(root).as_posix(): f.read_bytes()
                          for f in root.rglob("*") if f.is_file()} != runtime:
        raise FileExistsError(f"{root} already exists with different contents.")
    if not root.exists():
        (root / "RAND Tool").mkdir(parents=True)
        for k, data in runtime.items():
            (root / k).write_bytes(data)
    if any((root / k).read_bytes() != v for k, v in runtime.items()):
        raise OSError("Folder failed verification")
    archive(win, runtime)
    archive(code, archive_sources)


if __name__ == "__main__":
    main()
