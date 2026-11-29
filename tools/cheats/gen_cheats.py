#!/usr/bin/env python3
"""The KenzanPatches cheats (CptPakundo, MIT: https://github.com/CptPakundo/KenzanPatches) as
run-time switches of the static lift, for the in-game menu's Cheats page.

usage: gen_cheats.py <imported_patch.yml> <out dir> <lang>=<PPU-hash>:<elf>[:<elf>...] ...
  e.g. gen_cheats.py ~/PS3/KenzanPatches/imported_patch.yml tools/cheats \\
         en=PPU-8ebf5df2...:work/EBOOT.elf:work/EBOOT_60.elf jp=PPU-fc241015...:work/jp/EBOOT.elf

Writes, for every language, <out dir>/patches_<lang>.txt -- the lift's PPU_PATCH_FILE
(engine/tools/ppu_fastpath.py: plain alternatives and `cave` lines) -- and once
<out dir>/cheats_table.inc, the menu's table (port/cheats.cpp). Every entry of the patch file
whose name holds "cheats" becomes one cheat; the slots are numbered in file order, so the
languages share the table (checked: the same cheats, values and choices in each).

RPCS3 semantics (Utilities/bin_patch.cpp), as tools/apply_rpcs3_patch.py applies them:
  be32 <ea> <word>   a word (or a configurable value's name: the value picked in the menu)
  calloc <ea> <n>    a code cave of n words (NOP-filled) and `b <ea + 4>`; <ea> becomes `b <cave>`;
                     the following entries fill the cave while it has a NOP word left
  load <anchor>      the anchor's entries
Here a cave is not written into the executable: the lift puts its words in the function at
<ea>, behind the cheat's switch (a `cave` line), at a virtual address of its own (VBASE..).
The original words are read from the given executables, which must agree at every site."""
import os, re, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from rpcs3_patch_list import load

NOP = 0x60000000
VBASE = 0x00C20000   # the caves' virtual addresses (labels only): past every real code cave
FIRST_SLOT = 1


def flat(lst):
    for it in lst:
        if it[0] == "load":
            yield from flat(it[1])
        else:
            yield it


class Elf:
    def __init__(self, path):
        self.path = path
        e = open(path, "rb").read()
        phoff = struct.unpack(">Q", e[0x20:0x28])[0]
        phentsize, phnum = struct.unpack(">HH", e[0x36:0x3A])
        self.segs, self.e = [], e
        for i in range(phnum):
            o = phoff + i * phentsize
            pt, pf, off, va, pa, fs, ms, al = struct.unpack(">IIQQQQQQ", e[o:o + 56])
            if pt == 1 and fs:
                self.segs.append((va, va + fs, off))

    def rd(self, ea):
        for va, end, off in self.segs:
            if va <= ea and ea + 4 <= end:
                return struct.unpack(">I", self.e[off + ea - va:off + ea - va + 4])[0]
        raise SystemExit(f"{self.path}: 0x{ea:x} is not in a loaded segment")


def slug(s):
    return re.sub(r"[^a-z0-9]+", "_", s.lower()).strip("_")


