"""Reads and writes Blur's data packs ("Flask", magic KSLF), and takes single records out of them.

A pack describes its own types, so any record can be read without knowing it beforehand. The format
is described in docs/formats/blur.md of the 26Viewer project.
"""

import struct
import zlib
from dataclasses import dataclass, field

DEFINED_ELSEWHERE = 0xFFFF
NOTHING = 0xFFFFFFFF

VALUE, ENUM, FLAGS, STRUCT, POINTER, RECORD, ENUM_ITEM = range(7)  # kinds of fields
OBJECTS, POINTERS, RECORDS = range(3)  # kinds of layouts
NUMBERS = {1: "<I", 2: "<i", 4: "<i", 6: "<I", 7: "<I", 8: "<I", 10: "<f", 14: "<I"}  # value types

SECTIONS = ("types", "bases", "fields", "names", "records", "blocks", "layouts", "data")
ITEM_SIZE = {"types": 12, "bases": 4, "fields": 8, "names": 1, "records": 8, "blocks": 16, "layouts": 6, "data": 1}


def unscramble(data):
    key, out = 0xCC, bytearray(data)
    for i in range(len(data) - 1):
        out[i] = (key - (data[i] ^ 0xB3)) & 0xFF
        key = (key + out[i] - i) & 0xFFFFFFFF
    if out:
        out[-1] = 0
    return bytes(out)


def scramble(text):
    """The reverse of unscramble. The last byte is always a zero."""
    key, out = 0xCC, bytearray(text)
    for i in range(len(text) - 1):
        out[i] = ((key - text[i]) & 0xFF) ^ 0xB3
        key = (key + text[i] - i) & 0xFFFFFFFF
    return bytes(out)


@dataclass
class Type:
    name: str
    kind: int
    primitive: int
    size: int
    fields: list
    bases: list


@dataclass
class Field:
    name: str
    type: int
    offset: int
    kind: int
    is_array: bool


@dataclass
class Record:
    id: int
    type: int
    block: int


@dataclass
class Block:
    layouts: list  # (type, count, kind)
    objects: bytearray
    texts: bytes  # as they stand in the file, scrambled


