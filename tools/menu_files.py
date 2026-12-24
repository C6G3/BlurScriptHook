"""Writes what a car needs in the menus: a table of texts (.loc) and a pack of pictures (.bpr)."""

import struct

from PIL import Image

LANGUAGES = ("en", "fr", "de", "it", "es")


def read_text_numbers(data):
    """The numbers of all texts in a .loc file."""
    keys_at = 16 + struct.unpack_from("<I", data, 24)[0]
    count = struct.unpack_from("<I", data, keys_at)[0]
    return {struct.unpack_from("<I", data, keys_at + 8 + 8 * i)[0] for i in range(count)}


def text_table(texts):
    """A .loc file with {name: (number, text)}. A text is the same in every language, or {"en": ..., "de": ...}."""
    def table(entries):
        out, strings, at = struct.pack("<II", len(entries), 8), b"", 8 + 8 * len(entries)
        for number, content in entries:
            out += struct.pack("<II", number, at + len(strings))
            strings += content
        return out + strings

    def in_language(text, code):
        return (text.get(code) or text["en"] if isinstance(text, dict) else text).encode("utf-16-le") + b"\0\0"

    names = table([(number, name.encode("latin-1") + b"\0") for name, (number, _) in sorted(texts.items())])
    tables = [table([(number, in_language(text, code)) for number, text in sorted(texts.values(), key=lambda entry: entry[0])])
              for code in LANGUAGES]
    names_at = 28 + 24 * len(LANGUAGES)
    first = names_at + len(names)
    out = struct.pack("<4sIIIIII", b"OLTX", 1, 16, first - 16, 12, len(LANGUAGES), names_at - 16)
    at = first
    for code, content in zip(LANGUAGES, tables):
        out += struct.pack("<16sII", code.encode(), at, len(content))
        at += len(content)
    return out + names + b"".join(tables)


def fitted(picture, size):
    """The picture on a see-through one of this size, as large as it fits."""
    picture = picture.convert("RGBA")
    scale = min(size[0] / picture.width, size[1] / picture.height)
    small = picture.resize((max(1, round(picture.width * scale)), max(1, round(picture.height * scale))), Image.LANCZOS)
    out = Image.new("RGBA", size)
    out.paste(small, ((size[0] - small.width) // 2, (size[1] - small.height) // 2))
    return out


def picture_pack(pictures):
    """A .bpr file with {name: (picture, premultiplied)}. The colours are stored as they are (A8R8G8B8)."""
    ARGB, LEVELS = 6, 2
    records, names, pixels = b"", b"", b""
    for i, (name, (picture, premultiplied)) in enumerate(pictures.items()):
        content = b""
        for level in range(LEVELS):
            small = picture.resize((picture.width >> level, picture.height >> level), Image.LANCZOS) if level else picture
            if premultiplied:  # the edge of a car picture is drawn over the menu this way
                small = small.convert("RGBa")
            content += small.tobytes("raw", "BGRa" if premultiplied else "BGRA")
        size = 0 if i == len(pictures) - 1 else 28
        records += struct.pack("<HHIHHII4H", size, len(names), len(pixels), 1, 0, len(content), 0, ARGB, LEVELS, picture.width, picture.height)
        names += name.encode("latin-1") + b"\0"
        pixels += content
    names += b"\0" * (-(len(names)) % 4)
    return struct.pack("<4sBBHIII", b"2RZB", 3, 2, len(records) + len(names), len(records), len(pixels), 0) + records + names + pixels
