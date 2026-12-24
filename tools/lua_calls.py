"""Finds out how compiled Lua 5.1 scripts call functions, with the arguments they pass.

This is not a full decompiler: it follows the values through the registers of each function and
writes down every call as text, such as  Amax.LoadCar(GUI.viewing_id, true). Where a value depends
on what happened before, it says "...".
"""

import collections
import re
import struct

OPCODES = ("MOVE LOADK LOADBOOL LOADNIL GETUPVAL GETGLOBAL GETTABLE SETGLOBAL SETUPVAL SETTABLE NEWTABLE SELF "
           "ADD SUB MUL DIV MOD POW UNM NOT LEN CONCAT JMP EQ LT LE TEST TESTSET CALL TAILCALL RETURN FORLOOP "
           "FORPREP TFORLOOP SETLIST CLOSE CLOSURE VARARG").split()
SIGNS = {"ADD": "+", "SUB": "-", "MUL": "*", "DIV": "/", "MOD": "%", "POW": "^"}
UNKNOWN = "..."
NAME = re.compile(r"^[A-Za-z_][A-Za-z0-9_]*$")

Call = collections.namedtuple("Call", "function arguments results")


class _Reader:
    def __init__(self, data):
        self.data, self.at = data, 12

    def take(self, kind):
        value = struct.unpack_from("<" + kind, self.data, self.at)[0]
        self.at += struct.calcsize("<" + kind)
        return value

    def many(self, read):
        return [read() for _ in range(self.take("I"))]

    def string(self):
        size = self.take("I")
        self.at += size
        return self.data[self.at - size:self.at - 1].decode("latin-1") if size else None

    def constant(self):
        kind = self.take("B")
        return {0: lambda: None, 1: lambda: bool(self.take("B")), 3: lambda: self.take("d"), 4: self.string}[kind]()

    def function(self):
        self.string(), self.take("I"), self.take("I")
        function = {"upvalues": self.take("B"), "parameters": self.take("B")}
        self.take("H")
        function["code"] = self.many(lambda: self.take("I"))
        function["constants"] = self.many(self.constant)
        function["functions"] = self.many(self.function)
        self.many(lambda: self.take("I"))
        self.many(lambda: (self.string(), self.take("I"), self.take("I")))
        self.many(self.string)
        return function


class Table:
    """A table constructor together with the fields the script fills in."""

    def __init__(self):
        self.fields, self.items = {}, []

    def text(self, depth):
        if depth > 1:
            return "{...}"
        parts = [f"{key} = {show(value, depth + 1)}" for key, value in self.fields.items()]
        parts += [show(value, depth + 1) for value in self.items]
        return "{ " + ", ".join(parts) + " }" if parts else "{}"


def show(value, depth=0):
    return value.text(depth) if isinstance(value, Table) else str(value)


def _constant(value):
    if value is None:
        return "nil"
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, float):
        return str(int(value)) if value == int(value) and abs(value) < 1e15 else repr(value)
    return '"' + value.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'


def _merge(states):
    merged = {}
    for register in set().union(*states):
        values = [state.get(register, UNKNOWN) for state in states]
        merged[register] = values[0] if all(show(v) == show(values[0]) for v in values) else UNKNOWN
    return merged


