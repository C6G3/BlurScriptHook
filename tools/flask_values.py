"""A record of a data pack as readable values, and back: the numbers behind a car, as JSON.

    values = read(pack, record, names)   {"mass": 1179.0, "engine": {...}, "gearRatios": [2.62, ...]}
    pack = make(schema, {number: ("RP_CarDynamics", values)})

Lists may have any length. A reference to another record is written "-> 0x3dc98afc Koenigsegg_CCXR_Stock";
only the number counts, the name is for you. Where the game keeps something more special than the field
asks for (a hinge where any joint fits), "@type" names it.

Several fields can point at one thing, and the game relies on that: it numbers the parts of a sound's wiring, and
the connections between them know only where those parts are. Such a thing is one and the same dict here, and stays
one when it is written. A JSON file has a copy for every field; that is fine for cars, but not for wirings.
"""

import struct

import numpy as np

import flask_pack
from flask_pack import ENUM, FLAGS, NOTHING, OBJECTS, POINTER, POINTERS, RECORD, RECORDS, STRUCT

BOOL, LONG, UNSIGNED_LONG, FLOAT, DOUBLE, TEXT = 1, 5, 9, 10, 11, 12
FORMS = {1: "<I", 2: "<i", 4: "<i", 5: "<q", 6: "<I", 7: "<I", 8: "<I", 9: "<Q", 10: "<f", 11: "<d", 14: "<I"}
NO_LIST = (0xFFFF, 0xFFFF, 0)


def read(pack, record, names=None):
    """All values of a record, in the order the game has them. `names` are those of records, by number."""
    return _Reader(pack, pack.blocks[record.block], names or {}).object(record.type, 0)


def reference(number, names=None):
    """How a reference to a record is written."""
    return f"-> 0x{number:08x} {(names or {}).get(number, '')}".rstrip()


def number_in(text):
    """The number in a reference."""
    return int(text.split()[1], 16)


def replace_references(values, changes, seen=None):
    """Lets values point at other records: {number: new number}."""
    seen = set() if seen is None else seen
    if id(values) in seen:
        return
    seen.add(id(values))
    for key, value in values.items() if isinstance(values, dict) else enumerate(values):
        if isinstance(value, (dict, list)):
            replace_references(value, changes, seen)
        elif isinstance(value, str) and value.startswith("-> 0x") and number_in(value) in changes:
            values[key] = reference(changes[number_in(value)])


class _Reader:
    def __init__(self, pack, block, names):
        self.pack, self.block, self.names = pack, block, names
        self.starts = pack.layout_starts(block)
        self.texts = flask_pack.unscramble(block.texts) if pack.version == 2 else block.texts
        self.known = {}  # (layout, element) -> values, of everything a field can point at

    def object(self, type_index, at):
        described = self.pack.types[type_index]
        values = {}
        for base, offset in described.bases:
            values.update(self.object(base, at + offset))
        for f in described.fields:
            values[f.name] = self.list(f, at + f.offset) if f.is_array else self.value(f.kind, f.type, at + f.offset)
        return values

    def list(self, f, at):
        layout, first, count = struct.unpack_from("<HHI", self.block.objects, at)
        if count == 0:
            return []
        if f.kind == STRUCT:
            return [self.element(layout, first + i) for i in range(count)]
        size = self.pack.element_size(self.block.layouts[layout])
        return [self.value(f.kind, f.type, self.starts[layout] + (first + i) * size) for i in range(count)]

    def element(self, layout, number):
        if (layout, number) not in self.known:
            self.known[layout, number] = values = {}
            type_index = self.block.layouts[layout][0]
            values |= self.object(type_index, self.starts[layout] + number * self.pack.types[type_index].size)
        return self.known[layout, number]

    def value(self, kind, type_index, at):
        described = self.pack.types[type_index]
        raw = struct.unpack_from("<I", self.block.objects, at)[0]
        if kind == STRUCT:
            return self.object(type_index, at)
        if kind == ENUM:
            return described.fields[raw].name if raw < len(described.fields) else raw
        if kind == FLAGS:
            return [item.name for i, item in enumerate(described.fields) if raw >> i & 1]
        if kind == RECORD:
            return None if raw == NOTHING else reference(self.pack.records[raw].id, self.names)
        if kind == POINTER:
            if raw == NOTHING:
                return None
            values = self.element(raw & 0xFFFF, raw >> 16)
            real = self.block.layouts[raw & 0xFFFF][0]
            if real != type_index:
                values["@type"] = self.pack.types[real].name
            return values
        if described.primitive == TEXT:
            return self.texts[raw:self.texts.index(b"\0", raw)].decode("latin-1") if self.texts else ""
        number = struct.unpack_from(FORMS[described.primitive], self.block.objects, at)[0]
        if described.primitive == BOOL:
            return bool(number)
        return float(str(np.float32(number))) if described.primitive == FLOAT else number


