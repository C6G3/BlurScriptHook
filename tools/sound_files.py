"""Reads and writes the files a sound consists of: Blur's banks (.baf) and graphs (.dat), and recordings (.awc, .wav).

A bank holds sounds, a graph says how they are played: which one at which revs, how loud, through which
filters. Both formats are described in docs/formats/blur.md of the 26Viewer project.
"""

import struct
import wave
from dataclasses import dataclass

import numpy as np

# Banks ------------------------------------------------------------------------------------------------

ADPCM, FRAME, FRAME_BYTES = 7, 64, 33  # 64 samples become 33 bytes: filter and scale, then 4 bits for each
FILTERS = np.array([(0.0, 0.0), (0.9375, 0.0), (1.796875, -0.8125), (1.53125, -0.859375), (1.90625, -0.9375)])
WAVE_HEAD = struct.Struct("<4sII32sIIfIIIIHBB")
FULL = 32768.0  # the loudest sample


@dataclass
class Sound:
    samples: np.ndarray  # one column per channel, 1.0 is the loudest
    rate: int
    loops: bool = True


def read_bank(data):
    """(name of the bank, {name: Sound})."""
    if data[:4] != b"BANK":
        raise SystemExit("this is not a sound bank of Blur")
    at, _, count = struct.unpack_from("<III", data, 4)
    sounds = {}
    for _ in range(count):
        _, size, kind, name, place, length, _, _, _, rate, frames, loops, _, channels = WAVE_HEAD.unpack_from(data, at)
        if kind == ADPCM:
            samples = _decode(np.frombuffer(data, np.uint8, length, place), channels)[:frames]
            sounds[name.split(b"\0")[0].decode("latin-1")] = Sound(samples / FULL, rate, bool(loops))
        at += size
    return data[0x12:0x32].split(b"\0")[0].decode("latin-1"), sounds


def write_bank(name, sounds):
    """A bank with {name: Sound}."""
    encoded = _encode([sound.samples * FULL for sound in sounds.values()])
    head = struct.pack("<4sIIIH32s2x", b"BANK", 0x34, 4, len(sounds), 0, name.encode("latin-1"))
    place, heads, contents = len(head) + len(sounds) * WAVE_HEAD.size, b"", b""
    for (key, sound), data in zip(sounds.items(), encoded):
        if len(key) > 31:
            raise SystemExit(f"the name {key} is too long for a sound bank")
        heads += WAVE_HEAD.pack(b"WAVE", WAVE_HEAD.size, ADPCM, key.encode("latin-1"), place + len(contents) + 8, len(data), 1.0, 25, 0,
                                sound.rate, len(sound.samples), sound.loops, 4, sound.samples.shape[1])
        contents += struct.pack("<4sI", b"DATA", len(data) + 8) + data
    return head + heads + contents


def _decode(data, channels):
    """Decodes all frames of a sound, with one column per channel."""
    count = len(data) // (FRAME_BYTES * channels)
    frames = data[:count * channels * FRAME_BYTES].reshape(count, channels, FRAME_BYTES)
    filters, scales = FILTERS[np.minimum(frames[..., 0] >> 4, 4)], 4096.0 * 0.5 ** (frames[..., 0] & 15)
    codes = np.stack([frames[..., 1:] & 15, frames[..., 1:] >> 4], axis=-1).reshape(count, channels, FRAME).astype(int)
    steps = np.where(codes > 7, codes - 16, codes) * scales[..., None]
    out = np.zeros((count * FRAME, channels))
    before, older = np.zeros(channels), np.zeros(channels)
    for number in range(count):
        for i in range(FRAME):
            value = steps[number, :, i] + before * filters[number, :, 0] + older * filters[number, :, 1]
            out[number * FRAME + i] = value
            before, older = value, before
    return out