def _calls_of(function):
    constants, calls = function["constants"], []
    code = [(OPCODES[w & 0x3F], w >> 6 & 0xFF, w >> 23 & 0x1FF, w >> 14 & 0x1FF, w >> 14, (w >> 14) - 131071)
            for w in function["code"]]
    arrivals, loops = collections.defaultdict(list), collections.defaultdict(set)
    for pc, (op, a, _, c, _, jump) in enumerate(code):
        if op in ("JMP", "FORLOOP", "FORPREP"):
            if jump >= 0:
                arrivals[pc + 1 + jump].append(pc)
            else:  # registers that the loop changes have no fixed value inside it
                loops[pc + 1 + jump] |= {code[i][1] for i in range(max(pc + 1 + jump, 0), pc + 1)}
        elif op == "LOADBOOL" and c:
            arrivals[pc + 2].append(pc)

    state, left, alive, skip = {i: f"arg{i + 1}" for i in range(function["parameters"])}, {}, True, 0

    def value(index):
        return _constant(constants[index - 256]) if index >= 256 else state.get(index, UNKNOWN)

    for pc, (op, a, b, c, bx, jump) in enumerate(code):
        if pc in arrivals:
            states = ([state] if alive else []) + [left[source] for source in arrivals[pc] if source in left]
            state, alive = _merge(states) if states else {}, True
        for register in loops.get(pc, ()):
            state[register] = UNKNOWN
        if skip:
            skip -= 1
            continue
        if op == "MOVE":
            state[a] = state.get(b, UNKNOWN)
        elif op == "LOADK":
            state[a] = _constant(constants[bx])
        elif op == "LOADBOOL":
            state[a] = "true" if b else "false"
            if c:
                left[pc], alive = dict(state), False
        elif op == "LOADNIL":
            state.update(dict.fromkeys(range(a, b + 1), "nil"))
        elif op == "GETGLOBAL":
            state[a] = constants[bx]
        elif op == "GETTABLE":
            table, key = state.get(b, UNKNOWN), show(value(c))
            inner = key[1:-1] if key.startswith('"') else ""
            if isinstance(table, Table) or table == UNKNOWN:
                state[a] = table.fields.get(inner, UNKNOWN) if isinstance(table, Table) else UNKNOWN
            else:
                state[a] = f"{table}.{inner}" if NAME.match(inner) else f"{table}[{key}]"
        elif op == "SETTABLE" and isinstance(state.get(a), Table):
            key = show(value(b))
            inner = key[1:-1] if key.startswith('"') else ""
            state[a].fields[inner if NAME.match(inner) else f"[{key}]"] = value(c)
        elif op == "NEWTABLE":
            state[a] = Table()
        elif op == "SELF":
            owner = show(state.get(b, UNKNOWN))
            state[a], state[a + 1] = f"{owner}:{show(value(c)).strip(chr(34))}", owner
        elif op in SIGNS:
            state[a] = f"({show(value(b), 1)} {SIGNS[op]} {show(value(c), 1)})"
        elif op in ("UNM", "NOT", "LEN"):
            state[a] = {"UNM": "-", "NOT": "not ", "LEN": "#"}[op] + show(state.get(b, UNKNOWN), 1)
        elif op == "CONCAT":
            state[a] = " .. ".join(show(state.get(r, UNKNOWN), 1) for r in range(b, c + 1))
        elif op == "SETLIST" and isinstance(state.get(a), Table) and b:
            state[a].items += [state.get(a + i, UNKNOWN) for i in range(1, b + 1)]
        elif op == "CLOSURE":
            state[a], skip = "function", function["functions"][bx]["upvalues"]
        elif op in ("CALL", "TAILCALL"):
            arguments = [state.get(a + i, UNKNOWN) for i in range(1, b)] if b else [UNKNOWN]
            call = Call(show(state.get(a, UNKNOWN)), arguments, c - 1 if op == "CALL" else -1)
            calls.append(call)
            text = f"{call.function}({', '.join(show(x, 1) for x in arguments)})"
            state[a] = text if len(text) <= 100 else f"{call.function}(...)"
            for i in range(1, max(call.results, 1)):
                state[a + i] = UNKNOWN
        elif op in ("FORPREP", "FORLOOP"):
            state[a + 3] = "i"
        elif op == "TFORLOOP":
            state.update(dict.fromkeys(range(a + 3, a + 3 + c), "item"))
        elif op in ("GETUPVAL", "VARARG", "TESTSET"):
            state[a] = UNKNOWN
        if op in ("EQ", "LT", "LE", "TEST", "TESTSET", "TFORLOOP"):  # may skip the jump that follows
            arrivals[pc + 2].append(pc)
            left[pc] = dict(state)
        elif op in ("JMP", "FORPREP"):
            left[pc], alive = dict(state), False
        elif op == "RETURN":
            alive = False
    for inner in function["functions"]:
        calls += _calls_of(inner)
    return calls


def find_calls(compiled):
    """Every call in one compiled script."""
    if compiled[:12] != b"\x1bLuaQ\0\1\4\4\4\x08\0":
        raise ValueError("not a compiled Lua 5.1 script of the usual kind")
    return _calls_of(_Reader(compiled).function())
