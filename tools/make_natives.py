"""Builds the reference of Blur's native functions and tuning variables.

    python tools/make_natives.py "[game folder]/Blur.exe" research

Reads your own Blur.exe and what the two research programs wrote into the research folder:
natives_decompiled.c (Ghidra, tools/ghidra) and tuning_raw.json, scripts_raw.json (blur_dump).
Writes natives/natives.json, natives/tuning.json, natives/enums.json and the short list that is
built into the plugin, src/generated/natives.txt.
"""

import collections
import json
import re
import sys
from pathlib import Path

import lua_calls
from blur_exe import BlurExe, split_words
from native_notes import ONLINE_LIBRARIES, ONLINE_WORDS, TRIED, WITHOUT_EFFECT, changes_save, note_of

PROJECT = Path(__file__).resolve().parent.parent
LUA_TYPES = {1: "boolean", 2: "pointer", 3: "number", 4: "string", 5: "table", 6: "function", 7: "userdata"}

# Functions that read argument n, and the type they turn it into.
READERS = {"lua_tonumber": "number", "lua_tointeger": "number", "lua_isnumber": "number", "lua_toboolean": "boolean",
           "lua_tolstring": "string", "lua_isstring": "string", "lua_next": "table", "lua_objlen": "table",
           "lua_getfield": "table", "lua_rawget": "table", "lua_gettable": "table", "lua_touserdata": "pointer",
           "luaL_checknumber": "number", "luaL_checkinteger": "number", "luaL_checklstring": "string"}
PUSHERS = {"lua_pushnumber": "number", "lua_pushinteger": "number", "lua_pushboolean": "boolean",
           "lua_pushstring": "string", "lua_pushlstring": "string", "lua_pushnil": "nil", "lua_createtable": "table"}
# Helpers of the game: put a value into the table being built / read one from a table argument.
SET_FIELD = {"FUN_00af4010": "number", "FUN_00af4040": "number", "FUN_00af4070": "number", "FUN_00af40b0": "number",
             "FUN_00af40e0": "boolean", "FUN_00af4110": "string", "FUN_00af4140": "pointer"}
GET_FIELD = {"FUN_00af4170": "number", "FUN_00af41d0": "number", "FUN_00af4230": "number", "FUN_00af4290": "number",
             "FUN_00af42f0": "number", "FUN_00af4350": "number", "FUN_00af43b0": "number", "FUN_00af4410": "number",
             "FUN_00af4470": "boolean", "FUN_00af44d0": "string", "FUN_00af45a0": "any"}
TUNING_TYPES = {0x200: "bool", 0x300: "int", 0x400: "float", 0x500: "choice", 0x600: "text", 0x700: "command",
                0x800: "vector2", 0x900: "vector3", 0xA00: "vector4", 0xB00: "colour"}
TUNING_SIZES = {0x200: 4, 0x300: 4, 0x400: 4, 0x600: 4, 0x800: 8, 0x900: 12, 0xA00: 16, 0xB00: 16}
START_UP_CODE = range(0xDF0000, 0xE53000)  # creates and destroys the variables, doesn't use them
SETTERS = {0x4F4720, 0x4F4740, 0x4F47C0, 0x4F4A30}  # the game's own code changes a variable: bool, int, float, colour


def quoted_or_address(exe, text):
    """The text of a C argument: "name" as it stands, &DAT_00ec77cc from the program."""
    if text.startswith('"'):
        return text.strip('"')
    address = re.search(r"([0-9a-f]{8})$", text)
    return exe.text(int(address.group(1), 16)) if address else None


def signature_text(code, name):
    """The function's own description of its arguments, from the message about wrong ones."""
    texts = [re.sub(r"\s+", " ", t.replace("\\n", " ").replace("\\'", "'")).strip()
             for t in re.findall(r'FUN_0073cc40\(L,\s*"((?:[^"\\]|\\.)*)"', code, re.S)]
    described = [t for t in texts if re.search(r"incorre[cn]t|wrong", t, re.I) and re.search(r"[({].*\)", t)]
    if not described:
        return None, texts
    best = min(described, key=lambda t: (name.lower() not in t.lower(), len(t) == 0))
    inside = re.search(r"[({]\s*(.*)\)", best).group(1).strip(" ,")
    return inside, texts


def arguments_of(code):
    """{argument number: set of types} from the checks and conversions in the code."""
    types = collections.defaultdict(set)
    for function, number in re.findall(r"\b(\w+)\(L,(\d+)[,)]", code):
        if function in READERS and int(number) > 0:
            types[int(number)].add(READERS[function])
    # iVar1 = lua_type(L,2); ... if (iVar1 == 4)
    for match in re.finditer(r"(\w+) = lua_type\(L,(\d+)\);", code):
        variable, number = match.group(1), int(match.group(2))
        rest = code[match.end():]
        again = re.search(rf"\b{variable} = ", rest)
        rest = rest[:again.start()] if again else rest
        for value in re.findall(rf"\b{variable} [!=]= (\d+)\b", rest):
            if int(value) in LUA_TYPES:
                types[number].add(LUA_TYPES[int(value)])
    return types


