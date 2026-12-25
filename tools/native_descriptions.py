"""Reads natives/descriptions: what every function, variable, command and enum does, and its use.

    python tools/native_descriptions.py

checks that everything in natives/*.json has a description, and that no description is left over.

<Library>.txt      [Library] about | use
                   Name | what it does | use
tuning/*.txt       [Part.Of.The.Name] about | use
                   Name | what it is            or   Name | what it is | use
                   Several names may stand in front, separated by commas. In the brackets # stands for any number (and
                   for that number again in the texts) and * for any one name. A more precise part goes before a less
                   precise one, and a longer one before a shorter one.
Enums.txt          [Group] about | use
                   Value | meaning
"""

import json
import re
import sys
from functools import lru_cache
from pathlib import Path

NATIVES = Path(__file__).resolve().parent.parent / "natives"
FOLDER = NATIVES / "descriptions"


def read_sections(file):
    """[(name, about, use, {name: (what, use)})] of a file."""
    sections = []
    for number, line in enumerate(file.read_text(encoding="utf-8").splitlines(), 1):
        line = line.strip()
        if not line:
            continue
        header = re.match(r"\[([^\]]+)\]\s*(.*)$", line)
        if header:
            about, _, use = header.group(2).partition(" | ")
            sections.append((header.group(1), about.strip(), use.strip(), {}))
            continue
        parts = [part.strip() for part in line.split(" | ")]
        if len(parts) not in (2, 3) or not sections:
            raise ValueError(f"{file.name}, line {number}: {line}")
        for name in parts[0].split(","):
            sections[-1][3][name.strip()] = (parts[1], parts[2] if len(parts) == 3 else "")
    return sections


def natives():
    """{"Amax.LoadCar": (what, use)} and {"Amax": (about, use)}"""
    functions, libraries = {}, {}
    for file in sorted(FOLDER.glob("*.txt")):
        if file.stem == "Enums":
            continue
        for library, about, use, entries in read_sections(file):
            libraries[library] = (about, use)
            functions |= {f"{library}.{name}": texts for name, texts in entries.items()}
    return functions, libraries


def enums():
    """{group: (about, use, {value: meaning})}"""
    return {group: (about, use, {value: what for value, (what, _) in entries.items()})
            for group, about, use, entries in read_sections(FOLDER / "Enums.txt")}


@lru_cache(maxsize=None)
def pattern_of(section):
    """[Perks.Gift.Vehicle#] stands for every number, [A.*] for every name in that place."""
    return re.compile(re.escape(section).replace(r"\#", r"(\d+)").replace(r"\*", r"([^.]+)") + "$")


class Tuning:
    def __init__(self):
        self.sections = [section for file in sorted((FOLDER / "tuning").glob("*.txt")) for section in read_sections(file)]

    @lru_cache(maxsize=None)
    def fitting(self, place):
        """[(section, number)] for "Perks.Gift.Vehicle3", the most precise one first."""
        found = []
        for section in self.sections:
            if match := pattern_of(section[0]).match(place):
                number = next((group for group in match.groups() if group.isdigit()), None)
                found.append((not re.search(r"[#*]", section[0]), len(section[0]), section, number))
        found.sort(key=lambda entry: entry[:2], reverse=True)
        return [(section, number) for _, _, section, number in found]

    def part(self, place):
        """(about, use) of a part of the names, such as "Perks.Barge"."""
        def first(index):
            return next((filled(section[index], number) for section, number in self.fitting(place) if section[index]), "")
        return first(1), first(2)

    def variable(self, name):
        """(what, use) of a variable or command; the use is empty when only that of its part is known."""
        place, leaf = name.rsplit(".", 1)
        for section, number in self.fitting(place):
            if leaf in section[3]:
                return tuple(filled(text, number) for text in section[3][leaf])
        return "", ""


def filled(text, number):
    return text.replace("#", number) if number else text


def check():
    def load(name):
        return json.loads((NATIVES / name).read_text(encoding="utf-8"))

    problems = []
    functions, libraries = natives()
    known = {f"{entry['library']}.{entry['name']}" for entry in load("natives.json")}
    problems += [f"no description: {name}" for name in sorted(known - functions.keys())]
    problems += [f"no such function: {name}" for name in sorted(functions.keys() - known)]
    problems += [f"no introduction: {name}" for name in sorted({name.split(".")[0] for name in known} - libraries.keys())]

    tuning = Tuning()
    names = {entry["name"] for entry in load("tuning.json")}
    problems += [f"no description: {name}" for name in sorted(names) if not tuning.variable(name)[0]]
    used = {(section[0], name.rsplit(".", 1)[1]) for name in names for section, _ in tuning.fitting(name.rsplit(".", 1)[0])}
    problems += [f"no such variable: [{section[0]}] {leaf}" for section in tuning.sections for leaf in section[3]
                 if (section[0], leaf) not in used]

    groups, described = load("enums.json"), enums()
    problems += [f"no description: UIEnums.{name}" for name in sorted(groups.keys() - described.keys())]
    problems += [f"no such enum: {name}" for name in sorted(described.keys() - groups.keys())]
    problems += [f"no such value: UIEnums.{group}.{value}" for group, (_, _, values) in described.items() for value in values
                 if value not in groups.get(group, {value: 0})]

    print("\n".join(problems) or f"{len(functions)} functions, {len(names)} variables and commands, {len(described)} enums: all described")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(check())