def cstr(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", " ") + '"'


def short_help(notes, limit=230):
    """The notes' first sentences, up to `limit` characters (the menu shows a line or two)."""
    notes = " ".join((notes or "").split())
    out = ""
    for sent in re.split(r"(?<=[.!?])\s+", notes):
        if out and len(out) + 1 + len(sent) > limit:
            break
        out = (out + " " + sent).strip()
    return out[:limit]


def parse(entries, elfs, lang, vbase):
    """[(cheat, sites)] for one language; vbase advances past its caves."""
    names = [k for k in entries if "cheats" in k.lower()]
    cheats, lines, seen, slot = [], [], {}, FIRST_SLOT
    for name in names:
        e = entries[name]
        group, _, label = name.split(" - ", 1)[1].partition(": ")
        cfg = e.get("Configurable Values") or {}
        c = {"name": label.strip(), "group": group.strip(), "id": slug(group + " " + label),
             "help": short_help(e.get("Notes")), "on": slot, "cfg": []}
        slot += 1
        cslot = {}
        for cname, cv in cfg.items():
            if cv.get("Type") != "long_enum":
                raise SystemExit(f"{name}: value {cname}: type {cv.get('Type')} not supported")
            allowed = list((cv.get("Allowed Values") or {}).items())
            vals = [int(v) for _, v in allowed]
            if int(cv["Value"]) not in vals:
                raise SystemExit(f"{name}: value {cname}: the default is not an allowed value")
            c["cfg"].append({"name": cname, "id": c["id"] + "_" + slug(cname), "slot": slot,
                             "choices": [n for n, _ in allowed], "values": vals,
                             "def": vals.index(int(cv["Value"]))})
            cslot[cname] = c["cfg"][-1]
            slot += 1

        def orig(ea):
            ws = {el.rd(ea) for el in elfs}
            if len(ws) != 1:
                raise SystemExit(f"{lang} {name}: the executables differ at 0x{ea:x} (a frame rate patch there?)")
            return ws.pop()

        def site(ea):
            if ea in seen:
                raise SystemExit(f"{lang}: 0x{ea:x} is patched by both {seen[ea]!r} and {name!r}")
            seen[ea] = name

        cave = None   # [entry, words, next index]
        for it in flat(e.get("Patch") or []):
            typ, ea, val = it[0], int(it[1]), it[2]
            if cave and cave[2] >= len(cave[1]):
                cave = None
            if typ == "calloc":
                n, ent = int(val), int(ea) & ~3
                site(ent)
                cave = [ent, [NOP] * n, 0]
                c.setdefault("caves", []).append(cave)
                continue
            if typ != "be32":
                raise SystemExit(f"{lang} {name}: patch type {typ} not supported")
            if isinstance(val, str):
                if val not in cslot:
                    raise SystemExit(f"{lang} {name}: no value named {val!r}")
                w = ("cfg", cslot[val])
            else:
                w = int(val) & 0xFFFFFFFF
            if cave:
                cave[1][cave[2]] = w
                cave[2] += 1
                continue
            site(ea)
            o = orig(ea)
            if isinstance(w, tuple):
                cf = w[1]
                lines.append(f"{ea:08x} {cf['slot']} {o:08x} {','.join('%08x' % v for v in cf['values'])}"
                             f"   # {name}: {cf['name']}")
                cf["plain"] = True
            else:
                lines.append(f"{ea:08x} {c['on']} {o:08x} {w:08x}   # {name}")
        for ent, words, _ in c.get("caves", []):
            ws = []
            for w in words:
                if isinstance(w, tuple):
                    cf = w[1]
                    ws.append(f"s{cf['slot']}:" + "|".join("%08x" % v for v in [cf["values"][cf["def"]]] + cf["values"]))
                else:
                    ws.append("%08x" % w)
            lines.append(f"cave {ent:08x} {c['on']} {orig(ent):08x} {vbase:08x} {','.join(ws)}   # {name}")
            vbase += 4 * (len(words) + 1)
            vbase = (vbase + 0xFF) & ~0xFF
        c.pop("caves", None)
        cheats.append(c)
    if slot > 256:
        raise SystemExit(f"{slot} slots: more than g_ppu_patch has")
    return cheats, lines


def table(cheats):
    out = ["/* Generated by tools/cheats/gen_cheats.py from KenzanPatches (CptPakundo, MIT) -- do not edit. */"]
    for c in cheats:
        for cf in c["cfg"]:
            out.append(f"static const char* const kz_ch_{cf['id']}[] = {{ "
                       + ", ".join(cstr(n) for n in cf["choices"]) + " };")
        if c["cfg"]:
            out.append(f"static const kz_cfg kz_cf_{c['id']}[] = {{")
            for cf in c["cfg"]:
                out.append(f"    {{ {cstr(cf['id'])}, {cstr(cf['name'])}, {cf['slot']}, {len(cf['choices'])}, "
                           f"kz_ch_{cf['id']}, {cf['def']} }},")
            out.append("};")
    out.append("static const kz_cheat kz_cheats[] = {")
    for c in cheats:
        out.append(f"    {{ {cstr(c['id'])}, {cstr(c['group'])}, {cstr(c['name'])}, {cstr(c['help'])}, {c['on']}, "
                   f"{len(c['cfg'])}, {('kz_cf_' + c['id']) if c['cfg'] else 'nullptr'} }},")
    out.append("};")
    return "\n".join(out) + "\n"


def main():
    yml, outdir = sys.argv[1], sys.argv[2]
    Y = load(yml)
    tables = {}
    os.makedirs(outdir, exist_ok=True)
    for arg in sys.argv[3:]:
        lang, rest = arg.split("=", 1)
        h, *elfs = rest.split(":")
        cheats, lines = parse(Y[h], [Elf(p) for p in elfs], lang, VBASE)
        with open(os.path.join(outdir, f"patches_{lang}.txt"), "w") as f:
            f.write(f"# KenzanPatches cheats for {h} ({lang}), generated by tools/cheats/gen_cheats.py -- do not edit.\n"
                    f"# PPU_PATCH_FILE of the lift (engine/tools/ppu_fastpath.py); the switches: port/cheats.cpp.\n")
            f.write("\n".join(lines) + "\n")
        tables[lang] = table(cheats)
        print(f"{lang}: {len(cheats)} cheats, {sum(len(c['cfg']) for c in cheats)} values, {len(lines)} patch lines")
    t = set(tables.values())
    if len(t) != 1:
        raise SystemExit("the languages' cheats differ (names, values or choices): one table cannot serve both")
    with open(os.path.join(outdir, "cheats_table.inc"), "w") as f:
        f.write(t.pop())


if __name__ == "__main__":
    main()
