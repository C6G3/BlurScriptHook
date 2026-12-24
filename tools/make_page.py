"""Builds natives/index.html, the reference to look things up in, from the .json files next to it.

    python tools/make_page.py
"""

import json
from pathlib import Path

PROJECT = Path(__file__).resolve().parent.parent
NATIVES = PROJECT / "natives"


def load(name):
    return json.loads((NATIVES / name).read_text(encoding="utf-8"))


def without_empty(item):
    """Leaves out what says nothing, to keep the page small."""
    return {key: value for key, value in item.items() if value not in (None, "", [], {}, False) or key == "default"}


def native(entry):
    return without_empty({
        "name": f'{entry["library"]}.{entry["name"]}',
        "arguments": entry["arguments"],
        "own": entry["from_game"],
        "types": entry["types"],
        "returns": entry["returns"],
        "fields": entry["fields"],
        "wants": entry["table_arguments"],
        "note": entry["note"],
        "tags": entry["tags"],
        "examples": entry["examples"],
        "address": entry["address"],
    })


def variable(entry):
    tags = ([] if entry["used"] else ["unused"]) + [tag for tag in ("save", "tried") if entry.get(tag)]
    return without_empty({key: value for key, value in entry.items() if key not in ("used", "save", "tried")} | {"tags": tags})


def main():
    tuning = load("tuning.json")
    data = {
        "natives": [native(entry) for entry in load("natives.json")],
        "variables": [variable(entry) for entry in tuning if entry["type"] != "command"],
        "commands": [variable(entry) for entry in tuning if entry["type"] == "command"],
        "enums": [{"name": group, "values": list(values.items())} for group, values in load("enums.json").items()],
    }
    # "</" would end the script element the data stands in.
    text = json.dumps(data, ensure_ascii=False, separators=(",", ":")).replace("</", "<\\/")
    template = (PROJECT / "tools" / "page.html").read_text(encoding="utf-8")
    page = NATIVES / "index.html"
    page.write_text(template.replace("/*DATA*/", text), encoding="utf-8", newline="\n")
    print(f"{page}: {page.stat().st_size // 1024} KB, " + ", ".join(f"{len(items)} {kind}" for kind, items in data.items()))


if __name__ == "__main__":
    main()
