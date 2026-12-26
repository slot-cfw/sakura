#!/usr/bin/env python3
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DATA = os.path.join(ROOT, "shared/src/commonMain/kotlin/com/pokedaisy/app/companion/data")
OUT = os.path.join(ROOT, "3ds/core/pd_gb_items_gen.c")


def read(name):
    text = open(os.path.join(DATA, name), encoding="utf-8").read()
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def balanced(text, at):
    depth = 0
    for i in range(at, len(text)):
        depth += {"(": 1, ")": -1}.get(text[i], 0)
        if depth == 0:
            return i + 1
    raise SystemExit("unbalanced Kotlin at %d" % at)


def python(expr):
    expr = re.sub(r"\b(0x[0-9A-Fa-f]+|\d+)L\b", r"\1", expr)
    expr = re.sub(r'"([^"]*)\$(\w+)"', r'"\1" + \2', expr)
    expr = re.sub(r"\s+to\s+", ", ", expr)
    expr = expr.replace("Gen2ItemCalls.romOff", "romOff").replace(".toLong()", "").replace("null", "None")
    return " ".join(expr.split())


class Record(dict):
    __getattr__ = dict.__getitem__


def record(text, name, scope):
    start = re.search(r"class %s\(" % name, text)
    body = text[start.end():balanced(text, start.end() - 1) - 1]
    defaults = []
    for m in re.finditer(r"val (\w+): ([\w<>, ?]+?)(?: = ([^\n]*?))?,?[ \t]*(?=\n|$|val )", body):
        defaults.append((m.group(1), m.group(3)))

    def make(**given):
        out = Record()
        for key, default in defaults:
            if key in given:
                out[key] = given.pop(key)
            elif default is None:
                raise SystemExit("%s.%s has no value" % (name, key))
            else:
                out[key] = eval(python(default.rstrip(",")), dict(scope, **out))
        if given:
            raise SystemExit("%s: unknown %s" % (name, sorted(given)))
        return out
    scope[name] = make


def function(text, name, scope):
    start = re.search(r"fun %s\(" % name, text)
    end = balanced(text, start.end() - 1)
    params = re.sub(r":\s*[\w<>, ]+?(?=\s*(=|,\s*\w+\s*:|,?\s*$))", "", " ".join(text[start.end():end - 1].split()))
    begin = text.index("=", end) + 1
    stop = balanced(text, text.index("(", begin))
    scope[name] = eval("lambda %s: %s" % (python(params), python(text[begin:stop])), scope)


def pairs(*flat):
    return list(zip(flat[::2], flat[1::2]))


def tables():
    one, two = read("Gen1ItemUse.kt"), read("Gen2ItemUse.kt")
    scope = {
        "listOf": pairs, "emptyList": lambda: [], "wramx": lambda bank, addr: bank << 16 | addr, "ROUTINE": 0xC000,
        "romOff": lambda bank, addr: bank * 0x4000 + (addr - 0x4000 if bank else addr),
    }
    for m in re.finditer(r'const val (GEN1_\w+|YELLOW_\w+) = "(\w+)"', one):
        scope[m.group(1)] = m.group(2)
    for name in ("Gen1PikachuItems", "Gen1Machines", "Gen1Bike", "Gen1GameUse", "Gen1ItemCalls"):
        record(one, name, scope)
    for name in ("Gen2TmFns", "Gen2PartyItemFns", "Gen2ItemCalls"):
        record(two, name, scope)
    for name in ("crystalItemSignatures", "goldSilverItemCalls"):
        function(two, name, scope)
    out = []
    for text, gen in ((one, 1), (two, 2)):
        for m in re.finditer(r"\nval (GEN%d_ITEM_CALLS_\w+) = (\w+)\(" % gen, text):
            end = balanced(text, m.end() - 1)
            out.append((gen, m.group(1), eval(m.group(2) + python(text[m.end() - 1:end]), scope)))
    return out


def party_signatures(p):
    if p.code is not None:
        return p.code
    text = read("Gen2ItemUse.kt")
    start = text.index("= code ?: listOf(") + len("= code ?: listOf")
    names = dict(p, listOf=pairs, romOff=lambda bank, addr: bank * 0x4000 + (addr - 0x4000 if bank else addr))
    return eval("listOf" + python(text[start:balanced(text, start)]), names)


def flat(prefix, values, skip):
    out = []
    for key, value in values.items():
        if key in skip or value is None:
            continue
        name = prefix + key[0].upper() + key[1:] if prefix else key
        if isinstance(value, Record):
            out += flat({"machines": "", "bike": "", "game": "", "tm": "tm", "party": "party", "pikachu": "pika"}[key], value, skip)
        elif isinstance(value, int):
            out.append((name, value))
    return out


def render():
    rows = {1: [], 2: []}
    fields = {1: [], 2: []}
    for gen, name, t in tables():
        signs = list(t.signatures) + (list(t.game.signatures) if gen == 1 else party_signatures(t.party))
        for off, code in signs:
            if not isinstance(off, int) or not re.fullmatch(r"([0-9a-f]{2}|\?\?)+", code):
                raise SystemExit("%s: bad signature %r" % (name, (off, code)))
        values = list(dict(flat("", t, {"signatures", "evosHead", "code"})).items())
        for key, _ in values:
            if key not in fields[gen]:
                fields[gen].append(key)
        rows[gen].append((name, values, signs))
    c = ["#include \"pd_gb_items_gen.h\"", ""]
    h = ["#ifndef PD_GB_ITEMS_GEN_H", "#define PD_GB_ITEMS_GEN_H", "", "#include <stdint.h>", "",
         "struct pd_gb_item_code { uint32_t at; const char* hex; };", ""]
    for gen in (1, 2):
        h += ["struct pd_gb%d_items {" % gen, "    const struct pd_gb_item_code* code;"]
        h += ["    uint32_t %s;" % key for key in fields[gen]] + ["};", ""]
        h += ["extern const struct pd_gb%d_items pd_gb%d_items[];" % (gen, gen), "extern const int pd_gb%d_items_count;" % gen, ""]
        for name, _, signs in rows[gen]:
            c.append("static const struct pd_gb_item_code %s[] = {" % name.lower())
            c += ["    { 0x%X, \"%s\" }," % s for s in signs] + ["    { 0, 0 },", "};", ""]
        c.append("const struct pd_gb%d_items pd_gb%d_items[] = {" % (gen, gen))
        for name, values, _ in rows[gen]:
            c.append("    { .code = %s," % name.lower())
            line = "     "
            for key, value in values:
                word = " .%s = 0x%X," % (key, value)
                if len(line) + len(word) > 118:
                    c.append(line)
                    line = "     "
                line += word
            c += [line, "    },"]
        c += ["};", "const int pd_gb%d_items_count = %d;" % (gen, len(rows[gen])), ""]
    h += ["#endif"]
    return "\n".join(c).rstrip() + "\n", "\n".join(h) + "\n"


def main():
    c, h = render()
    stale = False
    for path, text in ((OUT, c), (OUT[:-1] + "h", h)):
        if "--check" in sys.argv:
            stale |= not os.path.exists(path) or open(path).read() != text
        else:
            open(path, "w").write(text)
    if stale:
        raise SystemExit("pd_gb_items_gen is stale: run python3 3ds/tools/gen_gb_items.py")


main()
