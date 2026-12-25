"""Writes src/generated/GameBytes.inc: the first bytes of every function the plugin uses.

The plugin compares them with the running game before it changes anything, so that on another
version of Blur.exe it stays off instead of crashing the game.

    python tools/make_game_bytes.py "[game folder]/Blur.exe" "[folder of the other one]/Blur.exe"

The first is the Blur.exe of the patch to version 1.2. There is a second one of the same version (28,898,304 bytes) in
which 1,229 functions were moved to the end of the file, with a jump in their old places. Nothing else is different, so
the plugin works with both.
"""

import re
import struct
import sys
from pathlib import Path

PROJECT = Path(__file__).resolve().parent.parent


class Exe:
    """Finds the file position of an address in a 32-bit Windows program."""

    def __init__(self, path):
        self.data = Path(path).read_bytes()
        pe = struct.unpack_from("<I", self.data, 0x3C)[0]
        sections = struct.unpack_from("<H", self.data, pe + 6)[0]
        optional = struct.unpack_from("<H", self.data, pe + 20)[0]
        self.base = struct.unpack_from("<I", self.data, pe + 24 + 28)[0]
        self.sections = []
        for i in range(sections):
            at = pe + 24 + optional + 40 * i
            virtual_size, address, size, position = struct.unpack_from("<IIII", self.data, at + 8)
            self.sections.append((address, size, position))

    def read(self, address, count):
        rva = address - self.base
        for start, size, position in self.sections:
            if start <= rva < start + size:
                return self.data[position + rva - start:position + rva - start + count]
        raise ValueError(f"{address:#x} is not in the file")


def main():
    exe, moved = Exe(sys.argv[1]), Exe(sys.argv[2])
    wanted = []
    lua = (PROJECT / "src/game/Lua.hpp").read_text(encoding="utf-8")
    for name, address in re.findall(r"inline const auto (\w+) = .*?\(0x([0-9A-F]{8})\);", lua):
        wanted.append((int(address, 16), "lua " + name.rstrip("_")))
    places = (PROJECT / "src/game/Addresses.hpp").read_text(encoding="utf-8")
    for name, address in re.findall(r"constexpr std::uintptr_t k(\w+) = 0x(00[0-9A-F]{6});", places):
        wanted.append((int(address, 16), re.sub(r"(?<!^)([A-Z])", r" \1", name).lower()))

    lines = ["// Made by tools/make_game_bytes.py from Blur.exe: the first bytes of every function the plugin uses, and the",
             "// jump that stands in its place in the other Blur.exe of the same version, where it was moved."]
    for address, label in wanted:
        own, other = exe.read(address, 8), moved.read(address, 8)
        values = [", ".join(f"0x{b:02X}" for b in code) for code in (own, other)]
        jump = f", {{{values[1]}}}" if other != own else ""
        lines.append(f'    {{0x{address:08X}, "{label}", {{{values[0]}}}{jump}}},')
    target = PROJECT / "src/generated/GameBytes.inc"
    target.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"{len(wanted)} functions -> {target}")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main()
