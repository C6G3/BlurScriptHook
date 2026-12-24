"""Tries your add-ons with the game's own code, without starting the game.

    python tests/packs.py "F:/Games/BLUR"
    python tests/packs.py "F:/Games/BLUR" --packed      as one file each, the way others would get them

Shows whether the game takes every pack and finds every file in the folder "addons". Build the project
first (build.ps1). Nothing in the folder of the game changes.
"""

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

PROJECT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(PROJECT / "tools"))
import make_car
import make_pak
import sound_files
from game_files import Archive

# The data packs the game reads when it starts, in its order.
GAME_PACKS = [
    *(rf"\gamedata\xt\{name}.bin" for name in (
        "racingphysics", "amax", "rldatabase", "air", "vehicles", "drivers", "driveranimation.animtrees",
        "driveranimation.cycles", "driveranimation.cyclegroups", "pickups", "crowd", "splitscreen", "scoring",
        "achievements", "socialnetworking", "dlc pack offer e deployed", "singleplayer")),
    r"\gamedata\levels\global\actorpack.xt",
    r"\gamedata\xt\finalracebook.bin",
]
SOUND_PACKS = [r"\gamedata\xt\audioentities.bin", r"\gamedata\xt\audio.bin"]  # when it starts its sound


def sound_files_of(add_ons):
    """{path: content} of the sound files of all add-ons."""
    found = {}
    for add_on in add_ons.iterdir():
        if add_on.name.startswith("_"):
            continue
        if add_on.is_dir():
            files = {name: content for name, (content, _) in make_pak.read_add_on(add_on).items()}
        elif add_on.suffix.lower() == ".pak":
            archive = Archive(add_on)
            files = {name: archive.read(name) for name in archive.names if name.startswith("\\audio\\")}
        else:
            continue
        found |= {name: content for name, content in files.items() if name.startswith("\\audio\\")}
    return found


def prepare_sounds(files, sounds, archive, folder):
    """Puts everything into the folder that the game needs to start its sound with these files of add-ons."""
    (folder / "sound").mkdir()
    for place, path in enumerate(SOUND_PACKS):
        (folder / "sound" / f"{place} {path.rsplit(chr(92), 1)[-1]}").write_bytes(files[path])
    lists = archive.read(r"\audio\datbanklists.wbl")
    lines = [line for line in lists.decode("latin-1").splitlines() if line.lower().startswith(("car_common", "reflection"))]
    lines += [line for name, content in sounds.items() if name.endswith(".wbl") for line in content.decode("latin-1").splitlines()]
    wanted = {r"\audio\datbanklists.wbl"} | {f"\\audio\\{word.lower()}" for line in lines for word in line.split(",") if word.endswith(".baf")}
    graphs = [sound_files.Graph(content) for name, content in sounds.items() if name.endswith(".dat")]
    played = [(graph.text(part.at), graph.text(part.at + 4)) for graph in graphs for part in graph.parts
              if part.kind in (*sound_files.LOOPS, *sound_files.ONE_SHOTS)]
    wanted |= {name for name in archive.names if name.startswith("\\audio\\dat\\")}
    for name in wanted - sounds.keys():
        target = folder / name[1:]
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(archive.read(name))
    (folder / "sounds.txt").write_text("".join(f"{bank}\t{sound}\n" for bank, sound in dict.fromkeys(played)), encoding="latin-1")


def main():
    options = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    options.add_argument("game", type=Path, help="the folder with Blur.exe")
    options.add_argument("--addons", type=Path, help='another folder than "addons" in the folder of the game')
    options.add_argument("--packed", action="store_true", help="pack every add-on first (tools/make_pak.py) and try the files")
    given = options.parse_args()

    program = PROJECT / "build/tests/Release/blur_packs.exe"
    if not program.exists():
        raise SystemExit("Run build.ps1 first.")
    files = dict(make_car.read_files(given.game))
    add_ons = given.addons or given.game / "addons"
    with tempfile.TemporaryDirectory(dir=PROJECT / "build") as folder, tempfile.TemporaryDirectory(dir=PROJECT / "build") as packed:
        for place, path in enumerate(GAME_PACKS):
            name = path.rsplit("\\", 1)[-1]
            (Path(folder) / f"{place:02} {name}").write_bytes(files[path])
        if sounds := sound_files_of(add_ons):
            prepare_sounds(files, sounds, Archive(given.game / "cache" / "root.pak"), Path(folder))
        if given.packed:
            for add_on in (path for path in add_ons.iterdir() if path.is_dir()):
                (Path(packed) / f"{add_on.name}.pak").write_bytes(make_pak.make_archive(make_pak.read_add_on(add_on)))
        return subprocess.run([program, given.game / "Blur.exe", folder, packed if given.packed else add_ons]).returncode


if __name__ == "__main__":
    sys.exit(main())
