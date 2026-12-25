"""Builds the reference from the facts in natives/*.json and the texts in natives/descriptions.

    python tools/make_page.py

Writes natives/index.html, the page to look things up in (it is also online, and natives.html in the game's folder), and
src/generated/natives.txt, what the plugin's console knows about them.
"""

import json
import re
from pathlib import Path

import native_descriptions
from native_facts import EXAMPLES

PROJECT = Path(__file__).resolve().parent.parent
NATIVES = PROJECT / "natives"


def load(name):
    return json.loads((NATIVES / name).read_text(encoding="utf-8"))


def without_empty(item):
    """Leaves out what says nothing, to keep the page small."""
    return {key: value for key, value in item.items() if value not in (None, "", [], {}, False) or key in ("default", "try")}


def rounded(value):
    """0.10000000149011612 is how a computer writes 0.1."""
    if isinstance(value, list):
        return [rounded(part) for part in value]
    return float(f"{value:.6g}") if isinstance(value, float) else value


def laid_out(code):
    """A call with a long table gets a line for each entry of the table."""
    call = re.fullmatch(r"([\w.]+\(){ (.*) }\)", code)
    if len(code) <= 100 or not call:
        return code
    entries, start, depth = [], 0, 0
    for i, letter in enumerate(call[2] + ","):
        depth += (letter in "{(") - (letter in "})")
        if letter == "," and depth == 0:
            entries.append(f"    {call[2][start:i].strip()},\n")
            start = i + 1
    return call[1] + "{\n" + "".join(entries) + "})"


def native(entry, texts):
    what, use = texts
    if "race" in entry["tags"]:  # the mark says it already
        use = re.sub(r"\s*(Only|Works only) in a race\.", "", use)
    return without_empty({
        "name": f'{entry["library"]}.{entry["name"]}',
        "what": what,
        "use": use,
        "arguments": re.sub(r",\s*", ", ", entry["arguments"]),
        "own": entry["from_game"],
        "types": entry["types"],
        "returns": entry["returns"],
        "fields": entry["fields"],
        "wants": entry["table_arguments"],
        "tags": entry["tags"],
        "examples": [example | {"code": laid_out(example["code"])} for example in entry["examples"]],
        "address": entry["address"],
    })


def variable(entry, texts):
    what, use = texts
    tags = ([] if entry["used"] else ["unused"]) + [tag for tag in ("save", "tried") if entry.get(tag)]
    facts = {key: rounded(value) for key, value in entry.items() if key not in ("used", "save", "tried")}
    if "range" in facts:
        facts["range"].sort()  # a few stand the wrong way round in the game
    if entry["name"] in EXAMPLES:
        facts["try"] = EXAMPLES[entry["name"]]
    elif entry["type"] in ("int", "float") and (advice := re.search(r"(?:^|\bset it to |\btry |\bto )(-?\d+(?:\.\d+)?)\b", use, re.I)):
        value = float(advice[1])
        low, high = facts.get("range", (value, value))
        if low <= value <= high and value != entry["default"]:
            facts["try"] = int(value) if value.is_integer() else value
    return without_empty(facts | {"what": what, "use": use, "tags": tags})


def enum(group, values, texts):
    about, use, meanings = texts
    return without_empty({"name": group, "what": about, "use": use,
                          "values": [[name, number, meanings.get(name, "")] for name, number in values.items()]})


def pieces(file):
    """The entries of script_helpers.lua and recipes.lua: --@ begins a group, --- an entry, comments and code follow."""
    found, group = [], ""
    for block in re.split(r"^(?=--@ |--- )", (NATIVES / file).read_text(encoding="utf-8"), flags=re.M):
        first, _, rest = block.partition("\n")
        if first.startswith("--@ "):
            group = first[4:].strip()
        elif first.startswith("--- "):
            lines = rest.split("\n")
            comments = [line[3:].strip() for line in lines if line.startswith("-- ")][:len(lines)]
            count = next(i for i, line in enumerate(lines) if not line.startswith("-- "))
            comments, code = comments[:count], "\n".join(lines[count:]).strip()
            entry = {"name": first[4:].strip(), "group": group, "code": code}
            texts = []
            for comment in comments:
                if comment == "tried":
                    entry["tags"] = ["tried"]
                elif comment.startswith("console: "):
                    entry["console"] = comment[9:]
                elif comment.startswith("Use: "):
                    entry["use"] = comment[5:]
                else:
                    texts.append(comment)
            found.append(entry | {"what": " ".join(texts)})
    return found


def groups_of(items, about):
    """What the first part of the names stands for."""
    return {group: without_empty(dict(zip(("what", "use"), about(group))))
            for group in dict.fromkeys(item["name"].split(".")[0] for item in items)}


