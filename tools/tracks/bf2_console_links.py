"""Exact console list ownership from ia-32 call arguments and source accessors.

[CHOSEN, not recovered] inventory rules. Only immediate/register copies and
frame-local addresses are followed. Unknown values, branches and calls invalidate
values; no list is inferred from proximity. The hidden list::insert result is
argument zero, its receiver is argument one, and its value reference is argument
three. Module init must pass that same list to registerConsoleObjects. In source,
the binding and the accessor registered by that same module must resolve to the
same literal consoleBindingList tag. This proves ownership, not target behavior.
"""

import collections
import os
import re

import srv_ledger as srv


def calls(insns, this_base=None):
    """Yield direct calls with known outgoing values and dereferenced locals."""
    from bf2_evidence import gc
    regs, stack, frame = {}, {}, {8: this_base} if this_base is not None else {}

    def value(op):
        if op.startswith("$"):
            return gc.imm(op)
        if op in gc.REG32:
            return regs.get(op)
        mem = gc.parse_mem(op)
        if mem and not mem[2]:
            return (frame if mem[1] == "%ebp" else stack if mem[1] == "%esp" else {}).get(mem[0])

    for i in insns:
        if i.mn.startswith("call"):
            resolved = {k: frame.get(v[1]) if isinstance(v, tuple) and v[0] == "frame" else v
                        for k, v in stack.items()}
            yield i, dict(stack), resolved
            for r in ("%eax", "%ecx", "%edx"):
                regs.pop(r, None)
            stack.clear()
            frame = {8: this_base} if this_base is not None else {}
        elif i.mn.startswith("j"):
            regs.clear()
            stack.clear()
            frame.clear()
        elif i.mn in ("movl", "leal") and len(i.ops) == 2:
            src, dst = i.ops
            mem = gc.parse_mem(src)
            v = (("frame", mem[0]) if mem and mem[1] == "%ebp" and not mem[2] else None) if i.mn == "leal" else value(src)
            if dst in gc.REG32:
                regs[dst] = v
            else:
                mem = gc.parse_mem(dst)
                if mem and not mem[2] and mem[1] in ("%ebp", "%esp"):
                    (frame if mem[1] == "%ebp" else stack)[mem[0]] = v
        elif i.mn == "xorl" and len(i.ops) == 2 and i.ops[0] == i.ops[1]:
            regs[i.ops[1]] = 0
        elif i.mn in ("pushl", "popl") or i.ops and i.ops[-1] == "%esp":
            stack.clear()
        elif i.ops and i.ops[-1] in gc.REG32 and i.mn not in ("cmpl", "testl", "pushl"):
            regs.pop(i.ops[-1], None)
        elif i.ops and i.ops[-1] in ("%al", "%ah", "%cl", "%ch", "%dl", "%dh", "%bl", "%bh"):
            regs.pop("%e" + i.ops[-1][1] + "x", None)


def binary_links(elf, funcs, regs):
    """Return instance -> (list, insertion site), and list -> module init names."""
    links = collections.defaultdict(set)
    modules = collections.defaultdict(set)
    for addr, insns in funcs.items():
        symbols = elf.sym_at(addr)
        is_init = any(s["dem"].endswith("::init()") for s in symbols)
        for i, args, refs in calls(insns):
            name = i.tsym or ""
            if "ConsoleObject" in name and "6insertE" in name and isinstance(args.get(4), int) and isinstance(refs.get(12), int):
                links[refs[12]].add((args[4], i.addr))
            if is_init and "22registerConsoleObjectsE" in name and isinstance(args.get(4), int):
                for s in symbols:
                    if s["dem"].endswith("::init()"):
                        modules[args[4]].add((s["dem"].removesuffix("()"), addr, i.addr))
    # Constructors may insert relative to their receiver rather than inlining it.
    for reg in regs.values():
        if links.get(reg["instance"]):
            continue
        for i, args, _ in calls(funcs.get(reg["init"], [])):
            if args.get(0) != reg["instance"] or not re.search(r"C[12]Ev$", i.tsym or ""):
                continue
            for j, ctor_args, refs in calls(funcs.get(i.target, []), this_base=reg["instance"]):
                if "ConsoleObject" in (j.tsym or "") and "6insertE" in (j.tsym or "") and refs.get(12) == reg["instance"] and isinstance(ctor_args.get(4), int):
                    links[reg["instance"]].add((ctor_args[4], j.addr))
    return links, modules


def literal_tag(expression, raw):
    expression = expression.strip()
    if re.fullmatch(r'"[^"\\]*"', expression):
        return expression[1:-1]
    values = set(re.findall(r"\b" + re.escape(expression) + r'\s*=\s*"([^"\\]*)"\s*;', raw))
    return next(iter(values)) if len(values) == 1 else None


def source_links(paths, parser, repo):
    """Resolve unique accessor names and literal tags registered in module init."""
    accessors = collections.defaultdict(set)
    initializers = []
    for rel in paths:
        with open(os.path.join(repo, rel), errors="replace") as f:
            raw = f.read()
        if "consoleBindingList" not in raw and "registerConsoleObjects" not in raw:
            continue
        code, _ = srv.bl.blank_code(raw)
        for d in parser(rel)[0]:
            locations = list(re.finditer(r"\b" + re.escape(d["qual"]) + r"\s*\(", code))
            source_line = raw.count("\n", 0, locations[0].start()) + 1 if len(locations) == 1 else d["line"]
            tag = re.fullmatch(r'\{\s*return\s+consoleBindingList\(([^()]*)\);\s*\}', d["body"])
            if tag:
                literal = literal_tag(tag[1], raw)
                if literal is not None:
                    accessors[d["comps"][-1]].add((literal, rel, source_line))
            if d["comps"][-1] == "init" and len(d["comps"]) >= 2:
                for call in re.finditer(r'(?<!un)registerConsoleObjects\(\s*([\w:]+)\(\)\s*\)', d["body"]):
                    initializers.append((d["comps"][-2], call[1].split("::")[-1], rel, source_line))
    result = collections.defaultdict(set)
    for cls, accessor, rel, line in initializers:
        matches = accessors[accessor]
        if len(matches) == 1:
            tag, source, source_line = next(iter(matches))
            result[tag].add((cls, rel, line, source, source_line))
    return result


def ownership(elf, funcs, regs, paths, parser, repo):
    links, modules = binary_links(elf, funcs, regs)
    source = source_links(paths, parser, repo)
    result = {}
    for key, reg in regs.items():
        if len(links[reg["instance"]]) != 1:
            continue
        address, insertion = next(iter(links[reg["instance"]]))
        reg["list_link"] = "list 0x%08x insert 0x%08x; %s" % (address, insertion, " | ".join(
            "%s 0x%08x register 0x%08x" % m for m in sorted(modules[address])))
        # The list and init body exist, but initModules 0x0813B120 never constructs
        # HudCompModule (vtable address point 0x0894FDE8 has no construction reference).
        # List ownership does not prove that dedicated startup registers it.
        if address == 0x08b0cc84:
            reg["list_link"] += "; dormant: dedicated initModules 0x0813b120 never constructs HudCompModule"
        reg["source_lists"] = source
        for module, init, call in modules[address]:
            cls = module.split("::")[-2]
            for tag, registrations in source.items():
                matches = [s for s in registrations if s[0] == cls]
                if len(matches) == 1:
                    s = matches[0]
                    result.setdefault(key, {})[tag] = (
                        "list 0x%08x insert 0x%08x; %s 0x%08x register 0x%08x; %s:%d accessor %s:%d" %
                        (address, insertion, module, init, call, s[1], s[2], s[3], s[4]))
    return result
