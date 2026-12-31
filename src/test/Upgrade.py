"""Synthetic project files only. No FL Studio application or user data required."""
import runpy
from pathlib import Path
from struct import pack
from tempfile import TemporaryDirectory


api = runpy.run_path(str(Path(__file__).resolve().parents[1] / "Upgrade-Project.py"))
old, new = api["OLD"], api["NEW"]
upgrade, copy_project = api["upgrade"], api["copy_project"]


def event(tag, body):
    n = len(body)
    b = bytearray((tag,))
    while n >= 128:
        b.append((n & 127) | 128)
        n >>= 7
    return b + bytes([n]) + body


def header(body):
    return b"FLhd" + pack("<IHHH", 6, 0, 1, 96) + b"FLdt" + pack("<I", len(body)) + body


def state(version):
    base = pack("<19I", 0x31544e52, version, 1, *([0]*14), 0, 8)
    if version == 4:
        return base
    if version == 5:
        return base + bytes(388)
    wave = pack("<20I", 6, 32768, 32768, 0, *([0]*16))
    return base + wave + (pack("<I", 1) if version == 7 else b"")


def rejected(data):
    try:
        upgrade(data)
    except ValueError:
        return
    raise AssertionError("Unexpected input accepted")


prefix = b"\xac\x01\x01\x00\xc0\x03xyz\xac\x00\x01\x00\x00\x00"
panel = event(212, pack("<13I", 0, 0, 2, *([0]*10)))
decoration = event(203, old) + b"\x9b\0\0\0\0\x80\1\2\3\4\x29\0"
unrelated = event(201, "Another\0".encode("utf-16le")) + panel + event(213, b"a"*200 + old)
def project(name):
    body = prefix + unrelated
    for version in (4, 5, 6, 7):
        body += event(201, name) + panel + decoration + event(213, state(version))
    return header(body)


source, expected = project(old), project(new)
assert upgrade(source) == (expected, 4)
assert upgrade(header(event(201, old) + panel), True) == (header(event(201, new) + panel), 1)
rejected(expected)
rejected(header(prefix + unrelated))
rejected(header(event(201, old) + panel))
rejected(header(event(201, old) + panel + event(213, b"other")))
rejected(header(event(201, old) + panel + event(213, state(7)[:-1])))
for tail in (b"\xac", b"\xff\x80", b"\xff\xff\xff\xff\xff\xff", b"\x80\0"):
    rejected(header(source[22:] + tail))
for length in range(len(source)):
    rejected(source[:length])
with TemporaryDirectory() as directory:
    path = Path(directory) / "测试.flp"
    path.write_bytes(source)
    result, n = copy_project(path)
    assert n == 4 and result.read_bytes() == expected and path.read_bytes() == source
    try:
        copy_project(path)
    except FileExistsError:
        pass
    else:
        raise AssertionError("Existing output would be overwritten")
    assert result.read_bytes() == expected and path.read_bytes() == source
print("PASS  copy-only project rename, v4-v7, metadata, extensions, malformed data and existing outputs")
