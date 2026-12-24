"""Makes one file out of an add-on, to give it to others: all they do is put it into the folder "addons".

    python tools/make_pak.py F:/Games/BLUR/addons/chiron                  makes F:/Games/BLUR/addons/chiron.pak
    python tools/make_pak.py F:/Games/BLUR/addons/chiron D:/chiron.pak    puts it somewhere else

Everything in the folder goes in, except what is switched off with a _ in front of its name. When the game finds the
folder and the .pak, it takes the folder: you keep changing the loose files, and pack them again when you are done.

The file is an archive like the game's own cache/root.pak, so 26Viewer opens it. Needs nothing but Python.
"""

import struct
import sys
import time
import zlib
from pathlib import Path

NAME_KEY = b"VXo40j3@$%\\%`x"
ALIGNMENT = 0x800                       # everything in the archive starts at a multiple of this
BLOCK = 0x10000                         # files are packed in blocks of this size. The game reads a packed one into
AS_IT_IS = 0xFFFFFFFF                   # just as much memory; this in place of its size: the block isn't packed
PACKED_IN_BLOCKS = 0x0004               # how all files of the archive are stored, as in root.pak
RECORD = struct.Struct("<IIIIQqII")     # hash of the path, its place in the names, record of the folder around it,
                                        # size, time, place, checksum, packed size
NOTHING_AROUND = 0xFFFFFFFF


def crc(data):
    return zlib.crc32(data) ^ 0xFFFFFFFF


def checksum(content):
    return sum(crc(content[at:at + 0x8000]) for at in range(0, len(content), 0x8000)) & 0xFFFFFFFF


def pack(content):
    """A file the way it lies in the archive."""
    for level in (9, 6, 1, 0):
        out = bytearray(struct.pack("<I", BLOCK))
        for at in range(0, len(content), BLOCK):
            block = content[at:at + BLOCK]
            deflate = zlib.compressobj(level, zlib.DEFLATED, -15)
            small = deflate.compress(block) + deflate.flush()
            if len(small) < BLOCK:
                out += struct.pack("<I", len(small)) + small
            else:
                out += struct.pack("<I", AS_IT_IS) + block.ljust(BLOCK, b"\0")
        if len(out) != len(content):    # other tools take that for a file that isn't packed at all
            return bytes(out)
    raise SystemExit("a file can't be packed")


def aligned(data):
    return data + bytes(-len(data) % ALIGNMENT)


def make_archive(files):
    r"""The archive with these files: {"\models\vehicles\chiron.model": (content, time in microseconds)}."""
    folders = {"\\"}
    for path in files:
        while path := path.rpartition("\\")[0]:
            folders.add(path)
    paths = sorted(folders | files.keys())
    names, name_at = bytearray(1), {}
    for path in paths:
        name_at[path] = len(names)
        names += path.encode("ascii") + b"\0"
    names += b"\0"

    # The game searches the table by halves: it is sorted by hash.
    hashes = {path: crc(path.encode("ascii")) for path in paths}
    order = sorted(paths, key=hashes.get)
    if len(set(hashes.values())) < len(paths):
        raise SystemExit("two paths have the same hash; give one of the files another name")
    record_at = {path: number * RECORD.size for number, path in enumerate(order)}

    name_part = aligned(struct.pack("<I", len(names)) + bytes(b ^ NAME_KEY[i % len(NAME_KEY)] for i, b in enumerate(names)))
    table_size = 8 + len(order) * RECORD.size
    table_size += -table_size % ALIGNMENT
    place = (ALIGNMENT + len(name_part) + table_size) // ALIGNMENT
    records, contents = {}, []
    for path in paths:
        around = record_at[path.rpartition("\\")[0] or "\\"] if path != "\\" else NOTHING_AROUND
        if path in files:
            content, changed = files[path]
            packed = pack(content)
            records[path] = RECORD.pack(hashes[path], name_at[path], around, len(content), changed, place, checksum(content), len(packed))
            contents.append(aligned(packed))
            place += len(contents[-1]) // ALIGNMENT
        else:
            records[path] = RECORD.pack(hashes[path], name_at[path], around, 0, 0, -1, 0, 0)
    table = aligned(struct.pack("<II", len(order), len(order) * RECORD.size) + b"".join(records[path] for path in order))
    head = struct.pack("<4sIIIHH8xQII", b"2KAP", 2, ALIGNMENT, 0x20, PACKED_IN_BLOCKS, ord("\\"), time.time_ns() // 1000,
                       len(name_part), len(table))
    return b"".join([aligned(head), name_part, table, *contents])


def read_add_on(folder):
    """What goes into the archive, as make_archive wants it."""
    if (folder / "car.json").exists():
        raise SystemExit(f"{folder} is the source of a car. Build it first: python tools/make_car.py build {folder}\n"
                         "Then pack the folder that makes, for example F:/Games/BLUR/addons/chiron.")
    files = {}
    for path in sorted(folder.rglob("*")):
        inside = path.relative_to(folder)
        if not path.is_file() or any(part.startswith(("_", ".")) for part in inside.parts):
            continue
        if inside.parts[0].lower() == "gamedata":
            print(f"left out: {inside} (the game checks the signature of its gamedata)")
            continue
        name = "\\" + str(inside).lower()
        if not name.isascii():
            raise SystemExit(f"{inside}: the game wants names of plain letters, without accents")
        files[name] = (path.read_bytes(), path.stat().st_mtime_ns // 1000)
    if not files:
        raise SystemExit(f"there is no add-on in {folder}")
    return files


def main():
    if len(sys.argv) not in (2, 3) or not Path(sys.argv[1]).is_dir():
        sys.exit(__doc__)
    folder = Path(sys.argv[1]).resolve()
    target = Path(sys.argv[2]) if len(sys.argv) == 3 else folder.with_name(folder.name + ".pak")
    files = read_add_on(folder)
    archive = make_archive(files)
    target.write_bytes(archive)
    size = sum(len(content) for content, _ in files.values())
    print(f"{target}: {len(files)} files, {len(archive) / 1e6:.1f} MB (unpacked {size / 1e6:.1f} MB)")
    for name in files:
        print(f"  {name[1:]}")


if __name__ == "__main__":
    main()
