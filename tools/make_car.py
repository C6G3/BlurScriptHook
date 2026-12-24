"""Makes add-on cars. The source of a car is a folder with readable files; what is made from it goes into the game.

    python tools/make_car.py list                                         the game's cars, colours and sounds
    python tools/make_car.py new addons/chiron --from Koenigsegg_CCXR_Stock    starts a car, with all values of that one
    python tools/make_car.py build addons/chiron                          puts it into <game>/addons/chiron

In the folder of a car:

    car.json        its name, its maker, its files, and everything the game knows about it
    handling.json   how it drives: weight, engine, gears, tyres, suspension
    hinges.json     where doors, boot and bumpers swing when they come loose
    sound.json      what its engine and exhaust sound like, from recordings: make_sound.py explains it. Without this
                    file, the car sounds like the one it was made from

Files that car.json can name, next to it or with a full path: "model", a 3D model of Blur (.model);
"wheels", the same for its wheels; "picture", the car for the menus, and "badge", the maker's logo (.png).

The game is expected in F:/Games/BLUR; --game gives another folder. Its files are only read.
"""

import argparse
import json
import re
import shutil
import struct
import sys
from pathlib import Path

import flask_pack
import flask_values
from game_files import Archive

CAR, PAINT, HANDLING, HINGES, MAKER, WHEELS = ("AmaxVehicle", "VEH_PaintJob", "RP_CarDynamics", "VEH_Constraints",
                                               "AmaxManufacturer", "AmaxWheelModel")
SOUND, SOUND_WIRING, SOUND_GRAPH = "AudioEntityProxy", "AudioEntityDef", "AudioObject"


# The game's data ------------------------------------------------------------------------------------


def read_files(game, endings=(".bin", ".xt")):
    """[(path, content)] of the files in cache/gamedata.pak."""
    archive = Archive(game / "cache" / "gamedata.pak")
    return [(name, archive.read(name)) for name in archive.names if name.endswith(endings)]


def read_packs(game):
    """{file name: Pack} of the packs that every part of the game uses."""
    return {name.rsplit("\\", 1)[-1]: flask_pack.Pack.read(content) for name, content in read_files(game) if "\\xt\\" in name}


def name_of(pack, record):
    """The text in the field "Name" of a record, or nothing."""
    place = next((place for name, place, f in pack.fields_of(record.type) if name.lower() == "name"
                  and pack.types[f.type].primitive == flask_values.TEXT), None)
    if place is None:
        return ""
    block = pack.blocks[record.block]
    texts = flask_pack.unscramble(block.texts) if pack.version == 2 else block.texts
    start = struct.unpack_from("<I", block.objects, place)[0]
    return texts[start:texts.index(b"\0", start)].decode("latin-1") if texts else ""


class Game:
    """The records of the game, to look things up."""

    def __init__(self, folder):
        self.packs = read_packs(folder)
        self.found = {r.id: (pack, r) for pack in self.packs.values() for r in pack.records if r.block != flask_pack.DEFINED_ELSEWHERE}
        self.names = {number: name_of(pack, r) for number, (pack, r) in self.found.items()}

    def named(self, type_name):
        """[(name, number)] of all records of a type, sorted by name."""
        return sorted(((self.names[number], number) for number, (pack, r) in self.found.items() if pack.types[r.type].name == type_name),
                      key=lambda entry: entry[0].lower())

    def pick(self, type_name, wanted):
        """By name, or by number (0x...) when several have the same name."""
        found = [number for name, number in self.named(type_name) if wanted.lower() in (name.lower(), f"0x{number:08x}")]
        if not found:
            raise SystemExit(f'nothing is called "{wanted}"; "list" shows the names')
        if len(found) > 1:
            print(f'{len(found)} are called "{wanted}"; taking 0x{found[0]:08x}')
        return found[0]

    def values(self, number):
        pack, record = self.found[number]
        return flask_values.read(pack, record, self.names)

    def schema(self, type_name):
        """A pack that has records of a type."""
        return next(pack for pack in self.packs.values() for r in pack.records
                    if r.block != flask_pack.DEFINED_ELSEWHERE and pack.types[r.type].name == type_name)


# JSON that people can read ----------------------------------------------------------------------------


def write_json(path, values):
    text = json.dumps(values, indent=2, ensure_ascii=False)
    # Lists of plain numbers, and small groups such as { "vx": 0, "vy": 1, "vz": 0 }, on one line.
    text = re.sub(r"\[\s+([^\[\]{}\"]*?)\s+\]", lambda m: "[" + re.sub(r"\s+", " ", m[1]) + "]", text)
    text = re.sub(r"\{\s+((?:\"\w+\": [-\d.e]+,?\s+){1,4})\}", lambda m: "{ " + re.sub(r"\s+", " ", m[1]).strip() + " }", text)
    path.write_text(text + "\n", encoding="utf-8", newline="\n")


