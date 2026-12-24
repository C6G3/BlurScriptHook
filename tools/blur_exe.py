"""Reads Blur.exe: code and data at an address, the tables of native functions, the packed UI scripts."""

import re
import struct
import zlib
from pathlib import Path

import numpy as np

# Where each table of native functions starts, and the name the game gives it in Lua.
LIBRARIES = {
    0xED0FD0: "Amax", 0xEE27A0: "SinglePlayer", 0xEE4A58: "GameData", 0xEE4AF0: "GameProfile",
    0xF2B3B8: "UISystem", 0xF2B2C8: "UIScreen", 0xEA5678: "UIButtons", 0xF2B390: "UIShape", 0xEA5A80: "UIPad",
    0xF2B0B0: "UIHardware", 0xEA5AD0: "Debug", 0xF2B150: "Profile", 0xED1B88: "FriendDemand",
    0xEF0760: "Multiplayer", 0xEE4CB8: "NetRace", 0xEE4BB8: "NetParty", 0xEE4F30: "NetServices", 0xEE5130: "LSP",
}
# The game on PC has these two tables as well, but never gives them to its scripts.
NOT_ON_PC = {0xEA42B0: "UIVars", 0xF2B110: "Market"}

SCRIPT_BUNDLE = 0xF9FEF1  # "BZUI": the menus' and HUD's Lua scripts, compiled and packed


class BlurExe:
    def __init__(self, path):
        self.data = Path(path).read_bytes()
        pe = struct.unpack_from("<I", self.data, 0x3C)[0]
        count = struct.unpack_from("<H", self.data, pe + 6)[0]
        optional = struct.unpack_from("<H", self.data, pe + 20)[0]
        self.base = struct.unpack_from("<I", self.data, pe + 24 + 28)[0]
        self.sections = {}
        for i in range(count):
            at = pe + 24 + optional + 40 * i
            name = self.data[at:at + 8].rstrip(b"\0").decode("latin-1")
            size, address, raw_size, raw = struct.unpack_from("<IIII", self.data, at + 8)
            self.sections[name] = (self.base + address, raw, min(size, raw_size) or raw_size)
        self._uses = None

    def offset(self, address):
        for start, raw, size in self.sections.values():
            if start <= address < start + size:
                return raw + address - start
        return None

    def u32(self, address):
        at = self.offset(address)
        return struct.unpack_from("<I", self.data, at)[0] if at is not None and at + 4 <= len(self.data) else None

    def text(self, address, limit=400):
        """The text at an address, or None when there is no readable one."""
        at = self.offset(address)
        if at is None:
            return None
        end = self.data.find(b"\0", at, at + limit)
        raw = self.data[at:end] if end >= 0 else b""
        return raw.decode("latin-1") if raw and all(0x20 <= b < 0x7F for b in raw) else None

    def is_code(self, address):
        start, _, size = self.sections[".text"]
        return address is not None and start <= address < start + size

    def native_tables(self):
        """[(library, name, address, on_pc)] of every native function."""
        found = []
        for start, library in {**LIBRARIES, **NOT_ON_PC}.items():
            at = start
            while (name := self.text(self.u32(at) or 0)) and self.is_code(self.u32(at + 4)):
                found.append((library, name, self.u32(at + 4), start in LIBRARIES))
                at += 8
        return found

    def scripts(self):
        """{file name: compiled Lua} of the scripts packed inside the program."""
        at = self.offset(SCRIPT_BUNDLE)
        magic, count = struct.unpack_from(">4sI", self.data, at)
        if magic != b"BZUI":
            raise ValueError("the packed scripts are not where they should be")
        names = at + 8 + 16 * count
        files = {}
        for i in range(count):
            name, start, packed, size = struct.unpack_from(">IIII", self.data, at + 8 + 16 * i)
            end = self.data.index(b"\0", names + name)
            code = zlib.decompress(self.data[names + start:names + start + packed])
            if len(code) != size:
                raise ValueError("a packed script has the wrong size")
            files[self.data[names + name:end].decode("latin-1")] = code
        return files

    def uses_of(self, address):
        """Addresses in the code where this data address appears."""
        if self._uses is None:
            start, raw, size = self.sections[".text"]
            low, _, _ = self.sections[".data"]
            code = np.frombuffer(self.data, np.uint8, size, raw).astype(np.uint32)
            words = code[:-3] | code[1:-2] << 8 | code[2:-1] << 16 | code[3:] << 24
            places = np.nonzero((words >= low) & (words < low + 0x300000))[0]
            order = np.argsort(words[places], kind="stable")
            self._uses = words[places][order], places[order].astype(np.int64) + start
        values, places = self._uses
        first, last = np.searchsorted(values, address, "left"), np.searchsorted(values, address, "right")
        return places[first:last].tolist()


def split_words(name):
    """"GetPlayerVehicleIndex" -> "get player vehicle index"."""
    return re.sub(r"(?<=[a-z0-9])(?=[A-Z])|(?<=[A-Z])(?=[A-Z][a-z])|_", " ", name).lower()
