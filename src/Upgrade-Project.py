"""Write a separate FL Studio copy that uses the renamed native RE RAND Tool.

Usage: python3 Upgrade-Project.py "My Set.flp"
Only native 1.7 state blocks and minimal native .fst entries are supported.
"""
from argparse import ArgumentParser
from pathlib import Path
from struct import pack, unpack_from

OLD = "RAND Tool\0".encode("utf-16le")
NEW = "RE RAND Tool\0".encode("utf-16le")


def events(data):
    if (len(data) < 22 or data[:8] != b"FLhd\x06\0\0\0" or
            data[14:18] != b"FLdt" or unpack_from("<I", data, 18)[0] != len(data)-22):
        raise ValueError("Expected an uncompressed FL Studio project or native preset")
    pos = 22
    while pos < len(data):
        start = pos
        tag = data[pos]
        pos += 1
        kind = tag >> 6
        if tag == 172:
            # FL 2026 can prefix a 32-bit event ID. Its top two bits
            # select the usual byte, word, dword or variable-sized payload.
            if len(data) - pos < 4:
                raise ValueError("Incomplete extended event ID")
            code = unpack_from("<I", data, pos)[0]
            pos += 4
            kind = code >> 30
            tag = 0x100000000 | code  # Never treat an extension as a plug-in.
        size = 1 << kind
        if kind == 3:
            size = 0
            for shift in range(0, 35, 7):
                if pos == len(data):
                    raise ValueError("Incomplete event length")
                byte = data[pos]
                pos += 1
                size |= (byte & 127) << shift
                if byte < 128:
                    break
            else:
                raise ValueError("Invalid event length")
        if size > len(data) - pos:
            raise ValueError("Incomplete FL Studio event")
        yield tag, start, memoryview(data)[pos:pos+size]
        pos += size


def native_state(data):
    if len(data) < 76 or data[:4] != b"RNT1":
        return False
    _, version, running, *fields = unpack_from("<19I", data)
    outputs = fields[-1]
    if running > 1 or max(fields[:14]) > 65536 or outputs not in (1, 8):
        return False
    if version == 4:
        return len(data) == 76
    if version == 5:
        return outputs == 8 and len(data) == 464
    if version not in (6, 7) or len(data) < 156:
        return False
    wave, skew, pulse, legacy, *texture = unpack_from("<20I", data, 76)
    if (wave > 8 or max(skew, pulse, *texture) > 65536 or legacy > 1 or
            (legacy and outputs != 8)):
        return False
    return (len(data) == (160 if version == 7 else 156) + 388 * legacy and
            (version == 6 or unpack_from("<I", data, 156)[0] <= 1))


def upgrade(data, preset=False):
    # Never search inside audio, user labels, wrapper data or other plug-ins.
    # Keep the original event encoding, including multi-byte lengths.
    matches = []
    it = iter(events(data))
    for tag, start, payload in it:
        if tag != 201 or payload != OLD:
            continue
        end = start + 2 + len(OLD)
        if data[start+1] != len(OLD):
            raise ValueError("Unexpected plug-in name encoding")
        panel = next(it, None)
        if (not panel or panel[0] != 212 or len(panel[2]) < 12 or
                unpack_from("<I", panel[2], 8)[0] != 2):
            raise ValueError("Unrecognized RAND Tool event sequence")
        state = next(it, None)
        # A custom name, icon, color and picker flags can precede the state.
        while state and state[0] in (203, 155, 128, 41):
            state = next(it, None)
        if not (preset and state is None):
            if not state or state[0] != 213 or not native_state(state[2]):
                raise ValueError("This is not a recognized RAND Tool 1.7 native state")
        matches.append((start, end))
    if not matches:
        raise ValueError("No old native RAND Tool name found")
    result = bytearray()
    last = 0
    for start, end in matches:
        result += data[last:start] + bytes((201, len(NEW))) + NEW
        last = end
    result += data[last:]
    if len(result)-22 > 0xffffffff:
        raise ValueError("Result is too large")
    result[18:22] = pack("<I", len(result)-22)
    return bytes(result), len(matches)


def copy_project(path):
    suffix = path.suffix.lower()
    if suffix not in (".flp", ".fst"):
        raise ValueError("Use a .flp or .fst file")
    if not path.is_file():
        raise ValueError("Input is not a regular file")
    result, count = upgrade(path.read_bytes(), suffix == ".fst")
    target = path.with_name(path.stem + " - RE RAND Tool" + path.suffix)
    with target.open("xb") as out:
        try:
            out.write(result)
            out.flush()
        except OSError:
            target.unlink()
            raise
    return target, count


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    try:
        target, count = copy_project(parser.parse_args().input)
        print(f"Updated {count} native instance(s) in a new copy\n{target}")
    except (ValueError, OSError) as error:
        parser.exit(1, f"No project was replaced. {error}\n")