def read_json(path):
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except json.JSONDecodeError as error:
        raise SystemExit(f"{path}, line {error.lineno}: {error.msg}") from None


# The commands -----------------------------------------------------------------------------------------


def show_list(given):
    game = Game(given.game)
    for title, type_name in (("cars", CAR), ("colours", PAINT)):
        print(f"\n{title}:")
        for name, number in game.named(type_name):
            print(f"  0x{number:08x}  {name}")
    graphs = {game.values(graph)["filename"].lower() for _, graph in game.named(SOUND_GRAPH)}
    wirings = {name for name, _ in game.named(SOUND_WIRING)}
    print("\nsounds of cars:")
    for name in sorted(wirings, key=str.lower):
        if f"{name}_engine.dat".lower() in graphs and f"{name}_AI" in wirings:
            print(f"  {name}")


def start_car(given):
    if (given.car / "car.json").exists():
        raise SystemExit(f"{given.car / 'car.json'} is there already")
    game = Game(given.values_from or given.game)
    car = game.values(game.pick(CAR, given.source))
    given.car.mkdir(parents=True, exist_ok=True)
    write_json(given.car / "handling.json", game.values(flask_values.number_in(car.pop("dynamics"))))
    write_json(given.car / "hinges.json", game.values(flask_values.number_in(car["baseVehicle"].pop("constraints"))))
    for made_when_built in ("Name", "Manufacturer", "LocString", "UiIconName"):
        car.pop(made_when_built)
    write_json(given.car / "car.json", {
        "made from": given.source, "maker": "", "name": given.car.name, "model": "", "wheels": "", "picture": "", "badge": "", "values": car})
    print(f"{given.car}: now give it a name in car.json, change what you like, then: make_car.py build {given.car}")


