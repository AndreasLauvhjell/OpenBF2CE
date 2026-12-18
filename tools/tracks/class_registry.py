#!/usr/bin/env python3
"""[CHOSEN, not recovered] Class registration -> factory -> installed table chains.

Registry spellings are compared as exact bytes and published only as hashes.
Linux class identities come from factory/constructor symbols and the installed
_ZTV table, never from translating a dotted registration spelling into C++.

--binary overrides BF2_LINUX_SERVER_DIR/bin/ia-32/bf2; --game overrides
BF2_RETAIL_GAME_DIR (original Windows 1.50 images). Neither has a machine default.
"""
import argparse
import collections
import csv
import hashlib
import io
from pathlib import Path
import re

import client_ledger as client
import console_bindings as c
from input_paths import input_path, require_input
from pe_evidence import PE

FIELDS = ("image,class_id,name_sha256,registration,factory,constructor,table,"
          "class,elf_factory,elf_constructor,elf_table").split(",")
FRAME, STACK = 1 << 40, (1 << 40) + (1 << 32)


def cstr(image, address):
    if not isinstance(address, int):
        return None
    if hasattr(image, "cstr"):
        s = image.cstr(address, 1024)
    else:
        data = bytearray()
        for a in range(address, address + 1024):
            word = image.word(a)
            if word is None:
                return None
            if word & 255 == 0:
                break
            data.append(word & 255)
        s = data.decode("latin-1")
    return s if s and re.fullmatch(r"[\w.]+", s) and "." in s else None


def word(image, address):
    return image.dword(address) if hasattr(image, "dword") else image.word(address)


def split_blocks(ins):
    block = []
    for i in ins:
        if i.mnemonic.startswith("J") or i.mnemonic in ("RET", "LEAVE"):
            if block:
                yield block
            block = []
        else:
            block.append(i)
    if block:
        yield block


def registrations(image, funcs, string_ctors, record_ctors=(), elf=False):
    """Read exact ClassRegInfo fields at each call, with ABI-specific offsets.

    The straight-line windows never join values across a branch. String copies
    preserve provenance rather than emulating either implementation's STL.
    """
    found = set()
    for owner, ins in funcs.items():
        if not any(i.mnemonic == "CALL" and i.ops and
                   (c.number(i.ops[0]) in string_ctors or c.memory(i.ops[0], {}) in string_ctors or
                    c.number(i.ops[0]) in record_ctors) for i in ins):
            continue
        for block in split_blocks(ins):
            # EBP's frame is fixed; stack argument slots are a separate region.
            if [(i.mnemonic, i.ops) for i in block[:2]] == [("PUSH", ("EBP",)), ("MOV", ("EBP", "ESP"))]:
                block = block[2:]
            def call(i, regs, stack, mem, stores):
                target = c.number(i.ops[0])
                slot = c.memory(i.ops[0], {})
                if elf:
                    dest, src = mem.get(STACK), mem.get(STACK + 4)
                else:
                    dest, src = regs.get("ECX"), stack[-1] if stack else None
                if target in string_ctors or slot in string_ctors:
                    name = cstr(image, src)
                    value = ("string", name) if name else mem.get(src)
                    if isinstance(dest, int):
                        mem[dest] = value if isinstance(value, tuple) and value[0] == "string" else None
                    if not elf and stack:
                        stack.pop()
                    return dest
                if not elf and target in record_ctors and len(stack) >= 3:
                    base, cid, name, factory = regs.get("ECX"), stack[-1], mem.get(stack[-2]), stack[-3]
                    if isinstance(cid, tuple) and cid[0] == "global":
                        cid = word(image, cid[1])
                    if isinstance(base, int):
                        mem[base], mem[base + 4], mem[base + 32] = cid, name, factory
                    del stack[-3:]
                    return base
                for base, name in list(mem.items()):
                    if not isinstance(base, int) or not isinstance(name, tuple) or name[0] != "string":
                        continue
                    cid, factory = mem.get(base - 4), mem.get(base + (4 if elf else 28))
                    if isinstance(cid, tuple) and cid[0] == "global":
                        cid = word(image, cid[1])
                    if isinstance(cid, int) and 0 < cid < 0xffffffff and factory in funcs:
                        found.add((cid, hashlib.sha256(name[1].encode("latin-1")).hexdigest(), owner, factory))
            # Observe a completed record before a branch even when the vector
            # insertion itself is inlined on the following control-flow arms.
            if block:
                block = [*block, c.Insn(block[-1].address, "CALL", ("0x0",))]
            c.walk(block, initial={"EBP": FRAME, "ESP": STACK}, on_call=call)
    return sorted(found)


