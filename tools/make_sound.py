"""Gives an add-on car the sound of a real engine, made from recordings of it. make_car.py does that for every
car that has a sound.json. To hear beforehand what it will be like, a run up and down through the revs:

    python tools/make_sound.py addons/chiron build/chiron.wav

The game has no recording that follows the revs. It plays short loops, each recorded at steady revs, faster or
slower, and fades from one to the next. This cuts such loops out of a recording in which the revs go up: it
takes the turns of the engine near the revs that are needed, brings them to exactly the same length, and joins
runs of them in a new order. sound.json says where the recordings are:

    "like"         the sound of a car of the game ("Dodge_V10") whose wiring is used: which loop plays at which revs,
                   how loud, through which filters. It should have a similar engine (turbo, number of cylinders)
    "recordings"   a sound file of GTA V (.awc), or a folder with .wav files
    "engine", "exhaust"   the names of the recordings: {"idle": standing still, "pull": revs going up on full throttle,
                   "overrun": revs going down with the foot off}
    "revs"         the revs of recordings, where the file doesn't say them: {"my idle": 846, "my pull": [[0, 1000], [6.5, 7000]]},
                   which is 1,000 rpm at the start and 7,000 after 6.5 seconds. A .awc says them, but not for the idle; that
                   is worked out if it isn't given
    "sounds"       other sounds of the wiring that get a recording: {"Viper_turbo_bov": "dump_valve"}
    "change"       numbers of the wiring that change, by the names 26Viewer shows in the game's audio/dat/*.dat. That is
                   the first number of a component, or all points of a curve (null: stays as it is):
                   {"engine": {"EngineFilter": 240}, "controller": {"RPM": [[0.08, 0.08], [0.85, 0.85]]}}
"""

import json
import sys
from dataclasses import dataclass
from pathlib import Path

import numpy as np

import sound_files
from game_files import Archive
from sound_files import CURVE, LOOPS, ONE_SHOTS, TABLES, Graph, Sound

RATE, AI_RATE = 48000, 36000  # the game's own sounds have these, those of other drivers' cars the lower one
WHOLE = 384                   # frames of a loop are a multiple of this, as in the game
SECONDS = 1.5                 # of a loop, about
OVERLAP = 0.2                 # of a cycle: this far two runs reach into each other
REVS = 10000                  # the wiring counts revs in units of this
LAYERS = ("engine", "exhaust", "controller")  # the last has no sounds: it works out the revs and the throttle


# Turns of the engine ----------------------------------------------------------------------------------
# A cycle is two turns of the crankshaft, in which every cylinder fires once: 120 / rpm seconds.


def find_cycles(recording, revs):
    """Where every cycle begins, from roughly known revs: each looks like the one before, so its length is where
    the two match best."""
    points = [[0, revs]] if isinstance(revs, (int, float)) else revs
    times, values = zip(*points)
    samples, rate = recording.samples, recording.rate
    marks = [0.05 * rate]
    while True:
        at = marks[-1]
        expected = 120 * rate / np.interp(at / rate, times, values)
        length = int(expected)
        lags = np.arange(int(expected * 0.96), int(expected * 1.04) + 2)
        if at + length + lags[-1] + 1 > len(samples):
            return np.array(marks)
        now = samples[int(at):int(at) + length]
        later = np.lib.stride_tricks.sliding_window_view(samples[int(at) + lags[0]:int(at) + lags[-1] + length], length)
        match = later @ now / np.sqrt((later ** 2).sum(axis=1) * (now @ now) + 1e-12)
        marks.append(at + lags[match.argmax()])


def find_revs(recording):
    """The revs of an engine that stands still: every line of its spectrum is a multiple of its cycle."""
    spectrum = np.abs(np.fft.rfft(recording.samples * np.hanning(len(recording.samples)), 1 << 19))
    level = np.log(spectrum / np.median(spectrum) + 1e-3)
    trial = np.arange(550, 1400, 0.5)
    lines = np.arange(1, 49)[:, None] * trial / 120 * (1 << 19) / recording.rate
    between = lines * (1 - 0.5 / np.arange(1, 49)[:, None])
    return float(trial[(level[np.rint(lines).astype(int)] - level[np.rint(between).astype(int)]).mean(axis=0).argmax()])