def _encode(sounds):
    """Encodes many sounds side by side, which is much faster than one after the other. For every frame it
    tries each filter with a few scales, decodes as the game does, and keeps what comes nearest."""
    lanes = [sound[:, channel] for sound in sounds for channel in range(sound.shape[1])]
    counts = [-(-len(lane) // FRAME) for lane in lanes]
    order = sorted(range(len(lanes)), key=lambda i: -counts[i])  # so that finished ones are at the end
    padded = np.zeros((len(lanes), max(counts), FRAME))
    for row, i in enumerate(order):
        padded[row].reshape(-1)[:len(lanes[i])] = lanes[i]
    coded = np.zeros((len(lanes), max(counts), FRAME_BYTES), np.uint8)
    before, older = np.zeros(len(lanes)), np.zeros(len(lanes))
    for number in range(max(counts)):
        active = sum(count > number for count in counts)
        coded[:active, number], before[:active], older[:active] = _encode_frame(padded[:active, number], before[:active], older[:active])
    done = {i: coded[row, :counts[i]] for row, i in enumerate(order)}
    out, lane = [], 0
    for sound in sounds:
        channels = sound.shape[1]
        out.append(np.stack([done[lane + channel] for channel in range(channels)], axis=1).tobytes())
        lane += channels
    return out


def _encode_frame(wanted, before, older):
    tries = 3  # scales for each filter
    first, second = FILTERS[:, 0], FILTERS[:, 1]
    history = np.concatenate([older[:, None], before[:, None], wanted], axis=1)
    missing = wanted[:, None] - history[:, None, 1:-1] * first[None, :, None] - history[:, None, :-2] * second[None, :, None]
    needed = np.abs(missing).max(axis=2) / 7.5
    fitting = np.floor(np.log2(4096.0 / np.maximum(needed, 4096.0 / 2 ** 15)))
    shifts = np.clip(fitting[:, :, None] + np.arange(tries) - 1, 0, 12).reshape(len(wanted), -1)
    scale = 4096.0 * 0.5 ** shifts
    c1, c2 = np.repeat(first, tries), np.repeat(second, tries)
    h1, h2 = np.repeat(before[:, None], len(c1), 1), np.repeat(older[:, None], len(c1), 1)
    codes, error = np.zeros((*shifts.shape, FRAME), int), np.zeros(shifts.shape)
    for i in range(FRAME):
        expected = h1 * c1 + h2 * c2
        code = np.clip(np.rint((wanted[:, i, None] - expected) / scale), -8, 7)
        value = expected + code * scale
        error += (value - wanted[:, i, None]) ** 2
        codes[:, :, i] = code
        h1, h2 = value, h1
    best, rows = error.argmin(axis=1), np.arange(len(wanted))
    kept = codes[rows, best] & 15
    frame = np.zeros((len(wanted), FRAME_BYTES), np.uint8)
    frame[:, 0] = (best // tries) << 4 | shifts[rows, best].astype(int)
    frame[:, 1:] = kept[:, 0::2] | kept[:, 1::2] << 4
    return frame, h1[rows, best], h2[rows, best]


# Graphs -----------------------------------------------------------------------------------------------

# The bytes of a component behind its kind, and the lists in it: (place of the length, bytes for each).
_SIZES = {0x00: 8, 0x01: 12, 0x02: 8, 0x03: 4, 0x04: 16, 0x06: 4, 0x07: 12, 0x08: 8, 0x09: 4, 0x0A: 4, 0x0B: 8, 0x0C: 4, 0x0D: 8,
          0x0E: 4, 0x0F: 8, 0x10: 4, 0x11: 8, 0x12: 4, 0x13: 8, 0x14: 8, 0x17: 0xA8, 0x18: 0x30, 0x19: 0x40, 0x1A: 0x10, 0x1C: 0x20,
          0x1D: 0x28, 0x20: 0x14, 0x23: 0x18, 0x28: 0x10, 0x2B: 8, 0x2C: 8, 0x2D: 0x18, 0x2F: 8, 0x33: 8, 0x34: 0x38, 0x36: 0x30,
          0x38: 8, 0x70: 0x24, 0x76: 12, 0x77: 12, 0x78: 12, 0x79: 0x24, 0x7A: 0x24, 0x7B: 0x24, 0x82: 0x24, 0x8E: 0x2C, 0x8F: 0x2C,
          0x90: 0x2C, 0x91: 0x2C, 0x92: 0x2C, 0x93: 0x2C, 0x94: 0x3C, 0x95: 0x3C, 0x96: 0x3C, 0x9A: 0x3C, 0x9C: 0x3C, 0xA3: 0x3C,
          0xA4: 0x3C, 0xA5: 0x3C, 0xA6: 0x40, 0xA7: 0x40, 0xA8: 0x40, 0xAA: 0x24, 0xBE: 0x20, 0xBF: 12, 0xC0: 0x14, 0xC1: 12,
          0xC3: 0x84, 0xC6: 0x1C, 0xC7: 0x10, 0xCA: 0x38, 0xCC: 0x38, 0xCD: 0x1C, 0xCF: 0x1C, 0xD0: 0x1C, 0xD2: 0x1C, 0xD6: 0x18,
          0xD7: 0x18}
_LISTS = {0x15: (0x14, (0x10, 12)), 0x21: (0x10, (0x0C, 32)), 0x22: (0x10, (0x0C, 8)), 0x24: (8, (4, 8)), 0x25: (8, (4, 8)),
          0x29: (8, (4, 8)), 0x2A: (8, (4, 8)), 0x37: (0x14, (0x10, 8)), 0x3B: (0x34, (0x30, 4)), 0x3C: (0x34, (0x30, 4)),
          0x3D: (0x3C, (0x34, 4), (0x38, 4)), 0x3E: (0x3C, (0x34, 4), (0x38, 4)), 0x3F: (0x3C, (0x38, 2)), 0x40: (0x3C, (0x38, 4)),
          0xBD: (8, (4, 4)), 0xC2: (12, (8, 16)), 0xD9: (0x18, (0x14, 4)), 0xDA: (0x18, (0x14, 4))}
_MIXERS = {0x44: (0x18, 20), 0x45: (0x18, 36), 0x46: (0x3C, 20), 0x47: (0x4C, 20), 0x48: (0x18, 36), 0x49: (0x18, 68), 0x4A: (0x18, 132),
           0x4B: (0x5C, 36), 0x4C: (0x9C, 68), 0x4F: (0x18, 20), 0x50: (0x28, 20), 0x51: (0x18, 20), 0xC4: (0x28, 20), 0xC5: (0x20, 20)}
_LISTS |= {kind: (size, (size - 4, 4), (size - 2, each)) for kind, (size, each) in _MIXERS.items()}

NUMBER, CURVE = 0x00, 0x15
LOOPS, ONE_SHOTS, TABLES = {0x3F: 1, 0x40: 2}, {0x3B: 1, 0x3C: 2}, {0x3D: 1, 0x3E: 2}  # kinds that play a sound, with its channels


@dataclass
class Part:
    """A component of a graph. `at` is where its values begin."""
    kind: int
    name: str
    at: int


class Graph:
    """How a sound is played (.dat): components, wired together. Its numbers and texts can be changed."""

    def __init__(self, data):
        self.data = bytearray(data)
        magic, version, _, self.texts, _, count = struct.unpack_from("<4sHHIII", data)
        if magic != b"JBOA" or version != 11:
            raise SystemExit("this is not a sound graph of Blur")
        self.parts, at = [], 0x18
        for _ in range(count):
            kind = struct.unpack_from("<I", data, at)[0]
            self.parts.append(Part(kind, self.text(at + 4), at + 8))
            size, *lists = _LISTS[kind] if kind in _LISTS else (_SIZES[kind],)
            at += 4 + size + sum(struct.unpack_from("<H", data, at + 4 + place)[0] * each for place, each in lists)
        self.known = {}  # texts that were added

    def part(self, name):
        found = next((part for part in self.parts if part.name == name), None)
        if found is None:
            raise SystemExit(f"the graph {self.name} has no {name}")
        return found

    @property
    def name(self):
        return self.text(0x0C)

    @name.setter
    def name(self, text):
        self.set_text(0x0C, text)

    def text(self, at):
        start = self.texts + struct.unpack_from("<I", self.data, at)[0]
        return self.data[start:self.data.index(0, start)].decode("latin-1")

    def set_text(self, at, text):
        if text not in self.known:
            self.known[text] = len(self.data) - self.texts
            self.data += text.encode("latin-1") + b"\0"
        struct.pack_into("<I", self.data, at, self.known[text])

    def number(self, at):
        return struct.unpack_from("<f", self.data, at)[0]

    def set_number(self, at, value):
        struct.pack_into("<f", self.data, at, value)

    def count(self, at):
        return struct.unpack_from("<H", self.data, at)[0]

    def source(self, at):
        """The component a value comes from, or None when it is a fixed number."""
        index = struct.unpack_from("<H", self.data, at)[0]
        return self.parts[index] if index < len(self.parts) else None

    def points(self, curve):
        """[(place of x, place of y)] of a curve."""
        return [(curve.at + 0x10 + 12 * i, curve.at + 0x18 + 12 * i) for i in range(self.count(curve.at + 0x0C))]


# Recordings -------------------------------------------------------------------------------------------

_DATA, _FORMAT, _GRAINS = 0x55, 0xFA, 0x5A
_STEPS = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157,
          173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707,
          1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635,
          13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767]
_STEP_CHANGES = [-1, -1, -1, -1, 2, 4, 6, 8]


@dataclass
class Recording:
    samples: np.ndarray  # one channel, 1.0 is the loudest
    rate: int
    marks: np.ndarray | None = None  # where each turn of the engine's cycle begins, if the file says so


def read_wav(path):
    with wave.open(str(path), "rb") as file:
        if file.getsampwidth() != 2:
            raise SystemExit(f"{path}: only .wav files with 16 bits can be read")
        samples = np.frombuffer(file.readframes(file.getnframes()), "<i2").reshape(-1, file.getnchannels()) / FULL
        return Recording(samples.mean(axis=1), file.getframerate())


def write_wav(path, samples, rate):
    samples = np.clip(np.rint(np.atleast_2d(samples.T).T * FULL), -FULL, FULL - 1).astype("<i2")
    with wave.open(str(path), "wb") as file:
        file.setparams((samples.shape[1], 2, rate, 0, "NONE", None))
        file.writeframes(samples.tobytes())


def hash_of(name):
    """The number GTA V knows a name by."""
    if name.lower().startswith("0x"):
        return int(name, 16) & 0x1FFFFFFF
    number = 0
    for letter in name.lower().encode("latin-1"):
        number = (number + letter) * 1025 & 0xFFFFFFFF
        number ^= number >> 6
    number = number * 9 & 0xFFFFFFFF
    number ^= number >> 11
    return number * 32769 & 0x1FFFFFFF


def read_awc(path):
    """The sounds of a .awc file of GTA V: {number of the name: Recording}. Engines come with grains, one per cycle."""
    data = path.read_bytes()
    magic, _, flags, count, _ = struct.unpack_from("<4sHHII", data)
    if magic != b"ADAT" or flags & 0xE:
        raise SystemExit(f"{path} is locked or has one long sound: save its sounds as .wav files with 26Viewer")
    at = 16 + (2 * count if flags & 1 else 0)
    heads = struct.unpack_from(f"<{count}I", data, at)
    at += 4 * count
    recordings = {}
    for head in heads:
        chunks = {}
        for _ in range(head >> 29):
            word = struct.unpack_from("<Q", data, at)[0]
            chunks[word >> 56] = data[word & 0xFFFFFFF:][:word >> 28 & 0xFFFFFFF]
            at += 8
        if _DATA in chunks and _FORMAT in chunks:
            length, _, rate, codec = struct.unpack_from("<IiH9xB", chunks[_FORMAT])
            samples = np.frombuffer(chunks[_DATA], "<i2") if codec == 0 else _decode_ima(chunks[_DATA])
            grains = chunks.get(_GRAINS, b"")
            marks = [struct.unpack_from("<I", grains, place)[0] for place in range(0, len(grains) - 4, 12)]
            recordings[head & 0x1FFFFFFF] = Recording(samples[:length] / FULL, rate, np.array(marks, float) if marks else None)
    return recordings


def _decode_ima(data):
    out, value, index = [], 0, 0
    for at, byte in enumerate(data):
        place = at % 2048
        if place == 0:
            index, value = min(byte, 88), struct.unpack_from("<h", data, at + 2)[0]
        elif place > 3:
            for code in (byte & 15, byte >> 4):
                step = _STEPS[index]
                change = (step >> 3) + (step if code & 4 else 0) + (step >> 1 if code & 2 else 0) + (step >> 2 if code & 1 else 0)
                value = max(-32768, min(32767, value - change if code & 8 else value + change))
                index = max(0, min(88, index + _STEP_CHANGES[code & 7]))
                out.append(value)
    return np.array(out, float)