def corrected(given, types):
    """The game's own text says "number" for a few arguments that its code wants to be something else."""
    plain = {"number": "number", "num": "number", "string": "string", "str": "string", "bool": "boolean", "table": "table"}
    parts = given.split(",")
    for i, part in enumerate(parts):
        word = part.strip(" []")
        if word in plain and types.get(i + 1) and plain[word] not in types[i + 1]:
            parts[i] = part.replace(word, "|".join(sorted(types[i + 1])))
    return ",".join(parts)


def results_of(code, calls):
    counts = {int(n, 0) for n in re.findall(r"return (0x[0-9a-f]+|\d+);", code)}
    most = max(counts, default=0)
    wanted = max((call.results for _, call in calls), default=0)
    if most == 0 and (wanted > 0 or re.search(r"return [a-z]\w*;", code)):  # "return iVar1": counted somewhere else
        built = "lua_createtable" in code or any(helper in code for helper in SET_FIELD)
        return ["table"] if built else ["value"] * max(wanted, 1)
    if most == 0:
        return []
    pushes = [PUSHERS[f] for f in re.findall(r"\b(\w+)\(L", code) if f in PUSHERS]
    if "table" in pushes and most == 1:
        kinds = ["table"]
    else:
        kinds = list(dict.fromkeys(p for p in pushes if p != "nil")) or ["value"]
    if most == 1:
        return [" or ".join(kinds + (["nil"] if "nil" in pushes or 0 in counts else []))]
    return pushes[-most:] if len(pushes) >= most else ["value"] * most


def does_nothing(code):
    body = re.sub(r"\s+", "", code.split("{", 1)[-1])
    body = re.sub(r"lua_(is|to)\w+\([^)]*\);", "", body)
    return re.fullmatch(r"(return0;)?\}*", body) is not None


def describe_native(exe, library, name, code, calls):
    given, texts = signature_text(code, name)
    types = arguments_of(code)
    longest = max((len(c.arguments) for _, c in calls if c.arguments != [lua_calls.UNKNOWN]), default=0)
    count = max([longest, *types])
    if given is None:
        given = ", ".join("|".join(sorted(types[i])) if types.get(i) else f"arg{i}" for i in range(1, count + 1))
    else:
        given = corrected(given, types)
    fields = [quoted_or_address(exe, field) for helper, field in re.findall(r"\b(FUN_00af4\w+)\(L,([^,]+),", code)
              if helper in SET_FIELD]
    wanted = [quoted_or_address(exe, field) for helper, field in re.findall(r"\b(FUN_00af4\w+)\(L,([^,]+),", code)
              if helper in GET_FIELD]
    examples = collections.Counter()
    for file, call in calls:
        text = f"{library}.{name}({', '.join(lua_calls.show(a) for a in call.arguments)})"
        if len(text) <= 180:
            examples[(text, file)] += 1
    distinct = {}
    for (text, file), times in sorted(examples.items(), key=lambda e: (e[0][0].count("..."), -e[1], len(e[0][0]))):
        distinct.setdefault(text, file)
    words = split_words(name)
    tags = []
    if does_nothing(code) or f"{library}.{name}" in WITHOUT_EFFECT:
        tags.append("empty")
    if library in ONLINE_LIBRARIES or any(w in words for w in ONLINE_WORDS):
        tags.append("online")
    if words.startswith("ps3") or "ps3" in words or "trophies" in words or "xbox" in words:
        tags.append("console")
    if changes_save(f"{library}.{name}"):
        tags.append("save")
    if "+ 0xa10) != 0" in code or "+ 0xa10) == 0" in code or "+ 0x9fc) != 0" in code or "DAT_011be748 + 0x5c) != 0" in code:
        tags.append("race")
    if f"{library}.{name}" in TRIED:
        tags.append("tried")
    return {
        "library": library, "name": name, "arguments": given, "from_game": bool(texts and signature_text(code, name)[0] is not None),
        "types": {str(i): sorted(t) for i, t in sorted(types.items())},
        "returns": results_of(code, calls), "fields": [f for f in dict.fromkeys(fields) if f],
        "table_arguments": [f for f in dict.fromkeys(wanted) if f],
        "note": note_of(f"{library}.{name}", tags), "tags": tags,
        "examples": [{"code": text, "file": file} for text, file in list(distinct.items())[:4]],
        "calls": len(calls),
    }


def only_sets_it(exe, use):
    """mov ecx, variable; call setter"""
    at = exe.offset(use)
    if exe.data[at - 1] != 0xB9 or exe.data[at + 4] != 0xE8:
        return False
    return use + 9 + int.from_bytes(exe.data[at + 5:at + 9], "little", signed=True) in SETTERS