def pe_record_ctors(pe, funcs):
    """Exact 36-byte ClassRegInfo constructor; its string copy is an import."""
    from client_classify import import_target
    result = set()
    expected = [("PUSH", ("EBP",)), ("MOV", ("EBP", "ESP")),
                ("MOV", ("EAX", "dword ptr [EBP + 0x8]")), ("PUSH", ("ESI",)),
                ("PUSH", ("dword ptr [EBP + 0xc]",)), ("MOV", ("ESI", "ECX")),
                ("LEA", ("ECX", "[ESI + 0x4]")), ("MOV", ("dword ptr [ESI]", "EAX"))]
    tail = [("MOV", ("EAX", "dword ptr [EBP + 0x10]")),
            ("MOV", ("dword ptr [ESI + 0x20]", "EAX")), ("MOV", ("EAX", "ESI")),
            ("POP", ("ESI",)), ("POP", ("EBP",)), ("RET", ("0xc",))]
    for a, ins in funcs.items():
        if (len(ins) == 15 and [(i.mnemonic, i.ops) for i in ins[:8]] == expected and
                ins[8].mnemonic == "CALL" and "!??0?$basic_string@" in import_target(ins[8], pe, funcs) and
                [(i.mnemonic, i.ops) for i in ins[9:]] == tail):
            result.add(a)
    return result


def installed(export, funcs=None, elf=False):
    """Require a single primary address point written by the constructor."""
    result = collections.defaultdict(set)
    with (export / "class-stores.tsv").open(newline="") as f:
        for r in csv.DictReader(f, delimiter="\t"):
            if re.fullmatch(r"dword ptr \[E(?:AX|BX|CX|DX|SI|DI)\]", r["operand"]):
                result[int(r["function"], 16)].add(int(r["table"], 16))
    unique = {a: next(iter(ts)) for a, ts in result.items() if len(ts) == 1}
    if funcs is None:
        return unique
    self_address = FRAME + (1 << 34)
    verified = {}
    for a, table in unique.items():
        block = next(split_blocks(funcs.get(a, [])), [])
        framed = [(i.mnemonic, i.ops) for i in block[:2]] == [("PUSH", ("EBP",)), ("MOV", ("EBP", "ESP"))]
        if elf and not framed:
            continue
        if framed:
            block = block[2:]
        initial = {"ESP": STACK}
        if framed:
            initial["EBP"] = FRAME
        if not elf:
            initial["ECX"] = self_address
        stores = c.walk(block, initial=initial, globals_={FRAME + 8: self_address} if elf else {})
        if stores.get(self_address) == {table}:
            verified[a] = table
    return verified


def factory_class(symbol):
    # The complete template argument or static create's class is attested by the
    # ELF symbol; registry names never supply a C++ class identity.
    m = re.fullmatch(r"(.+?)::ClassFactory<(.+)>::create\(.*", symbol)
    if m:
        return m[2]
    m = re.fullmatch(r"(.+)::create\(.*", symbol)
    return m[1] if m else ""


def constructor_calls(ins, allocators, elf=False):
    """Follow a fresh allocation into the receiver of the next direct call."""
    result = set()
    for pos, i in enumerate(ins):
        if i.mnemonic != "CALL" or c.number(i.ops[0]) not in allocators:
            continue
        aliases, receiver, tested = {"EAX"}, False, False
        for following in ins[pos + 1:pos + 10]:
            mn, ops = following.mnemonic, following.ops
            if mn == "CALL":
                if receiver and c.number(ops[0]) is not None:
                    result.add(c.number(ops[0]))
                break
            if mn == "TEST" and ops == ("EAX", "EAX"):
                tested = True
            elif mn == "JZ" and tested:
                # The non-null fallthrough receives precisely the allocation.
                tested = False
            elif mn.startswith("J") or mn == "RET":
                break
            elif mn == "MOV" and len(ops) == 2:
                if ops[1] in aliases:
                    aliases.add(ops[0])
                else:
                    aliases.discard(ops[0])
                receiver = ("dword ptr [ESP]" in aliases if elf else "ECX" in aliases)
            elif mn == "ADD" and ops == ("ESP", "0x4"):
                pass
            elif mn == "POP" and ops == ("ECX",):
                aliases.discard("ECX")  # MSVC's one-word caller cleanup.
                receiver = False
            elif mn not in ("NOP", "PUSH"):
                break
    return result


def pe_allocators(pe, funcs):
    """Attest the complete scalar-new wrapper that returns bf_malloc's EAX."""
    from client_classify import import_target
    result = set()
    for a, ins in funcs.items():
        if len(ins) != 10:
            continue
        shape = [(i.mnemonic, i.ops) for i in ins]
        if (shape[:2] != [("PUSH", ("EBP",)), ("MOV", ("EBP", "ESP"))] or
                shape[2][0] != "MOV" or shape[2][1][0] != "EAX" or
                c.memory(shape[2][1][1], {}) is None or
                shape[3:6] != [("MOV", ("ECX", "dword ptr [EBP + 0x8]")),
                               ("PUSH", ("EAX",)), ("PUSH", ("ECX",))] or
                shape[6][0] != "CALL" or "!?bf_malloc@memory@" not in import_target(ins[6], pe, funcs) or
                shape[7:] != [("ADD", ("ESP", "0x8")), ("POP", ("EBP",)), ("RET", ())]):
            continue
        result.add(a)
    return result