def build_car(given):
    import menu_files  # needs Pillow, the others don't

    recipe, key = read_json(given.car / "car.json"), given.car.resolve().name
    game = Game(given.game)
    base = game.pick(CAR, recipe["made from"])
    original = game.values(base)
    taken = set(game.found)
    text_numbers = {number for _, content in read_files(given.game, (".loc",)) for number in menu_files.read_text_numbers(content)}

    def file(field):
        path = given.car / recipe[field] if recipe.get(field) else None
        if path and not path.exists():
            raise SystemExit(f'car.json, "{field}": there is no {path}')
        return path

    def number_for(what):
        number = flask_pack.new_number(f"{key} {what}".strip(), taken)
        taken.add(number)
        return number

    texts, pictures = {}, {}

    def text_for(what, text):
        texts[f"ADDON_{what}_{key}".upper()] = (flask_pack.new_number(f"{key} {what} text", text_numbers), text)
        return texts[f"ADDON_{what}_{key}".upper()][0]

    # What the car points at: things of its own, or those of the car it was made from.
    records, handling = {}, {}
    number = recipe.get("number") or number_for("")
    if number in game.found:
        raise SystemExit(f"the game has something else under the number {number}")
    car = {"Name": original["Name"], "UiIconName": original["UiIconName"], "LocString": original["LocString"],
           "Manufacturer": original["Manufacturer"], "dynamics": original["dynamics"]} | recipe["values"]
    car["baseVehicle"] = {"constraints": original["baseVehicle"]["constraints"]} | car["baseVehicle"]
    if (given.car / "handling.json").exists():
        handling[number_for("handling")] = (HANDLING, read_json(given.car / "handling.json") | {"name": key})
        car["dynamics"] = flask_values.reference(next(iter(handling)))
    if (given.car / "hinges.json").exists():
        hinges = number_for("hinges")
        records[hinges] = (HINGES, read_json(given.car / "hinges.json"))
        car["baseVehicle"]["constraints"] = flask_values.reference(hinges)
    if recipe.get("name"):
        car["LocString"] = text_for("MODEL", recipe["name"])
    if recipe.get("maker"):
        maker = game.values(flask_values.number_in(original["Manufacturer"])) | {"Name": recipe["maker"], "LocString": text_for("MAKER", recipe["maker"])}
        if badge := file("badge"):
            maker |= {"UiTexture": f"man_{key}", "UiSquareTexture": False}
            pictures[f"man_{key}"] = (menu_files.fitted(menu_files.Image.open(badge), (256, 128)), False)
        maker_number = number_for("maker")
        records[maker_number] = (MAKER, maker)
        car["Manufacturer"] = flask_values.reference(maker_number)
    if picture := file("picture"):
        car["UiIconName"] = key
        pictures = {key: (menu_files.fitted(menu_files.Image.open(picture), (512, 512)), True)} | pictures

    sounds, wirings, files = {}, {}, {}  # files: place in the add-on -> content
    if (given.car / "sound.json").exists():
        import make_sound

        sound = read_json(given.car / "sound.json")
        files = make_sound.Maker(sound, given.car, Archive(given.game / "cache" / "root.pak")).make(key)
        graphs = {game.values(graph)["filename"].lower(): graph for _, graph in game.named(SOUND_GRAPH)}
        for ai, users in (("", ("vehicleAudioEntity",)),
                          ("_AI", ("aiVehicleAudioEntity", "aiVehicleAudioEntity_PS3", "aiBossBattleVehicleAudioEntity_PS3"))):
            wiring = json.dumps(game.values(game.pick(SOUND_WIRING, sound["like"] + ai)))
            for layer in make_sound.LAYERS:
                if f"audio/dat/{key}_{layer}{ai}.dat".lower() not in files:
                    continue
                graph = number_for(f"{layer} sound{ai}")
                sounds[graph] = (SOUND_GRAPH, {"filename": f"{key}_{layer}{ai}.dat"})
                wiring = wiring.replace(flask_values.reference(graphs[f"{sound['like']}_{layer}{ai}.dat".lower()]), flask_values.reference(graph))
            wirings[number_for(f"sound wiring{ai}")] = (SOUND_WIRING, json.loads(wiring) | {"name": key + ai})
            sounds[number_for(f"sound{ai}")] = (SOUND, {"EntityDef": flask_values.reference(list(wirings)[-1])})
            car |= dict.fromkeys(users, flask_values.reference(list(sounds)[-1]))

    copies = {}  # place in the add-on -> file
    if model := file("model"):
        car["Name"] = key  # the game looks for models/vehicles/<Name>.model
        copies[f"models/vehicles/{key}.model"] = model
    if wheels := file("wheels"):
        wheel_number = number_for("wheels")
        records[wheel_number] = (WHEELS, game.values(flask_values.number_in(car["wheelModel"])) | {"fileName": key})
        car["wheelModel"] = flask_values.reference(wheel_number)
        copies[f"models/vehicles/wheels/{key}.model"] = wheels
    for place, source in copies.items():
        if source.read_bytes()[:9] != b"  CPModel":
            raise SystemExit(f"{source} is not a 3D model of Blur")
    records[number] = (CAR, car)

    # Everything is known: write the add-on, in the place of an older one.
    out = (given.to or given.game / "addons") / key
    if out.exists():
        if not (out / f"{key}.bin").exists():
            raise SystemExit(f"{out} is there already, and it isn't this car")
        shutil.rmtree(out)
    out.mkdir(parents=True)
    (out / f"{key}.bin").write_bytes(flask_values.make(game.schema(CAR), records).write())
    # The game reads them in the order of their names. A sound looks up its wiring at once, so that comes before it.
    for name, made in (("handling", handling), ("sound wiring", wirings), ("sound", sounds)):
        if made:
            (out / f"{key} {name}.bin").write_bytes(flask_values.make(game.schema(next(iter(made.values()))[0]), made).write())
    for place, content in files.items():
        (out / place).parent.mkdir(parents=True, exist_ok=True)
        (out / place).write_bytes(content)
    if texts:
        (out / "loc").mkdir()
        (out / "loc" / f"{key}.loc").write_bytes(menu_files.text_table(texts))
    if pictures:
        (out / "ui" / "data").mkdir(parents=True)
        (out / "ui" / "data" / f"{key}.bpr").write_bytes(menu_files.picture_pack(pictures))
    for place, source in copies.items():
        (out / place).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, out / place)
    print(f"{out}: car {number}")
    for path in sorted(out.rglob("*")):
        if path.is_file():
            print(f"  {path.relative_to(out)}")


def main():
    options = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    options.add_argument("--game", type=Path, default=Path("F:/Games/BLUR"), help="the folder with Blur.exe")
    commands = options.add_subparsers(required=True, metavar="list | new | build")
    commands.add_parser("list").set_defaults(run=show_list)
    new = commands.add_parser("new")
    new.add_argument("car", type=Path, help="the folder to make for it; its name is the name of the add-on")
    new.add_argument("--from", dest="source", required=True, help="the car of the game it starts as")
    new.add_argument("--values-from", type=Path, help="another copy of the game, where you changed that car's data with 26Viewer")
    new.set_defaults(run=start_car)
    build = commands.add_parser("build")
    build.add_argument("car", type=Path, help="the folder with its car.json")
    build.add_argument("--to", type=Path, help="another folder than <game>/addons")
    build.set_defaults(run=build_car)
    given = options.parse_args()
    given.run(given)


if __name__ == "__main__":
    sys.exit(main())