def tuning_reference(exe, raw):
    rows = []
    for v in raw:
        kind = v["type"]
        places = [v["address"]]
        places += [v["address"] + 0x24 + 4 * i for i in range(TUNING_SIZES.get(kind, 0) // 4)]
        if kind == 0x500:  # the value of a choice stands behind the common part
            places += [v["address"] + offset for offset in range(0x28, 0x34, 4)]
        used = any(use not in START_UP_CODE and not only_sets_it(exe, use) for place in places for use in exe.uses_of(place))
        row = {"name": v["name"], "type": TUNING_TYPES[kind], "used": used or kind == 0x700}
        if kind == 0x700:
            row["used"] = exe.data[exe.offset(v["function"])] != 0xC3 and v["name"] not in WITHOUT_EFFECT  # C3: returns at once
        else:
            row["default"] = v["default"]
        if kind in (0x300, 0x400) and v["flags"] & 1:
            row["range"] = [v["min"], v["max"]]
        if kind == 0x500:
            row["choices"] = [name for _, name in v["choices"]]
            row["default"] = next((name for value, name in v["choices"] if value == v["default"]), None)
        if note := note_of(v["name"]):
            row["note"] = note
        if changes_save(v["name"]):
            row["save"] = True
        if v["name"] in TRIED:
            row["tried"] = True
        rows.append(row)
    return sorted(rows, key=lambda r: r["name"].lower())


def main(exe_path, research):
    exe = BlurExe(exe_path)
    code = {m.group(1): m.group(2) for m in re.finditer(
        r"^// ==== (\S+) @ [0-9a-f]{8}\n(.*?)(?=^// ==== |\Z)",
        (research / "natives_decompiled.c").read_text(encoding="utf-8", errors="replace"), re.M | re.S)}
    calls = collections.defaultdict(list)
    enum_names = collections.defaultdict(set)
    for file, compiled in exe.scripts().items():
        for call in lua_calls.find_calls(compiled):
            calls[call.function].append((file, call))
            for text in map(lua_calls.show, call.arguments):
                for group, value in re.findall(r"UIEnums\.(\w+)\.(\w+)", text):
                    enum_names[group].add(value)

    natives = {}
    for library, name, address, on_pc in exe.native_tables():
        if on_pc:
            key = f"{library}.{name}"
            natives[key] = describe_native(exe, library, name, code.get(key, ""), calls.get(key, []))
            natives[key]["address"] = f"0x{address:08X}"
    natives = sorted(natives.values(), key=lambda n: (n["library"].lower(), n["name"].lower()))

    tuning = tuning_reference(exe, json.loads((research / "tuning_raw.json").read_text(encoding="utf-8", errors="replace")))
    known = json.loads((research / "scripts_raw.json").read_text(encoding="utf-8", errors="replace"))["UIEnums"]
    enums = {}
    for group in sorted(set(known) | set(enum_names)):
        values = known.get(group)
        values = {k: v for k, v in values.items() if isinstance(v, (int, float))} if isinstance(values, dict) else {}
        for name in enum_names.get(group, ()):
            values.setdefault(name, None)  # only seen in use; the number comes from the game's data files
        if values:
            enums[group] = dict(sorted(values.items(), key=lambda kv: (kv[1] is None, kv[1] or 0, kv[0])))

    out = PROJECT / "natives"
    out.mkdir(exist_ok=True)
    for file, content in (("natives.json", natives), ("tuning.json", tuning), ("enums.json", enums)):
        (out / file).write_text(json.dumps(content, indent=1, ensure_ascii=False) + "\n", encoding="utf-8")

    # name, arguments, returns, tags, note, examples - separated by tabs
    lines = []
    for n in natives:
        examples = " \x01 ".join(e["code"] for e in n["examples"][:3])
        lines.append("\t".join((f"{n['library']}.{n['name']}", n["arguments"], ", ".join(n["returns"]),
                                " ".join(t for t in n["tags"] if t != "tried"), n["note"], examples)).replace("\n", " "))
    lines.append("")  # then the tuning variables with something to say
    for v in tuning:
        flags = " ".join(f for f, on in (("unused", not v["used"]), ("save", v.get("save"))) if on)
        if flags or v.get("note"):
            lines.append("\t".join((v["name"], flags, v.get("note", ""))))
    target = PROJECT / "src/generated/natives.txt"
    target.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    print(f"{len(natives)} natives, {len(tuning)} tuning variables, {len(enums)} groups of UIEnums")
    print(f"described by the game itself: {sum(n['from_game'] for n in natives)}; with real examples: {sum(bool(n['examples']) for n in natives)}; "
          f"empty on PC: {sum('empty' in n['tags'] for n in natives)}")
    print(f"tuning variables the shipped code uses: {sum(v['used'] for v in tuning)}")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], Path(sys.argv[2]))