def chains(regs, funcs, stores, names, table_classes=None, allocators=None, elf=False):
    result = collections.defaultdict(set)
    for cid, digest, owner, factory in regs:
        candidates = (constructor_calls(funcs[factory], allocators, elf) if allocators is not None else
                      {c.number(i.ops[0]) for i in funcs[factory] if i.mnemonic == "CALL" and i.ops})
        cls = factory_class(names.get(factory, "")) if names else ""
        for ctor in candidates & stores.keys():
            table = stores[ctor]
            if table_classes is not None:
                actual = table_classes.get(table)
                if not cls or cls != actual:
                    continue
                if ctor != factory and not names.get(ctor, "").startswith(cls + "::" + cls.rsplit("::", 1)[-1] + "("):
                    continue
            result[cid, digest].add((owner, factory, ctor, table, cls))
    return result


def decode(root, export=None, binary=None, game=None):
    import name_map as nm
    export = export or root / "out/name-map/exports"
    if not (export / "bf2/console-instructions.tsv").exists():
        return []
    binary = input_path(binary, "BF2_LINUX_SERVER_DIR", "bin", "ia-32", "bf2")
    game = input_path(game, "BF2_RETAIL_GAME_DIR")
    elf = nm.Elf(binary)
    from client_classify import verify_image
    verify_image(binary, export / "bf2", "bf2")
    names = {int(r["address"], 16): r["symbol"] for r in nm.table(root / "docs/tracks/bf2/ledger.csv", ("address", "symbol"))}
    linux_tables = nm.elf_tables(elf, names)
    tclasses = {a + 8: cls for cls, ts in linux_tables.items() for a, _ in ts}
    fs = c.instructions(export / "bf2/console-instructions.tsv")
    meta = nm.table(export / "bf2/functions.tsv", ("entry", "name", "namespace"), "\t")
    string_ctors = {int(r["entry"], 16) for r in meta if r["name"] == "string" and r["namespace"] == "<EXTERNAL>::std::string"}
    lr = registrations(elf, fs, string_ctors, elf=True)
    allocators = {int(r["entry"], 16) for r in meta if r["name"] == "operator.new" and r["namespace"] == "<EXTERNAL>"}
    linux = chains(lr, fs, installed(export / "bf2", fs, elf=True), names, tclasses, allocators, elf=True)
    out = []
    for key, cs in sorted(linux.items()):
        if len(cs) == 1:
            owner, factory, ctor, vt, cls = next(iter(cs))
            out.append(dict(zip(FIELDS, ("bf2", key[0], key[1], c.hx(owner), c.hx(factory), c.hx(ctor), c.hx(vt),
                                         cls, c.hx(factory), c.hx(ctor), c.hx(vt - 8)))))
    for image, sub in c.SUBDIRS.items():
        verify_image(game / image, export / sub, image)
        pe = PE(game / image)
        fs = c.instructions(export / sub / "console-instructions.tsv")
        strings = {a for a, n in pe.imports.items() if "!??0?$basic_string@" in n}
        rs = registrations(pe, fs, strings, pe_record_ctors(pe, fs))
        allocators = pe_allocators(pe, fs)
        windows = chains(rs, fs, installed(export / sub, fs), {}, allocators=allocators)
        for key, cs in sorted(windows.items()):
            if len(cs) != 1 or len(linux.get(key, ())) != 1:
                continue
            owner, factory, ctor, vt, _ = next(iter(cs))
            _, efactory, ector, evt, cls = next(iter(linux[key]))
            out.append(dict(zip(FIELDS, (image, key[0], key[1], c.hx(owner), c.hx(factory), c.hx(ctor), c.hx(vt),
                                         cls, c.hx(efactory), c.hx(ector), c.hx(evt - 8)))))
    return sorted(out, key=lambda r: (r["image"], r["class_id"], r["table"]))


def csv_text(data):
    out = io.StringIO(newline="")
    w = csv.DictWriter(out, FIELDS, lineterminator="\n")
    w.writeheader()
    w.writerows(data)
    return out.getvalue()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--root", type=Path, default=client.REPO)
    p.add_argument("--export", type=Path, help="feature directory (default: out/name-map/exports under --root)")
    p.add_argument("--binary", type=Path, help="Linux ia-32 image; defaults to $BF2_LINUX_SERVER_DIR/bin/ia-32/bf2")
    p.add_argument("--game", type=Path, help="original Windows images; defaults to $BF2_RETAIL_GAME_DIR")
    p.add_argument("--check", action="store_true")
    a = p.parse_args()
    require_input(p, a, "--binary", "BF2_LINUX_SERVER_DIR", "bin", "ia-32", "bf2")
    require_input(p, a, "--game", "BF2_RETAIL_GAME_DIR")
    text = csv_text(decode(a.root, a.export, a.binary, a.game))
    dest = a.root / "docs/tracks/client/class-registry.csv"
    if a.check:
        return 0 if client.check_text(dest, text) else 1
    dest.write_text(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