@dataclass
class Pack:
    version: int
    raw: dict = field(default_factory=dict)  # the sections that describe the types, unchanged
    types: list = field(default_factory=list)
    records: list = field(default_factory=list)
    blocks: list = field(default_factory=list)

    @classmethod
    def read(cls, data):
        magic, version = struct.unpack_from("<4sI", data, 0)
        if magic != b"KSLF":
            raise ValueError("this is not a data pack")
        pack = cls(version)
        parts, counts = {}, {}
        for i, name in enumerate(SECTIONS):
            offset, counts[name] = struct.unpack_from("<II", data, 8 + 8 * i)
            parts[name] = data[offset:offset + counts[name] * ITEM_SIZE[name]]
        pack.raw = {name: parts[name] for name in ("types", "bases", "fields", "names")}

        names = unscramble(parts["names"]) if version == 2 else parts["names"]

        def name_at(offset):
            return names[offset:names.index(b"\0", offset)].decode("latin-1")

        fields = [Field(name_at(n), t, o, kind, bool(array)) for n, t, o, kind, array in struct.iter_unpack("<HHHBB", parts["fields"])]
        bases = list(struct.iter_unpack("<HH", parts["bases"]))
        first_field = first_base = 0
        for name, field_count, base_count, kind, primitive, size in struct.iter_unpack("<6H", parts["types"]):
            pack.types.append(Type(name_at(name), kind, primitive, size,
                                   fields[first_field:first_field + field_count], bases[first_base:first_base + base_count]))
            first_field += field_count
            first_base += base_count

        pack.records = [Record(*values) for values in struct.iter_unpack("<IHH", parts["records"])]
        layouts = list(struct.iter_unpack("<HHH", parts["layouts"]))
        at = first_layout = 0
        for _, layout_count, object_bytes, text_bytes in struct.iter_unpack("<IIII", parts["blocks"]):
            objects = bytearray(parts["data"][at:at + object_bytes])
            at += object_bytes
            pack.blocks.append(Block(layouts[first_layout:first_layout + layout_count], objects, parts["data"][at:at + text_bytes]))
            at += text_bytes
            first_layout += layout_count
        return pack

    def write(self):
        record_of_block = {record.block: i for i, record in enumerate(self.records) if record.block != DEFINED_ELSEWHERE}
        parts = dict(self.raw)
        parts["records"] = b"".join(struct.pack("<IHH", r.id, r.type, r.block) for r in self.records)
        parts["blocks"] = b"".join(struct.pack("<IIII", record_of_block[i], len(b.layouts), len(b.objects), len(b.texts))
                                   for i, b in enumerate(self.blocks))
        parts["layouts"] = b"".join(struct.pack("<HHH", *layout) for b in self.blocks for layout in b.layouts)
        parts["data"] = b"".join(bytes(b.objects) + b.texts for b in self.blocks)
        header = bytearray(struct.pack("<4sI", b"KSLF", self.version))
        body = bytearray()
        start = 8 + 8 * len(SECTIONS)
        for name in SECTIONS:
            body += b"\0" * (-(start + len(body)) % 4)
            header += struct.pack("<II", start + len(body), len(parts[name]) // ITEM_SIZE[name])
            body += parts[name]
        return bytes(header + body)

    # Finding things -----------------------------------------------------------------------------

    def record(self, wanted):
        return next(r for r in self.records if r.id == wanted)

    def element_size(self, layout):
        return self.types[layout[0]].size if layout[2] == OBJECTS else 4

    def layout_starts(self, block):
        starts, at = [], 0
        for layout in block.layouts:
            at += -at % 4
            starts.append(at)
            at += layout[1] * self.element_size(layout)
        return starts

    def fields_of(self, type_index, offset=0):
        """(name, place, field) of every field, also those that come from base types and structs inside."""
        described = self.types[type_index]
        for base, base_offset in described.bases:
            yield from self.fields_of(base, offset + base_offset)
        for f in described.fields:
            yield f.name, offset + f.offset, f
            if f.kind == STRUCT and not f.is_array:
                for name, place, inner in self.fields_of(f.type, offset + f.offset):
                    yield f"{f.name}.{name}", place, inner

    def find(self, record, name):
        """Where a field of the record itself stands in its block, and what it is."""
        for found, place, f in self.fields_of(record.type):
            if found == name:
                return place, f
        raise KeyError(f"{self.types[record.type].name} has no field {name}")

    def references(self, block):
        """Every place in a block that holds the number of another record."""
        for layout, start in zip(block.layouts, self.layout_starts(block)):
            for i in range(layout[1]):
                at = start + i * self.element_size(layout)
                if layout[2] == RECORDS:
                    yield at
                elif layout[2] == OBJECTS:
                    for _, place, f in self.fields_of(layout[0], at):
                        if f.kind == RECORD and not f.is_array:
                            yield place

    # Changing things ----------------------------------------------------------------------------

    def set_number(self, record, name, value):
        place, f = self.find(record, name)
        form = "<I" if f.kind == ENUM else NUMBERS[self.types[f.type].primitive]
        struct.pack_into(form, self.blocks[record.block].objects, place, value)

    def set_text(self, record, name, value):
        block = self.blocks[record.block]
        texts = unscramble(block.texts) if self.version == 2 else block.texts
        struct.pack_into("<I", block.objects, self.find(record, name)[0], len(texts))
        texts += value.encode("latin-1") + b"\0"
        texts += b"\0" * (-len(texts) % 4)
        block.texts = scramble(texts) if self.version == 2 else texts

    def enum_items(self, record, name):
        return [item.name for item in self.types[self.find(record, name)[1].type].fields]


def take_out(source, wanted, new_id, references=None):
    """A new pack with one record of `source` under another number.

    `references` changes what the record points at: {"dynamics": id, "baseVehicle.paintJobs": id}; in a
    list it's the first one that changes. The game finds those records in its other packs.
    """
    old = source.record(wanted)
    old_block = source.blocks[old.block]
    block = Block(list(old_block.layouts), bytearray(old_block.objects), old_block.texts)
    starts = source.layout_starts(block)

    pointed_at = {}  # place -> (id, type)
    for place in source.references(block):
        index = struct.unpack_from("<I", block.objects, place)[0]
        if index != NOTHING:
            pointed_at[place] = (source.records[index].id, source.records[index].type)
    for name, new_target in (references or {}).items():
        place, f = source.find(old, name)
        if f.is_array:
            layout, first, count = struct.unpack_from("<HHI", block.objects, place)
            if count == 0:
                raise ValueError(f"the list {name} is empty")
            place = starts[layout] + 4 * first
        pointed_at[place] = (new_target, pointed_at[place][1])

    records = {target: Record(target, kind, DEFINED_ELSEWHERE) for target, kind in pointed_at.values()}
    if new_id in records:
        raise ValueError("the new number is one the record points at")
    records[new_id] = Record(new_id, old.type, 0)
    pack = Pack(source.version, dict(source.raw), source.types, [records[i] for i in sorted(records)], [block])
    number_of = {record.id: i for i, record in enumerate(pack.records)}
    for place, (target, _) in pointed_at.items():
        struct.pack_into("<I", block.objects, place, number_of[target])
    return pack


def new_number(name, taken):
    """A record number for a name that no pack uses yet. Below 2^31, so scripts see it as it is."""
    number = zlib.crc32(name.lower().encode("utf-8")) & 0x7FFFFFFF
    while number in taken or number == 0:
        number = (number + 1) & 0x7FFFFFFF
    return number