def make(schema, records):
    """A new pack with {number: (type, values)}. `schema` is a pack of the game that knows these types."""
    type_of = {t.name: i for i, t in enumerate(schema.types)}
    known = {record.id: record.type for record in schema.records}
    mentioned = {}  # number -> type, of every record that is only pointed at

    def note(number, expected):
        mentioned.setdefault(number, known.get(number, expected))
        return 0

    for name, values in records.values():
        _Builder(schema, note).block(type_of[name], values)
    own = list(records)
    everything = [flask_pack.Record(number, type_of[records[number][0]], own.index(number)) for number in own]
    everything += [flask_pack.Record(number, kind, flask_pack.DEFINED_ELSEWHERE) for number, kind in mentioned.items() if number not in records]
    everything.sort(key=lambda record: record.id)
    place = {record.id: i for i, record in enumerate(everything)}
    blocks = [_Builder(schema, lambda number, _: place[number]).block(type_of[name], values) for name, values in records.values()]
    return flask_pack.Pack(schema.version, dict(schema.raw), schema.types, everything, blocks)


class _Builder:
    def __init__(self, pack, number_of):
        self.pack, self.number_of = pack, number_of
        self.layouts, self.parts, self.texts, self.text_at = [], [], bytearray(), {}
        self.place_of, self.pointers = {}, []  # where things are, and the fields that still have to point at one

    def block(self, type_index, values):
        self.add(type_index, OBJECTS, [values])
        while self.pointers:  # after all lists, because what a field points at can be in one
            layout, at, expected, value = self.pointers.pop(0)
            if id(value) not in self.place_of:
                self.add(self.type_of(value, expected), OBJECTS, [value])
            number, element = self.place_of[id(value)]
            struct.pack_into("<HH", self.parts[layout], at, number, element)
        objects = bytearray()
        for part in self.parts:
            objects += b"\0" * (-len(objects) % 4) + part
        texts = bytes(self.texts) + b"\0" * (-len(self.texts) % 4)
        return flask_pack.Block(self.layouts, objects, flask_pack.scramble(texts) if self.pack.version == 2 else texts)

    def add(self, type_index, kind, items):
        """A layout with these items. Returns its number."""
        number, size = len(self.layouts), self.pack.types[type_index].size if kind == OBJECTS else 4
        self.layouts.append((type_index, len(items), kind))
        self.parts.append(bytearray(size * len(items)))
        for i, item in enumerate(items):
            if kind == OBJECTS and self.pack.types[type_index].kind == STRUCT:
                if self.place_of.setdefault(id(item), (number, i)) != (number, i):
                    raise ValueError(f"a {self.pack.types[type_index].name} is in two places")
                self.object(number, type_index, i * size, item)
            else:
                self.value(number, {OBJECTS: self.pack.types[type_index].kind, POINTERS: POINTER, RECORDS: RECORD}[kind],
                           type_index, i * size, item)
        return number

    def object(self, layout, type_index, at, values):
        described = self.pack.types[type_index]
        for base, offset in described.bases:
            self.object(layout, base, at + offset, values)
        for f in described.fields:
            if f.name not in values:
                raise KeyError(f"{described.name} needs a value for {f.name}")
            if f.is_array:
                items = values[f.name]
                kind = {RECORD: RECORDS, POINTER: POINTERS}.get(f.kind, OBJECTS)
                place = (self.add(f.type, kind, items), 0, len(items)) if items else NO_LIST
                struct.pack_into("<HHI", self.parts[layout], at + f.offset, *place)
            else:
                self.value(layout, f.kind, f.type, at + f.offset, values[f.name])

    def type_of(self, value, expected):
        name = value.get("@type")
        return expected if name is None else next(i for i, t in enumerate(self.pack.types) if t.name == name)

    def value(self, layout, kind, type_index, at, value):
        described, form = self.pack.types[type_index], "<I"
        if kind == STRUCT:
            self.object(layout, type_index, at, value)
            return
        if kind == ENUM:
            names = [item.name for item in described.fields]
            if value not in names and not isinstance(value, int):
                raise ValueError(f"{value} isn't one of {', '.join(names)}")
            raw = names.index(value) if value in names else value
        elif kind == FLAGS:
            names = [item.name for item in described.fields]
            raw = sum(1 << names.index(name) for name in value)
        elif kind == RECORD:
            raw = NOTHING if value is None else self.number_of(number_in(value), type_index)
        elif kind == POINTER:
            raw = NOTHING
            if value is not None:
                self.pointers.append((layout, at, type_index, value))
        elif described.primitive == TEXT:
            if value not in self.text_at:
                self.text_at[value] = len(self.texts)
                self.texts += value.encode("latin-1") + b"\0"
            raw = self.text_at[value]
        else:
            raw, form = value, FORMS[described.primitive]
        struct.pack_into(form, self.parts[layout], at, raw)