def take(samples, places):
    """The recording at places between its samples."""
    reach = np.arange(-7, 9)
    whole = np.floor(places).astype(int)
    distance = places[:, None] - whole[:, None] - reach
    weights = np.sinc(distance) * np.sinc(distance / 8)
    return (np.pad(samples, 16)[np.clip(whole[:, None] + reach + 16, 0, len(samples) + 31)] * weights).sum(axis=1)


def make_loop(recording, revs, channels=1, seed=(0,)):
    """(a loop that sounds like this engine at steady revs, its exact revs). Each channel gets another order of runs."""
    marks = recording.marks
    speeds = 120 * recording.rate / np.diff(marks)
    revs = float(np.clip(revs, speeds.min() * 1.02, speeds.max() * 0.99))
    spread = 0.03
    while (near := np.flatnonzero(np.abs(speeds[1:-1] / revs - 1) < spread) + 1).size < 12 and spread < 0.15:
        spread += 0.01
    first, available = near[0], near[-1] - near[0] + 1

    needed = max(3, round(SECONDS * revs / 120))
    frames = max(1, round(needed * 120 / revs * RATE / WHOLE)) * WHOLE
    turn = np.arange(frames) * needed / frames  # which cycle of the loop every sample belongs to
    cycles = [recording.samples[int(a):int(b)] for a, b in zip(marks, marks[1:])]
    level = np.array([np.sqrt((cycle ** 2).mean()) for cycle in cycles])
    evened = np.clip(np.median(level[near]) / np.maximum(level, 1e-6), 0.5, 2)
    edges = np.array([np.abs(np.diff(cycle, 3)).max() for cycle in cycles])
    odd = edges > 2 * np.median(edges[near])  # a crack or a pop, which one would hear every time the loop starts over

    out = np.zeros((frames, channels))
    for channel in range(channels):
        for at, start, length in _runs(first, available, needed, odd, np.random.default_rng([*seed, channel])):
            for around in (-needed, 0, needed):  # what comes before the start of the loop is also its end
                place = turn - at + around       # in cycles, from the start of the run
                inside = np.flatnonzero((place > -OVERLAP) & (place < length + OVERLAP))
                place = place[inside]
                fade = np.clip(np.minimum(place + OVERLAP, length + OVERLAP - place) / (2 * OVERLAP), 0, 1)
                cycle = np.clip(start + place, 0, len(marks) - 1.001)
                volume = np.sin(fade * np.pi / 2) ** 2 * np.interp(cycle, np.arange(len(evened)) + 0.5, evened)
                out[inside, channel] += volume * take(recording.samples, np.interp(cycle, np.arange(len(marks)), marks))
    return out, needed * 120 * RATE / frames


