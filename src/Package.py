"""Create a copy-only Windows distribution from a tested native x64 build."""
import argparse
from hashlib import sha256
from pathlib import Path
from shutil import copyfile
from struct import unpack_from

source = Path(__file__).resolve().parent
release = "RE-RAND-Tool-1.8.1-Windows-x64"
plugin = "RE RAND Tool"
binary = plugin + "_x64.dll"
entry = plugin + ".fst"


def verify_dll(path):
    data = path.read_bytes()
    if data[:2] != b"MZ" or len(data) < 1024:
        raise ValueError("Select a compiled Windows DLL")
    header, = unpack_from("<I", data, 60)
    if data[header:header+6] != b"PE\0\0\x64\x86":
        raise ValueError("Expected a Windows x64 PE file")
    bits, magic = unpack_from("<HH", data, header + 22)
    if not bits & 0x2000 or magic != 0x20B:
        raise ValueError("Expected a 64-bit DLL")
    for name in ("RE RAND Tool", "1.8.1", "ak1NaN", binary):
        if (name + "\0").encode("utf-16le") not in data:
            raise ValueError("Unexpected or missing version resource: " + name)
    if (b"CreatePlugInstance\0" not in data or
            any(s in data.lower() for s in (b"libc++.dll", b"libwinpthread-1.dll", b"libstdc++-6.dll"))):
        raise ValueError("Unexpected native entry point or dependency")
    return sha256(data).hexdigest()


def package(build, out):
    if out.exists() or out.is_symlink():
        raise FileExistsError("Choose a new destination: " + str(out))
    checksum = verify_dll(build / binary)
    asset = (source / "assets" / entry).read_bytes()
    if not asset.startswith(b"FLhd") or (plugin + "\0").encode("utf-16le") not in asset:
        raise ValueError("Wrong Fruity browser entry")
    if (source / "assets" / "Plugin.nfo").read_bytes() != b"ps_vendorname=ak1NaN":
        raise ValueError("Unexpected vendor")
    files = {
        "README.txt": source / "README-Windows.txt",
        "Light.rertskin": source / "skins" / "Light.rertskin",
        "Dark.rertskin": source / "skins" / "Dark.rertskin",
        plugin + "/" + binary: build / binary,
        plugin + "/" + entry: source / "assets" / entry,
        plugin + "/Plugin.nfo": source / "assets" / "Plugin.nfo",
        plugin + "/LICENSE-Inter.txt": source / "fonts" / "OFL.txt",
        plugin + "/LICENSE-fpsdk.txt": source / "LICENSE-fpsdk.txt",
        plugin + "/LICENSE-Windows-runtime.txt": source / "LICENSE-Windows-runtime.txt",
    }
    for original in files.values():
        if not original.is_file() or not original.stat().st_size:
            raise FileNotFoundError(str(original))
    out.mkdir(parents=True)
    (out / plugin).mkdir()
    for name, original in files.items():
        copyfile(original, out / name)
        if (out / name).read_bytes() != original.read_bytes():
            raise OSError("File verification failed: " + name)
    print("Ready:", out)
    print("SHA-256:", checksum)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=source / "build")
    parser.add_argument("--out", type=Path, default=source / "dist" / release)
    args = parser.parse_args()
    package(args.build, args.out)