def reference():
    functions, libraries = native_descriptions.natives()
    tuning_texts = native_descriptions.Tuning()
    enum_texts = native_descriptions.enums()
    tuning = load("tuning.json")
    natives = [native(entry, functions[f"{entry['library']}.{entry['name']}"]) for entry in load("natives.json")]
    settings = [variable(entry, tuning_texts.variable(entry["name"])) for entry in tuning if entry["type"] != "command"]
    commands = [variable(entry, tuning_texts.variable(entry["name"])) for entry in tuning if entry["type"] == "command"]
    parts = dict.fromkeys(item["name"].rsplit(".", 1)[0] for item in settings + commands)
    return {
        "natives": natives,
        "variables": settings,
        "commands": commands,
        "enums": [enum(group, values, enum_texts[group]) for group, values in load("enums.json").items()],
        "helpers": pieces("script_helpers.lua"),
        "recipes": pieces("recipes.lua"),
        # what the names have in common: a library, or a part such as "Perks.Barge"
        "libraries": groups_of(natives, libraries.get),
        "groups": groups_of(settings + commands, tuning_texts.part),
        "parts": {part: without_empty(dict(zip(("what", "use"), tuning_texts.part(part)))) for part in parts},
    }


def check(data):
    """The names that recipes and texts mention have to exist."""
    names = {item["name"] for kind in ("natives", "variables", "commands") for item in data[kind]}
    libraries = "|".join(data["libraries"])
    enums = {item["name"]: {value[0] for value in item["values"]} for item in data["enums"]}
    problems = []
    for item in data["recipes"] + data["helpers"]:
        text = item["code"] + "\n" + item.get("console", "")
        used = re.findall(rf"(?<![\w.])((?:{libraries})\.\w+)(?!\.\w)", text)
        used += [name for name in re.findall(r"""["']([A-Z]\w*(?:\.\w+)+)["']|(?:set|run) ([A-Z]\w*(?:\.\w+)+)""", text) for name in name if name]
        problems += [f"{item['name']}: there is no {name}" for name in used if name not in names]
        problems += [f"{item['name']}: there is no UIEnums.{group}.{value}"
                     for group, value in re.findall(r"UIEnums\.(\w+)\.(\w+)", text) if value not in enums.get(group, ())]
    for kind in ("natives", "variables", "commands", "enums"):
        for item in data[kind]:
            text = f"{item['what']} {item.get('use', '')}"
            problems += [f"{item['name']}: there is no {name}" for name in re.findall(rf"(?<![\w.])((?:{libraries})(?:\.\w+)+)", text)
                         if name not in names and not any(other.startswith(name + ".") for other in names)]
            problems += [f"{item['name']}: there is no UIEnums.{group}" for group in re.findall(r"UIEnums\.(\w+)", text) if group not in enums]
    if problems:
        raise SystemExit("\n".join(problems))


def write_page(data):
    # "</" would end the script element the data stands in.
    text = json.dumps(data, ensure_ascii=False, separators=(",", ":")).replace("</", "<\\/")
    template = (PROJECT / "tools" / "page.html").read_text(encoding="utf-8")
    page = NATIVES / "index.html"
    page.write_text(template.replace("/*DATA*/", text), encoding="utf-8", newline="\n")
    print(f"{page}: {page.stat().st_size // 1024} KB, " +
          ", ".join(f"{len(data[kind])} {kind}" for kind in ("natives", "variables", "commands", "enums", "helpers", "recipes")))


def write_list(data):
    """One native per line: name, arguments, returns, marks, what it does, its use, examples. After an empty line the
    tuning variables: name, marks, what it is, its use. Tabs stand between the parts."""
    lines = []
    for item in data["natives"]:
        marks = " ".join(tag for tag in item.get("tags", []) if tag != "tried")
        examples = " \x01 ".join(re.sub(r"\s+", " ", example["code"]) for example in item.get("examples", [])[:3])
        lines.append((item["name"], item.get("arguments", ""), ", ".join(item.get("returns", [])), marks, item["what"],
                      item.get("use", ""), examples))
    lines.append(())
    for item in sorted(data["variables"] + data["commands"], key=lambda item: item["name"].lower()):
        marks = " ".join(tag for tag in item["tags"] if tag != "tried") if "tags" in item else ""
        use = item.get("use") or data["parts"][item["name"].rsplit(".", 1)[0]].get("use", "")
        lines.append((item["name"], marks, item["what"], use))
    target = PROJECT / "src/generated/natives.txt"
    target.write_text("".join("\t".join(parts).replace("\n", " ") + "\n" for parts in lines), encoding="utf-8", newline="\n")
    print(f"{target}: {target.stat().st_size // 1024} KB")


def main():
    data = reference()
    check(data)
    write_page(data)
    write_list(data)


if __name__ == "__main__":
    main()
