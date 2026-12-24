"""Reads the files in the game's archives, cache/*.pak. The format is described in docs/formats/blur.md of 26Viewer."""

import struct
import zlib

NAME_KEY = b"VXo40j3@$%\\%`x"
PLAIN, ZLIB, BLOCKS = 1, 2, 4  # how the files of an archive are stored
AS_IT_IS = 0xFFFFFFFF
NO_PLACE = -1  # a folder


class Archive:
    r"""The files of an archive: .names is a list such as "\audio\car_common.baf", in small letters."""

    def __init__(self, path):
        self.path = path
        with path.open("rb") as file:
            magic, version, self.alignment = struct.unpack("<4sII", file.read(12))
            if magic != b"2KAP" or version != 2:
                raise SystemExit(f"{path} is not an archive of Blur")
            file.seek(0x10)
            self.stored_as = struct.unpack("<H", file.read(2))[0] & 0xFF
            file.seek(0x38)
            size, start = struct.unpack("<I", file.read(4))[0], 0x3C
            if size == 0:  # it stands in front of the names instead
                file.seek(self.alignment)
                size, start = struct.unpack("<I", file.read(4))[0], self.alignment + 4
            names = bytes(b ^ NAME_KEY[i % len(NAME_KEY)] for i, b in enumerate(file.read(size)))
            file.seek((start + size + self.alignment - 1) // self.alignment * self.alignment)
            count, table_size = struct.unpack("<II", file.read(8))
            table = file.read(table_size)
        self.places = {}
        for at in range(0, table_size, table_size // count):
            _, name_at, _, size, _, place, _, stored = struct.unpack_from("<IIIIQqII", table, at)
            if place != NO_PLACE:
                name = names[name_at:names.index(b"\0", name_at)].decode("latin-1").lower()
                self.places[name] = (place * self.alignment, size, stored)
        self.names = sorted(self.places)

    def read(self, name):
        if name.lower() not in self.places:
            raise SystemExit(f"{self.path} has no {name}")
        place, size, stored = self.places[name.lower()]
        with self.path.open("rb") as file:
            file.seek(place)
            data = file.read(stored)
        if self.stored_as == PLAIN or stored == size:
            return data
        if self.stored_as == ZLIB:
            return zlib.decompress(data)
        block, out, at = struct.unpack_from("<I", data)[0], bytearray(), 4
        while len(out) < size:
            packed = struct.unpack_from("<I", data, at)[0]
            piece = data[at + 4:at + 4 + (block if packed == AS_IT_IS else packed)]
            out += piece if packed == AS_IT_IS else zlib.decompress(piece, -15)
            at += 4 + len(piece)
        return bytes(out[:size])