def _runs(first, available, needed, odd, random):
    """[(place in the loop, first cycle, cycles)]: long runs that don't repeat each other, without odd cycles."""
    count = 1 if available >= needed else max(2, round(needed / max(3, available // 2)))
    ends = np.round(np.linspace(0, needed, count + 1)).astype(int)
    out, last = [], None
    for at, end in zip(ends, ends[1:]):
        choices = np.arange(first, first + max(1, available - (end - at) + 1))
        strange = np.array([odd[choice:choice + end - at].sum() for choice in choices])
        choices = choices[strange == strange.min()]
        if last is not None and len(choices) > 2:
            choices = choices[np.argsort(np.abs(choices - last))[len(choices) // 2:]]
        last = int(random.choice(choices))
        out.append((int(at), last, int(end - at)))
    return out


# Loudness ---------------------------------------------------------------------------------------------


def loudness(samples):
    """In decibels, the way ears weigh it (ITU-R BS.1770), of a sound at 48 kHz."""
    turn = np.exp(-2j * np.pi * np.fft.rfftfreq(len(samples)))
    ears = (np.polyval([1.19839281, -2.69169619, 1.53512486], turn) / np.polyval([0.73248077, -1.69065929, 1], turn)
            * np.polyval([1, -2, 1], turn) / np.polyval([0.99007225, -1.99004745, 1], turn))
    power = np.abs(np.fft.rfft(samples, axis=0) * ears[:, None]) ** 2
    return 10 * np.log10(2 * power.sum() / len(samples) ** 2 / samples.shape[1] + 1e-12)


def fade_of_game(place):
    """The game fades every loop in again when it starts over: the first 64 samples play at a tenth of their
    volume, the next at a fifth, and so on."""
    return 1 - 0.9025 ** (place // 64 + 1.0)


def faded(samples):
    return samples * fade_of_game(np.arange(len(samples)))[:, None]


def ease_in(samples):
    """Makes up for most of that."""
    return samples * np.minimum(1 / fade_of_game(np.arange(len(samples))), 2)[:, None]


def resampled(samples, rate, new_rate):
    """A loop at another sampling rate; without what is too high for it."""
    frames = round(len(samples) * new_rate / rate)
    spectrum = np.fft.rfft(samples, axis=0)
    kept = np.zeros((frames // 2 + 1, samples.shape[1]), complex)
    size = min(len(kept), len(spectrum))
    kept[:size] = spectrum[:size]
    return np.fft.irfft(kept, frames, axis=0) * frames / len(samples)


# From a recipe to the files -----------------------------------------------------------------------------


@dataclass
class RevLoop:
    """A sound of the wiring that follows the revs."""
    part: sound_files.Part
    wave: str
    revs: float
    kind: str  # idle, pull or overrun


def rev_loops(graph):
    """Its loops of the engine, what it breathes in, and the exhaust. A supercharger is left as it is."""
    found = []
    for part in graph.parts:
        ours = part.kind in LOOPS and part.name.startswith(("Engine", "Induction", "Exhaust"))
        curve = graph.source(part.at + 0x10) if ours else None
        if curve and curve.kind == CURVE and graph.source(curve.at) and graph.source(curve.at).name == "RPMInput":
            x, y = graph.points(curve)[-1]
            wave = graph.text(part.at + 4)
            found.append(RevLoop(part, wave, graph.number(x) / graph.number(y) * REVS, "overrun" if "decel" in wave.lower() else "pull"))
    slowest = min((loop.revs for loop in found if loop.kind == "pull"), default=0)
    for loop in found:
        if loop.kind == "pull" and loop.revs < 1.2 * slowest and loop.revs < 1200:
            loop.kind = "idle"
    return found


def _change(graph, part, value):
    if not isinstance(value, list):
        graph.set_number(part.at if part.kind == sound_files.NUMBER else part.at + 4, value)
        return
    points = graph.points(part) if part.kind == CURVE else []
    if len(points) != len(value):
        raise SystemExit(f"{part.name} is a curve with {len(points)} points" if points else f"{part.name} is not a curve")
    for places, new in zip(points, value):
        for at, number in zip(places, new):
            if number is not None:
                graph.set_number(at, number)


def _usual_loudness(own, loops, revs):
    """How loud the game's own loops are at these revs: a smooth curve through all of them."""
    at, levels = [loop.revs for loop in loops], [loudness(faded(own[loop.wave].samples)) for loop in loops]
    return float(np.polyval(np.polyfit(at, levels, min(2, len(loops) - 1)), np.clip(revs, min(at), max(at))))


class Maker:
    def __init__(self, recipe, folder, archive):
        self.recipe, self.archive = recipe, archive
        place = folder / recipe["recordings"]
        self.file = sound_files.read_awc(place) if place.is_file() else None
        self.folder, self.cache = place, {}

    def recording(self, name, kind=None):
        if name not in self.cache:
            if self.file is None:
                found = sound_files.read_wav(self.folder / f"{name}.wav")
            elif sound_files.hash_of(name) in self.file:
                found = self.file[sound_files.hash_of(name)]
            else:
                raise SystemExit(f"{self.folder} has no sound {name}")
            revs = self.recipe.get("revs", {}).get(name)
            if kind == "idle" and revs is None:
                revs = find_revs(found)
                print(f'{name} turns at {revs:.0f} rpm. If that is wrong, say it in "revs"')
            if revs is not None:
                found.marks = find_cycles(found, revs)
            if kind and found.marks is None:
                raise SystemExit(f'"revs" has to say how fast the engine turns in {name}')
            self.cache[name] = found
        return self.cache[name]

    def graph(self, name):
        return Graph(self.archive.read(f"\\audio\\dat\\{name}.dat"))

    def bank(self, name):
        return sound_files.read_bank(self.archive.read(f"\\audio\\{name}.baf"))[1]

    def make(self, name):
        """The files of the sound: {place in the add-on: content}. `name` is what the sound will be called."""
        like = self.recipe["like"]
        files, listed = {}, []
        sounds, plan = {}, {}  # what goes into the bank, and what was done to each sound of the wiring
        for ai in ("", "_AI"):
            bank, rate = name + ai, AI_RATE if ai else RATE
            for layer in LAYERS:
                changes = self.recipe.get("change", {}).get(layer, {})
                if layer not in self.recipe and not changes:
                    continue  # that of the game does it
                graph = self.graph(f"{like}_{layer}{ai}")
                if not ai and layer in self.recipe:
                    self._make_sounds(graph, layer, sounds, plan)
                self._rewire(graph, bank, plan)
                for part, value in changes.items():
                    if not ai or any(one.name == part for one in graph.parts):  # the wiring for other drivers' cars is simpler
                        _change(graph, graph.part(part), value)
                graph.name = f"{name}_{layer}{ai}"
                used = {graph.text(part.at) for part in graph.parts if part.kind in (*LOOPS, *ONE_SHOTS, *TABLES)}
                needed = [f"{one}.baf" for one in sorted(used, key=lambda one: (one != bank, one))] or ["nil"]
                listed.append(",".join([graph.name + ".dat", *needed, ";"]))
                files[f"audio/dat/{graph.name}.dat".lower()] = bytes(graph.data)
            stored = {key: Sound(ease_in(resampled(sound.samples, RATE, rate) if ai else sound.samples) if sound.loops else
                                 resampled(sound.samples, RATE, rate) if ai else sound.samples, rate, sound.loops) for key, sound in sounds.items()}
            files[f"audio/{bank}.baf".lower()] = sound_files.write_bank(bank, stored)
        files[f"audio/{name}.wbl".lower()] = "".join(line + "\r\n" for line in listed).encode("latin-1")
        return files

    def _make_sounds(self, graph, layer, sounds, plan):
        """Makes a sound for every one the wiring plays, as loud as the game's own."""
        loops = rev_loops(graph)
        own = self.bank(graph.text(loops[0].part.at))
        for loop in loops:
            source = self.recording(self.recipe[layer][loop.kind], loop.kind)
            wanted_revs = min(loop.revs, REVS / 2) if loop.kind == "overrun" else loop.revs
            tries = [make_loop(source, wanted_revs, LOOPS[loop.part.kind], [len(sounds), number]) for number in range(5)]
            samples, revs = min(tries, key=lambda made: np.abs(made[0][0]).max())  # as quiet as possible where it starts over
            part = loop.part.name.removesuffix("Sound").rstrip("0123456789").lower()
            wave = f"{part}_{loop.kind}_{round(revs)}"
            while wave in sounds:
                wave += "b"
            alike = [one for one in loops if (one.kind == "overrun") == (loop.kind == "overrun") and one.part.name.lower().startswith(part)]
            self._keep(sounds, plan, loop.wave, wave, Sound(samples, RATE), _usual_loudness(own, alike, revs), revs)
        for part in graph.parts:
            if part.kind in ONE_SHOTS and (name := self.recipe.get("sounds", {}).get(graph.text(part.at + 4))):
                source, replaced = self.recording(name), graph.text(part.at + 4)
                places = np.arange(int(len(source.samples) * RATE / source.rate)) * source.rate / RATE
                samples = np.repeat(take(source.samples, places)[:, None], ONE_SHOTS[part.kind], axis=1)
                self._keep(sounds, plan, replaced, name[-31:].lower(), Sound(samples, RATE, loops=False), loudness(own[replaced].samples))

    @staticmethod
    def _keep(sounds, plan, replaced, wave, sound, wanted, revs=None):
        """Stores a sound as loud as it can be, and notes how much quieter or louder the wiring has to play it."""
        sound.samples *= 0.9 / np.abs(sound.samples).max()
        sounds[wave] = sound
        plan[replaced] = (wave, wanted - loudness(sound.samples), revs)

    @staticmethod
    def _rewire(graph, bank, plan):
        for part in graph.parts:
            if part.kind not in (*LOOPS, *ONE_SHOTS) or graph.text(part.at + 4) not in plan:
                continue
            wave, gain, revs = plan[graph.text(part.at + 4)]
            graph.set_text(part.at, bank)
            graph.set_text(part.at + 4, wave)
            graph.set_number(part.at + 0x1C, graph.number(part.at + 0x1C) + gain)
            if revs:
                x, y = graph.points(graph.source(part.at + 0x10))[-1]
                graph.set_number(x, 2 * revs / REVS)
                graph.set_number(y, 2.0)


# Listening --------------------------------------------------------------------------------------------


class Player:
    """Works out what a sound graph does while the revs and the throttle change: the volume and the speed of its
    loops. Its filters are only imitated, and pops, blow-off and damage are left out."""

    def __init__(self, graph, banks, inputs):
        self.graph, self.banks, self.inputs = graph, banks, inputs
        self.length = len(inputs["RPMInput"])

    def value(self, at):
        """A number that may come from another component, for every step of the time."""
        source = self.graph.source(at)
        return np.full(self.length, self.graph.number(at + 4)) if source is None else self.output(source)

    def output(self, part):
        graph, at = self.graph, part.at
        if part.name in self.inputs:
            return self.inputs[part.name]
        if part.kind == sound_files.NUMBER:
            return np.full(self.length, graph.number(at))
        if part.kind == CURVE:
            x = [graph.number(place) for place, _ in graph.points(part)]
            y = np.array([self.value(place - 4) for _, place in graph.points(part)])
            given = self.output(graph.source(at))
            step = np.clip(np.searchsorted(x, given) - 1, 0, len(x) - 2)
            share = np.clip((given - np.take(x, step)) / np.maximum(np.take(x, step + 1) - np.take(x, step), 1e-9), 0, 1)
            every = np.arange(self.length)
            return y[step, every] * (1 - share) + y[step + 1, every] * share
        if part.kind in (0x24, 0x25):  # Sum, Product
            items = np.array([self.value(at + 4 + 8 * i) for i in range(graph.count(at))])
            return items.sum(axis=0) if part.kind == 0x24 else items.prod(axis=0)
        if part.kind == 0x37:  # Array: one of its items, chosen by a number
            items = np.array([self.value(at + 0x10 + 8 * i) for i in range(graph.count(at + 0x0C))])
            chosen = np.clip(self.output(graph.source(at)) - graph.number(at + 8), 0, len(items) - 1).astype(int)
            return items[chosen, np.arange(self.length)]
        if part.kind == 0x28:  # Exponent
            return self.output(graph.source(at)) ** graph.number(at + 8)
        if part.kind in (0x34, 0x2D, 0x1A):  # Envelope, Spring, LowPass: smooth a value
            return self.output(graph.source(at))
        return np.zeros(self.length)

    def loop(self, part):
        """What a looping sound plays."""
        bank, wave = self.graph.text(part.at), self.graph.text(part.at + 4)
        sound = self.banks[bank][wave]
        speed = self.value(part.at + 0x10) * sound.rate / RATE
        volume = self.value(part.at + 0x20) * 10 ** (self.value(part.at + 0x18) / 20)
        out = np.zeros((self.length * STEP, 2))
        if volume.max() > 1e-4:
            times = np.arange(self.length * STEP) / STEP
            place = np.cumsum(np.interp(times, np.arange(self.length), speed)) % len(sound.samples)
            whole = place.astype(int)
            share = (place - whole)[:, None]
            out += (sound.samples[whole] * (1 - share) + sound.samples[(whole + 1) % len(sound.samples)] * share)
            out *= (np.interp(times, np.arange(self.length), volume) * fade_of_game(whole))[:, None]
        return out

    def mixer(self, name):
        """The sum of what a mixer gets, with the volume of every channel and its own."""
        out, graph = np.zeros((self.length * STEP, 2)), self.graph
        part = next((part for part in graph.parts if part.name == name), None)
        if part is None:
            return out
        channels = {0x44: 20, 0x49: 68}[part.kind]
        at = part.at + 0x14 + 4 * graph.count(part.at + 0x10)
        for _ in range(graph.count(part.at + 0x12)):
            loop = graph.source(at + channels - 4)
            if loop and loop.kind in LOOPS:
                volume = self.value(at + 8) * 10 ** (self.value(at) / 20)
                out += self.loop(loop) * np.repeat(volume, STEP)[:, None]
            at += channels
        return out * np.repeat(self.value(part.at + 8) * 10 ** (self.value(part.at) / 20), STEP)[:, None]


STEP = 480  # samples: the volumes and speeds change 100 times a second


def filtered(samples, low=0.0, high=1e9, lifted=None):
    """Without what is below or above these frequencies, about as the game's filters do it. `lifted` is
    (a frequency, decibels): around it the sound gets louder."""
    at = np.fft.rfftfreq(len(samples), 1 / RATE)[:, None] + 1e-9
    change = 1 / np.sqrt(1 + (low / at) ** 4) / np.sqrt(1 + (at / high) ** 4)
    if lifted:
        middle, gain = lifted[0], 10 ** (lifted[1] / 40)
        away, around = (at ** 2 - middle ** 2) ** 2, (2 * at * middle) ** 2
        change = change * np.sqrt((away + around * gain ** 2) / (away + around / gain ** 2))
    return np.fft.irfft(np.fft.rfft(samples, axis=0) * change, len(samples), axis=0)


def listen(graphs, banks):
    """A run through the revs: standing still, full throttle up to 7,000 rpm, and back with the foot off."""
    times = np.arange(0, 13, STEP / RATE)
    revs = np.interp(times, [0, 1.5, 7.5, 8, 12, 13], [0.08, 0.08, 0.7, 0.7, 0.08, 0.08])
    throttle = np.interp(times, [0, 1.5, 1.6, 8, 8.1, 13], [0, 0, 1, 1, 0, 0])
    inputs = {"RPMInput": revs, "ThrottleAdjustedInput": throttle, "ForcedInductionInput": np.ones(len(times)),
              "CarOverallDamageLevelInput": np.full(len(times), 2.0)}
    engine, exhaust = (Player(graph, banks, inputs) for graph in graphs)

    def number(name, place, otherwise=0.0):
        return next((engine.graph.number(part.at + place) for part in engine.graph.parts if part.name == name), otherwise)

    front = filtered(engine.mixer("EngineMixer"), low=number("EngineFilter", 4), lifted=(number("EngineEQ", 4, 1000), number("EngineEQ", 0x24)))
    front += filtered(engine.mixer("InductionMixer"), high=960) + engine.mixer("SuperchargerMixer")
    front *= 10 ** (number("GlobalEngineVolume", 0) / 20)
    behind = filtered(exhaust.mixer("ExhaustMixer"), low=90)
    pressed = np.repeat(throttle, STEP)[:, None]
    behind = filtered(behind, high=9600) * pressed + filtered(behind, high=960) * (1 - pressed)
    return front, behind


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    folder, target = Path(sys.argv[1]), Path(sys.argv[2])
    archive, name, files = Archive(Path("F:/Games/BLUR/cache/root.pak")), folder.resolve().name, {}
    if (folder / "sound.json").exists():  # otherwise it is a sound of the game, to compare
        files = Maker(json.loads((folder / "sound.json").read_text(encoding="utf-8")), folder, archive).make(name)

    def content(place):
        return files.get(place.lower()) or archive.read("\\" + place.replace("/", "\\"))

    graphs = [Graph(content(f"audio/dat/{name}_{layer}.dat")) for layer in ("engine", "exhaust")]
    used = {graph.text(part.at) for graph in graphs for part in graph.parts if part.kind in LOOPS}
    front, behind = listen(graphs, {bank: sound_files.read_bank(content(f"audio/{bank}.baf"))[1] for bank in used})
    both = front + behind
    sound_files.write_wav(target, both * 0.9 / np.abs(both).max(), RATE)
    print(f"{target}: {len(both) / RATE:.0f} s, up to 7,000 rpm and back")


if __name__ == "__main__":
    main()
