"""Binary and source evidence for the whole-server ledger.

[CHOSEN, not recovered] bookkeeping; no engine implementation is supplied.

No generated class number is matched to a current source line. Registration stores
identify the console spelling; the executor independently identifies its target.
Disassembly is cached outside tracked sources, keyed by the complete image hash.

Split source files inherit an original TU only from matched, strong non-console
bodies with an original local FILE or singleton FILE segment, or independently
target-proved bindings in the same current
BF2_CONSOLE_OBJECT declaration block (not every block with the same prefix).
Several files may
belong to one TU; contradictory TU sets are never collapsed by majority vote.
An invocation's attached ELF executor citation is also an exact TU anchor when
its console name, prefix and every observed shape field agree. A citation does
not prove the bound operation. Duplicate invocations require a distinguishing
receiver/target, relative position within an independently identified original
declaration, or instruction-identical registrations with equal source multiplicity.
The last case explicitly records interchangeable source locations.
An original CID load rejects incompatible known source receiver types in both
the target-proved and name/shape passes. A source receiver broader than the
original CID is incompatible; a CID does not prove an operation.
RTTI reads both relocated and statically linked vtable address points. Runtime
objects can check a template CID; only a receiver with its own CID or proven
IObjectTemplate ancestry is comparable. Overloaded virtual names do not prove a
specific slot without overload type evidence. bf2_console_links documents the
initializer-list/module-init/source-tag ownership chain.
"""

import collections
import anonymous_tu
import hashlib
import os
import re
import sys

import srv_ledger as srv

sys.path.insert(0, os.path.join(srv.REPO, "tools/ai-reconstruct"))
import gen_console_bindings as gc


def console_key(mangled):
    m = re.search(r"(\d+)(_GLOBAL__N_)", mangled)
    if not m:
        return None
    end = m.start(2) + int(m[1])
    n = re.match(r"(\d+)ConsoleClass", mangled[end:])
    if not n:
        return None
    start = end + len(n[1])
    cls = mangled[start:start + int(n[1])]
    return (mangled[m.start(2):end], int(cls[12:])) if re.fullmatch(r"ConsoleClass\d+", cls) else None


def load_binary(path, cache):
    elf = gc.Elf(path)
    digest = hashlib.sha256(elf.data).hexdigest()
    os.makedirs(cache, exist_ok=True)
    dest = os.path.join(cache, digest + ".disassembly")
    if not os.path.exists(dest):
        listing = gc.run(["objdump", "-d", "--no-show-raw-insn", path])
        with open(dest + ".tmp", "w") as f:
            f.write(listing)
        os.replace(dest + ".tmp", dest)
    # Retain only functions used by this analysis, not the entire decoded image.
    wanted = {s["addr"] for s in elf.syms if console_key(s["mangled"]) or
              "__static_initialization_and_destruction_" in s["mangled"] or s["dem"].endswith("::init()")}
    funcs, current = {}, None
    with open(dest) as f:
        for line in f:
            m = gc.LABEL_RE.match(line.strip())
            if m:
                addr = int(m[1], 16)
                current = funcs.setdefault(addr, []) if addr in wanted else None
            elif current is not None:
                m = gc.INSN_RE.match(line)
                if m and m[2] != "nop":
                    current.append(gc.Insn(int(m[1], 16), m[2], m[3]))
    return elf, funcs


def constant_stores(insns, calls=None, this_base=None):
    """Collect immediate absolute stores; calls invalidate volatile registers.

    Values from loads, arithmetic or control-flow joins are never guessed. Each
    object must have a unique vptr and name across all observed stores.
    """
    regs, stack, stores = {}, {}, collections.defaultdict(set)
    for i in insns:
        if i.mn.startswith("call"):
            if calls is not None and i.target is not None:
                calls.append((i.target, stack.get(0)))
            for r in ("%eax", "%ecx", "%edx"):
                regs.pop(r, None)
        elif i.mn.startswith("j"):
            regs.clear()
        elif i.mn == "xorl" and len(i.ops) == 2 and i.ops[0] == i.ops[1] and i.ops[1] in gc.REG32:
            regs[i.ops[1]] = 0
        elif len(i.ops) == 2:
            src, dst = i.ops
            val = gc.imm(src) if src.startswith("$") else regs.get(src)
            if src == "0x8(%ebp)" and this_base is not None:
                val = this_base
            if i.mn in ("movl", "movb", "movw"):
                if dst in gc.REG32:
                    if val is None:
                        regs.pop(dst, None)
                    else:
                        regs[dst] = val
                elif re.fullmatch(r"0x[0-9a-f]+", dst) and val is not None:
                    stores[int(dst, 16)].add(val)
                else:
                    pm = gc.parse_mem(dst)
                    if pm and not pm[2]:
                        if pm[1] == "%esp":
                            stack[pm[0]] = val
                        elif pm[1] in regs and val is not None:
                            stores[regs[pm[1]] + pm[0]].add(val)
            elif dst in gc.REG32:
                regs.pop(dst, None)
    return stores


def registrations(elf, funcs, files, syms):
    vtables = {s["addr"] + 8: console_key(s["mangled"]) for s in elf.syms
               if s["mangled"].startswith("_ZTV") and console_key(s["mangled"])}
    initializers = {s["addr"]: s for s in syms
                    if "__static_initialization_and_destruction_" in s["mangled"]}
    result = {}
    for addr, s in initializers.items():
        calls = []
        stores = constant_stores(funcs.get(addr, []), calls=calls)
        for target, instance in calls:
            targets = elf.sym_at(target)
            if instance is None or not any(console_key(t["mangled"]) and
                                            re.search(r"C[12]Ev$", t["mangled"]) for t in targets):
                continue
            # An out-of-line constructor has the same stores relative to this.
            sentinel = 1 << 32
            relative = constant_stores(funcs.get(target, []), this_base=sentinel)
            for offset, values in relative.items():
                if sentinel <= offset < sentinel + 0x100:
                    stores[instance + offset - sentinel].update(values)
        declarations, metadata, defaults_trace = {}, {}, []
        prefixes = registration_prefixes(elf, funcs.get(addr, []), funcs=funcs, declarations=declarations,
                                         metadata=metadata, defaults_trace=defaults_trace)
        if not hasattr(elf, "console_defaults_trace"):
            elf.console_defaults_trace = {}
        elf.console_defaults_trace[addr] = defaults_trace
        for base, values in stores.items():
            hits = values & vtables.keys()
            if len(hits) != 1:
                continue
            key = vtables[next(iter(hits))]
            names = {elf.cstr(v) for v in stores.get(base + 12, [])}
            names = {n for n in names if n and re.fullmatch(r"[\w.]+", n)}
            if len(names) == 1 and s["fileno"] is not None:
                record = dict(key=key, name=next(iter(names)), tu=s["fileno"],
                              init=addr, instance=base, vtable=next(iter(hits)),
                              prefix=prefixes.get(base + 8, ""))
                record["declaration"] = declarations.get(base + 8)
                record["defaults"] = tuple(metadata.get(base + offset) for offset in (8, 16, 20))
                record["shape"] = {}
                for offset, field in ((4, "kind"), (24, "min"), (28, "max"), (161, "dynamic")):
                    values_at = stores.get(base + offset, set())
                    if len(values_at) == 1:
                        record["shape"][field] = next(iter(values_at))
                returns = {elf.cstr(v) for v in stores.get(base + 76, set())}
                if len(returns) == 1 and None not in returns:
                    record["shape"]["returns"] = int(next(iter(returns)) != "void")
                for n in range(record["shape"].get("max", 0)):
                    types = {elf.cstr(v) for v in stores.get(base + 80 + 4 * n, set())}
                    if len(types) == 1 and None not in types:
                        record["shape"]["arg%d" % (n + 1)] = argument_type(next(iter(types)))
                if key in result and result[key] != record:
                    raise ValueError("conflicting console registration: %r" % (key,))
                result[key] = record
    return result


def registration_prefixes(elf, insns, funcs=None, initial_globals=None, this_base=None,
                          declarations=None, default_block=None, metadata=None, defaults_trace=None):
    """Follow the initialize=1, priority=65535 arm to defaults and name stores.

    SetConsoleClassDefaults C1 at 0x083be5c0 copies argument 1 and lowercases
    its first character into mDefaultDynamicObjectName; the static name retains
    the literal. Unknown comparisons take the fall-through arm (STL refcounts),
    never supply an inferred value. Only actual default-name loads/stores count.
    """
    if not hasattr(elf, "ledger_defaults"):
        elf.ledger_defaults = {s["addr"]: "dynamic" if "Dynamic" in s["mangled"] else "static"
                               for s in elf.syms if "mDefaultDynamicObjectNameE" in s["mangled"] or
                               "mDefaultStaticObjectNameE" in s["mangled"]}
    defaults = elf.ledger_defaults
    regs, stack = {}, {}
    frame = {8: 1, 12: 65535} if this_base is None else {8: this_base}
    globals_, result = dict(initial_globals or {}), {}
    index = {i.addr: n for n, i in enumerate(insns)}
    k, steps, flags = 0, 0, None

    def value(op):
        if op.startswith("$"):
            return gc.imm(op)
        if op in gc.REG32:
            return regs.get(op)
        if op in ("%al", "%bl", "%cl", "%dl"):
            v = regs.get("%e" + op[1] + "x")
            return v & 255 if isinstance(v, int) else None
        if re.fullmatch(r"0x[0-9a-f]+", op):
            return globals_.get(int(op, 16))
        pm = gc.parse_mem(op)
        if pm and not pm[2]:
            return (frame if pm[1] == "%ebp" else stack if pm[1] == "%esp" else {}).get(pm[0])
        return None

    while k < len(insns):
        steps += 1
        if steps > 400000:
            return result  # retain only already observed prefix stores
        i = insns[k]
        nxt = k + 1
        if i.mn.startswith("call"):
            if i.tsym and "SetConsoleClassDefaultsC" in i.tsym:
                default_block = i.addr
                literal = stack.get(4)
                name = elf.cstr(literal) if isinstance(literal, int) else None
                if name is not None:
                    for a, kind in defaults.items():
                        globals_[a] = name[:1].lower() + name[1:] if kind == "dynamic" else name
                    # SetConsoleClassDefaults 0x083be608/0x083be61b stores
                    # arg2 (uint32 access) and arg3 (uint8 category).
                    globals_[0x08abbc34] = stack.get(8)
                    category = stack.get(12)
                    globals_[0x08abbc38] = category & 255 if isinstance(category, int) else None
                    if defaults_trace is not None:
                        defaults_trace.append((i.addr, name, globals_[0x08abbc34], globals_[0x08abbc38]))
                else:
                    globals_.clear()
            elif (funcs is not None and this_base is None and i.tsym and console_key(i.tsym) and
                  re.search(r"C[12]Ev$", i.tsym) and isinstance(stack.get(0), int)):
                result.update(registration_prefixes(elf, funcs.get(i.target, []),
                              initial_globals=globals_, this_base=stack[0],
                              declarations=declarations, default_block=default_block, metadata=metadata))
            for r in ("%eax", "%ecx", "%edx"):
                regs.pop(r, None)
            flags = None
        elif i.mn in ("movl", "movzbl", "movb") and len(i.ops) == 2:
            src, dst = i.ops
            v = value(src)
            if dst in gc.REG32:
                regs[dst] = v
            elif re.fullmatch(r"0x[0-9a-f]+", dst):
                if metadata is not None and v is not None:
                    metadata[int(dst, 16)] = v
                if isinstance(v, str):
                    result[int(dst, 16)] = v
                    if declarations is not None:
                        declarations[int(dst, 16)] = default_block
            else:
                pm = gc.parse_mem(dst)
                if pm and not pm[2] and pm[1] in ("%esp", "%ebp"):
                    (stack if pm[1] == "%esp" else frame)[pm[0]] = v
                elif pm and not pm[2] and isinstance(regs.get(pm[1]), int) and isinstance(v, str):
                    result[regs[pm[1]] + pm[0]] = v
                    if declarations is not None:
                        declarations[regs[pm[1]] + pm[0]] = default_block
                if (metadata is not None and pm and not pm[2] and
                        isinstance(regs.get(pm[1]), int) and v is not None):
                    metadata[regs[pm[1]] + pm[0]] = v
        elif i.mn == "xorl" and len(i.ops) == 2 and i.ops[0] == i.ops[1]:
            regs[i.ops[1]], flags = 0, 0
        elif i.mn.startswith("cmp") and len(i.ops) == 2:
            a, b = value(i.ops[1]), value(i.ops[0])
            flags = a - b if isinstance(a, int) and isinstance(b, int) else None
        elif i.mn in ("incl", "decl", "addl", "subl"):
            dst = i.ops[-1]
            if dst == "%esp":
                k = nxt
                continue
            previous = value(dst)
            delta = 1 if i.mn == "incl" else -1 if i.mn == "decl" else gc.imm(i.ops[0])
            if i.mn == "subl" and delta is not None:
                delta = -delta
            new = (previous + delta) & 0xffffffff if isinstance(previous, int) and delta is not None else None
            flags = new
            if dst in gc.REG32:
                regs[dst] = new
            else:
                pm = gc.parse_mem(dst)
                if pm and not pm[2] and pm[1] in ("%esp", "%ebp"):
                    (stack if pm[1] == "%esp" else frame)[pm[0]] = new
        elif i.mn.startswith("j"):
            take = i.mn == "jmp" or (flags is not None and
                   {"je": flags == 0, "jne": flags != 0, "jg": flags > 0,
                    "jge": flags >= 0, "jl": flags < 0, "jle": flags <= 0}.get(i.mn, False))
            if take:
                if i.target not in index:
                    break
                nxt = index[i.target]
        elif i.mn.startswith("ret"):
            break
        elif i.mn in ("testl", "testb"):
            v = value(i.ops[0]) if i.ops and i.ops[0] == i.ops[-1] else None
            flags = v if isinstance(v, int) else None
        elif i.ops and i.ops[-1] in gc.REG32 and i.ops[-1] not in ("%esp", "%ebp"):
            regs.pop(i.ops[-1], None)
            flags = None
        k = nxt
    return result


def macro_definitions(raw):
    result = {}
    for m in re.finditer(r"(?m)^#define\s+(\w+)(?:\(([^\n]*)\))?\s*([^\n]*)(?:\n|$)", raw):
        # Read continuation lines independently of the greedy parameter match.
        end = raw.find("\n", m.start())
        while end >= 0 and raw[:end].rstrip().endswith("\\"):
            end = raw.find("\n", end + 1)
        result[m[1]] = raw[m.start():end if end >= 0 else len(raw)]
    return result


def macro_members(name, definitions, seen=None):
    seen = set() if seen is None else seen
    if name in seen:
        return set()
    seen.add(name)
    body = definitions.get(name, "")
    names = ("getReturnValueAsString", "isObjectActive", "objectHasRange", "getObjectRange",
             "getObjectRangeAsString", "checkObjectRange", "setArgFromString", "executeObjectMethod",
             "getObjectDeltaAsString")
    members = {n for n in names if re.search(r"\b" + n + r"\s*\(", body)}
    for helper in set(re.findall(r"\b\w+\b", body)) & definitions.keys():
        members |= macro_members(helper, definitions, seen)
    # An implicit derived destructor emits D0/D1; no separately written body.
    if "class BF2_CC_NAME" in body:
        members.add("~ConsoleClass")
    if re.search(r"\bBF2_CC_NAME\s*\(", body):
        members.add("ConsoleClass")
    return members


def source_bindings(paths, repo):
    with open(os.path.join(repo, "Code/BF2/Core/ConsoleObjectMacro.h")) as f:
        definitions = macro_definitions(f.read())
    base_members = {name: macro_members(name, definitions) for name in definitions}
    result = []
    for rel in paths:
        first_site = len(result)
        with open(os.path.join(repo, rel), errors="replace") as f:
            raw = f.read()
        if "ConsoleObjectBaseImpl" not in raw and "BF2_CONSOLE" not in raw and "BF2_CC_HEAD" not in raw:
            continue
        local = macro_definitions(raw)
        macros = dict(definitions, **local)
        members_at = (dict(base_members, **{name: macro_members(name, macros) for name in local})
                      if local else base_members)
        bindings = {name for name, members in members_at.items() if "executeObjectMethod" in members and
                    ("~ConsoleClass" in members or "ConsoleObjectBaseImpl" in macros[name])}
        code, _ = srv.bl.blank_code(raw)
        prefix, prefix_block = "", None
        for m in re.finditer(r"\b(\w+)\s*\(", code):
            if m[1] == "BF2_CONSOLE_OBJECT":
                start = code.find("(", m.start())
                end = srv.bl.find_matching(code, start, "(", ")")
                name = srv.bl.split_top(raw[start + 1:end], ",")[0].strip().strip('"')
                prefix = name[0].lower() + name[1:] if name else ""
                prefix_block = m.start()
                continue
            if m[1] not in bindings:
                continue
            start = code.find("(", m.start())
            end = srv.bl.find_matching(code, start, "(", ")")
            args = macro_args(raw[start + 1:end])
            expanded = expand_binding(m[1] + "(" + raw[start + 1:end] + ")", macros)
            site = binding_body(expanded)
            if not site:
                continue
            # Only the attached comment block counts, optionally separated by
            # the object-default declaration. Unrelated earlier addresses do not.
            before = raw[:m.start()]
            before = re.sub(r'BF2_CONSOLE_OBJECT\([^\n]*\)\s*$', '', before)
            attached = re.search(r'(?:(?:^[ \t]*//[^\n]*\n)+)\s*\Z', before, re.M)
            note = attached[0] if attached else ""
            citations = {int(a[1], 16) for a in srv.ADDR_RE.finditer(note) if
                         "ELF" in note.upper() and not srv.ADDR_EXCLUDE_RE.search(
                             note[max(0, a.start() - 24):a.start()])}
            result.append(dict(site, file=rel, line=raw.count("\n", 0, m.start()) + 1,
                               macro=m[1], args=args, prefix=prefix,
                               list_expression=(re.search(r"consoleBindingList\(([^()]*)\)", expanded)[1]
                                                if re.search(r"consoleBindingList\(([^()]*)\)", expanded) else ""),
                               prefix_block=prefix_block,
                               citations=citations,
                               params=re.match(r"#define\s+\w+\(([^)]*)\)", macros[m[1]])[1].split(",")))
        # Explicit classes use the same registration fields and hook bodies. No
        # correspondence is inferred from their (often historical) class names.
        local_classes = {}
        for m in re.finditer(r"\bclass\s+(\w+)\s*:\s*public\s+((?:::)?[\w:]+)\s*\{", code):
            end = srv.bl.find_matching(code, m.end() - 1, "{", "}")
            base = m[2].split("::")[-1]
            body = raw[m.start():end + 1]
            if base == "ConsoleObjectBaseImpl":
                local_classes[m[1]] = body
            elif base in local_classes:
                parent = local_classes[base]
                ctor = re.search(r"\b" + re.escape(base) + r"\s*\(([^)]*)\)\s*\{", parent)
                init = re.search(r":\s*" + re.escape(base) + r"\s*\(", body)
                if not ctor or not init:
                    continue
                close = srv.bl.find_matching(body, init.end() - 1, "(", ")")
                args = macro_args(body[init.end():close])
                params = [re.search(r"(\w+)\s*$", p)[1] for p in macro_args(ctor[1])]
                if len(args) != len(params):
                    continue
                values = dict(zip(params, args))
                parent = re.sub(r"\b\w+\b", lambda t: values.get(t[0], t[0]), parent)
                body += "\n" + parent
            else:
                continue
            site = binding_body(expand_binding(body, macros))
            if not site:
                # A constructor parameter can supply the registered name of
                # several explicit (including class-template) instances.
                ctor = re.search(r"\b" + re.escape(m[1]) + r"\s*\(([^)]*)\)\s*\{", body)
                if not ctor:
                    continue
                params = [re.search(r"(\w+)\s*$", p)[1] for p in macro_args(ctor[1]) if p.strip()]
                pattern = r"\b" + re.escape(m[1]) + r"(?:<[^;{}]+>)?\s+\w+\s*\("
                for instance in re.finditer(pattern, code[end + 1:]):
                    location = end + 1 + instance.start()
                    start = end + instance.end()
                    close = srv.bl.find_matching(code, start, "(", ")")
                    args = macro_args(raw[start + 1:close])
                    if len(args) != len(params):
                        continue
                    values, concrete = dict(zip(params, args)), body
                    body_code, _ = srv.bl.blank_code(body)
                    for token in reversed(list(re.finditer(r"\b\w+\b", body_code))):
                        if token[0] in values:
                            concrete = concrete[:token.start()] + values[token[0]] + concrete[token.end():]
                    instance_site = binding_body(expand_binding(concrete, macros))
                    if instance_site:
                        defaults = list(re.finditer(r'BF2_CONSOLE_OBJECT\s*\(\s*"([^"\n]+)"', raw[:location]))
                        name = defaults[-1][1] if defaults else ""
                        result.append(dict(instance_site, file=rel, line=raw.count("\n", 0, location) + 1,
                                           macro="handwritten " + m[1], args=[], params=[],
                                           prefix_block=defaults[-1].start() if defaults else None,
                                           prefix=name[:1].lower() + name[1:]))
                continue
            instance = re.search(r"\b" + re.escape(m[1]) + r"\s+\w+\s*;", code[end + 1:])
            location = end + 1 + instance.start() if instance else m.start()
            defaults = list(re.finditer(r'BF2_CONSOLE_OBJECT\s*\(\s*"([^"\n]+)"', raw[:location]))
            name = defaults[-1][1] if defaults else ""
            literal = re.search(r'\bm_objectName\s*=\s*"([^"\n]+)"', body)
            if literal:
                name = literal[1]
            result.append(dict(site, file=rel, line=raw.count("\n", 0, m.start()) + 1,
                               macro="handwritten " + m[1], args=[], params=[],
                               instance_line=raw.count("\n", 0, location) + 1,
                               prefix_block=defaults[-1].start() if defaults else None,
                               prefix=name[:1].lower() + name[1:]))
        from bf2_console_links import literal_tag
        from bf2_open import image_view
        dedicated_lines = image_view(raw, True).splitlines()
        raw_lines = raw.splitlines()
        for site in result[first_site:]:
            line = site["line"] - 1
            site["dedicated"] = bool(dedicated_lines[site.get("instance_line", site["line"]) - 1].strip())
            expression = site.get("list_expression")
            if expression is None:
                # Handwritten constructors register through the same accessor.
                tail = "\n".join(raw_lines[line:])
                match = re.search(r"consoleBindingList\(([^()]*)\)\.push_back\(this\)", tail)
                expression = match[1] if match else ""
            site["list_tag"] = literal_tag(expression, raw)
            site["declaration_line"] = raw.count("\n", 0, site["prefix_block"]) + 1 if site.get("prefix_block") is not None else None
            markers = []
            for marker in re.finditer(r"(?m)^.*\[CHOSEN[^\n]*\n(?://[^\n]*\n)*", raw):
                note = marker[0]
                if marker.start() > sum(len(s) + 1 for s in raw_lines[:line]):
                    continue
                leaf = site["name"].split(".")[-1]
                if (re.search(r"\b" + re.escape(leaf) + r"\b", note) and
                        re.search(r"metadata|registers|registered", note, re.I) or
                        "Vehicle-category arguments" in note and site["name"] in ("addVehicleDamage", "addVehicleTimer") or
                        "inactive bindings" in note and site["name"] in ("screenMode", "listScreenModes")):
                    markers.append(raw.count("\n", 0, marker.start()) + 1)
            if markers:
                site["difference_marker"] = "%s:%d" % (rel, markers[-1])
    return result


def expand_binding(text, definitions, seen=frozenset()):
    """Expand only known console helpers, preserving unknown C++ expressions.

    Parameters, stringification and token pasting follow the written definition;
    no preprocessor condition, include, or __LINE__ identity is inferred.
    """
    code, _ = srv.bl.blank_code(text)
    edits = []
    end_at = 0
    for m in re.finditer(r"\b[A-Za-z_]\w*\b", code):
        name = m[0]
        if m.start() < end_at or name in seen or name not in definitions or name in (
                "BF2_CC_NAME", "BF2_CC_INSTANCE", "BF2_CC_CAT", "BF2_CC_CAT2"):
            continue
        definition = re.sub(r"[ \t]*\\\n[ \t]*", " ", definitions[name])
        head = re.match(r"#define\s+\w+(\(([^)]*)\))?[ \t]*(.*)", definition, re.S)
        if not head:
            continue
        body, end = head[3], m.end()
        if head[1] is not None:
            start = end
            while start < len(code) and code[start].isspace():
                start += 1
            if start == len(code) or code[start] != "(":
                continue
            end = srv.bl.find_matching(code, start, "(", ")") + 1
            params = [p.strip() for p in head[2].split(",") if p.strip()]
            args = macro_args(text[start + 1:end - 1]) if params else []
            if len(params) != len(args):
                continue
            values = dict(zip(params, args))
            body = re.sub(r"(?<!#)#(?!#)\s*(\w+)",
                          lambda t: '"' + values[t[1]].replace('"', '\\"') + '"' if t[1] in values else t[0], body)
            body_code, _ = srv.bl.blank_code(body)
            for token in reversed(list(re.finditer(r"\b\w+\b", body_code))):
                if token[0] in values:
                    body = body[:token.start()] + values[token[0]] + body[token.end():]
            body = re.sub(r"\s*##\s*", "", body)
        edits.append((m.start(), end, expand_binding(body, definitions, seen | {name})))
        end_at = end
    for start, end, body in reversed(edits):
        text = text[:start] + body + text[end:]
    return text


def macro_args(text):
    """C macro commas are protected by parentheses, never by '<' or '->'."""
    code, _ = srv.bl.blank_code(text)
    result, start, depth = [], 0, 0
    for i, c in enumerate(code):
        if c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
        elif c == "," and depth == 0:
            result.append(text[start:i].strip())
            start = i + 1
    result.append(text[start:].strip())
    return result


def binding_body(body):
    name = re.search(r'\bm_functionName\s*=\s*\(*\s*"([^"\n]+)"', body)
    if not name:
        return None
    shape = {}
    for member, field in (("m_type", "kind"), ("m_minNoArgs", "min"), ("m_maxNoArgs", "max"),
                          ("m_isDynamic", "dynamic")):
        m = re.search(r"\b" + member + r"\s*=\s*(?:\w+\s*=\s*)*\(*\s*(true|false|\d+)\s*\)*\s*;", body)
        if m:
            shape[field] = int(m[1] == "true") if m[1] in ("true", "false") else int(m[1])
    ret = re.search(r'\bm_returnType\s*=\s*\(*\s*"([^"\n]+)"', body)
    if ret:
        shape["returns"] = int(ret[1] != "void")
    for m in re.finditer(r'\bm_argTypes\s*\[\s*(\d+)\s*\]\s*=\s*\(*\s*"([^"\n]+)"', body):
        shape["arg%d" % (int(m[1]) + 1)] = argument_type(m[2])
    for loop in re.finditer(r"for\s*\(\s*int\s+(\w+)\s*=\s*0\s*;\s*\1\s*<\s*(\d+)\s*;\s*(?:\+\+\1|\1\+\+)\s*\)\s*\{", body):
        end = srv.bl.find_matching(body, loop.end() - 1, "{", "}")
        assignment = re.search(r'\bm_argTypes\s*\[\s*' + re.escape(loop[1]) + r'\s*\]\s*=\s*"([^"\n]+)"', body[loop.end():end])
        if assignment:
            for n in range(int(loop[2])):
                shape["arg%d" % (n + 1)] = argument_type(assignment[1])
    argument_call = re.search(r'\barguments\s*\(\s*"', body)
    if argument_call:
        end = srv.bl.find_matching(body, body.index("(", argument_call.start()), "(", ")")
        for n, arg in enumerate(macro_args(body[body.index("(", argument_call.start()) + 1:end]), 1):
            if re.fullmatch(r'"[^"\n]+"', arg):
                shape["arg%d" % n] = argument_type(arg[1:-1])
    for member, field in (("isObjectActive", "active"), ("objectHasRange", "range")):
        m = re.search(r"\b" + member + r"\s*\([^)]*\)[^{;]*\{\s*return\s+\(*(true|false|1|0)\)*\s*;\s*\}", body)
        if m:
            shape[field] = int(m[1] in ("true", "1"))
        elif re.search(r"\b" + member + r"\s*\(", body):
            shape[field] = "conditional"
    formatter = re.search(r"\bgetReturnValueAsString\s*\([^)]*\)[^{;]*\{", body)
    if formatter:
        end = srv.bl.find_matching(body, formatter.end() - 1, "{", "}")
        shape["result"] = int(bool(re.search(r"\bm_hasReturnValue\b", body[formatter.end():end])))
    hooks = macro_members("body", {"body": body})
    hooks.update(("ConsoleClass", "~ConsoleClass"))
    return dict(name=name[1], shape=shape, members=hooks, expanded=body)


def argument_type(name):
    # Namespace qualification does not alter the extractor type. Keep distinct
    # scalar spellings distinct; aliases with unknown identity stay unresolved.
    return re.sub(r"\b(?:\w+::)+", "", name).replace(" ", "")


def binary_shape(reg, members, funcs):
    result = dict(reg.get("shape", {}))
    formatter = next((r for r in members if r["info"]["comps"][-1] == "getReturnValueAsString"), None)
    if formatter and funcs.get(formatter["addr"]):
        # ConsoleObjectBaseImpl::hasReturnValue at 0x083be990 reads +0xA0.
        # Generated value formatters test that same byte; void formatters
        # construct the empty string without reading it, even if returnType
        # advertises a non-void type (several sound bindings do exactly that).
        result["result"] = int(any(gc.parse_mem(op) and gc.parse_mem(op)[0] == 0xa0
                                   for i in funcs[formatter["addr"]] for op in i.ops))
    for member, field in (("isObjectActive", "active"), ("objectHasRange", "range")):
        row = next((r for r in members if r["info"]["comps"][-1] == member), None)
        insns = funcs.get(row["addr"], []) if row else []
        # Leaf Boolean hooks return a literal; any branch, load or call makes
        # activity conditional. Retain an unknown range rather than invent one.
        value = None
        for i in insns:
            if i.mn == "movl" and i.ops[-1:] == ["%eax"]:
                value = gc.imm(i.ops[0]) if i.ops[0].startswith("$") else None
            elif i.mn == "xorl" and i.ops == ["%eax", "%eax"]:
                value = 0
            elif i.mn.startswith(("call", "j")) or (i.ops and i.ops[-1] in ("%eax", "%al") and i.mn not in ("pushl", "popl")):
                value = None
        if insns:
            conditional = any(i.mn.startswith(("call", "j")) for i in insns)
            result[field] = value if value in (0, 1) and not conditional else "conditional"
    return result


def shape_text(shape):
    return "; ".join("%s=%s" % (k, v) for k, v in sorted(shape.items()))


def shape_disagreement(binary, site, members):
    differences = ["%s %s != %s" % (key, value, site["shape"][key]) for key, value in binary.items()
                   if key in site.get("shape", {}) and value != site["shape"][key]]
    hooks = {r["info"]["comps"][-1] for r in members}
    hooks = {"~ConsoleClass" if h.startswith("~ConsoleClass") else "ConsoleClass" if
             re.fullmatch(r"ConsoleClass\d+", h) else h for h in hooks}
    if hooks - site["members"]:
        differences.append("missing hooks=" + "/".join(sorted(hooks - site["members"])))
    return "; ".join(differences)


def target_names(site):
    """Bound targets, excluding receiver/activity expressions and the list tag."""
    a, macro = site["args"], site["macro"]
    if macro.startswith("handwritten "):
        body = site.get("expanded", "")
        executor = re.search(r"\bexecuteObjectMethod\s*\([^)]*\)[^{]*\{", body)
        if executor:
            code, _ = srv.bl.blank_code(body)
            end = srv.bl.find_matching(code, executor.end() - 1, "{", "}")
            names = set()
            for call in re.finditer(r"\b([A-Za-z_]\w*)\s*\(", code[executor.end():end]):
                start = executor.end() + call.end() - 1
                close = srv.bl.find_matching(code, start, "(", ")")
                if code[close + 1:].lstrip().startswith(("->", ".")):
                    continue  # result used only to obtain the operation's receiver
                if not call[1].startswith("getActive"):
                    names.add(call[1])
            return names - {"if", "switch", "BF2_CC_ARG", "queryInterface"}
    if not macro.startswith("BF2_CONSOLE_"):
        return {a[i].strip() for i, p in enumerate(site.get("params", [])) if i < len(a) and
                p.strip() in ("setFn", "getFn", "setter", "getter", "target", "setCall", "admTarget") and
                re.fullmatch(r"[A-Za-z_]\w*", a[i].strip())}
    if macro == "BF2_CONSOLE_PROPERTY":
        expressions = a[3:5]
    elif macro.startswith("BF2_CONSOLE_PROPERTY_FN") or macro == "BF2_CONSOLE_GETSET_1":
        expressions = a[3:5]
    elif macro == "BF2_CONSOLE_PROPERTY_SETONLY":
        expressions = a[3:4]
    elif macro == "BF2_CONSOLE_FIELD":
        expressions = a[3:4]
    else:
        expressions = a[1:2]
    names = set()
    for expression in expressions:
        # Last qualified/member name, before its optional argument list.
        expression = expression.split("(", 1)[0] if "->" not in expression else expression
        hits = re.findall(r"(?:->|\.|::)([A-Za-z_]\w*)\s*(?:\(|$)", expression)
        if hits:
            names.add(hits[-1])
        elif re.fullmatch(r"[A-Za-z_]\w*", expression):
            names.add(expression)
    return names


def receiver_accesses(insns):
    """Indirect calls through a loaded receiver vptr, excluding this/stream plumbing."""
    regs, slots, fields = {}, set(), set()
    for i in insns:
        for op in i.ops:
            pm = gc.parse_mem(op)
            if pm and not pm[2] and pm[0] and regs.get(pm[1]) == "receiver":
                fields.add(pm[0])
        if i.mn.startswith("call"):
            if i.target is not None:
                tag = ("receiver" if i.tsym and not gc.PLUMBING_RE.match(i.tsym) else None)
            else:
                pm = gc.parse_mem(i.ops[0].lstrip("*")) if i.ops else None
                if pm and regs.get(pm[1]) == "vptr":
                    slots.add(pm[0])
                tag = "receiver" if pm and regs.get(pm[1]) == "vptr" else None
            for r in ("%eax", "%ecx", "%edx"):
                regs.pop(r, None)
            regs["%eax"] = tag
        elif i.mn == "movl" and len(i.ops) == 2 and i.ops[1] in gc.REG32:
            src, dst = i.ops
            if src in regs:
                regs[dst] = regs[src]
            elif re.fullmatch(r"0x[0-9a-f]+", src):
                regs[dst] = "receiver"
            else:
                pm = gc.parse_mem(src)
                regs[dst] = "vptr" if pm and pm[0] == 0 and regs.get(pm[1]) == "receiver" else None
        elif i.ops and i.ops[-1] in gc.REG32 and not i.mn.startswith(("test", "cmp")):
            regs.pop(i.ops[-1], None)
    return slots, fields


def receiver_queries(expression, helpers, seen=None):
    """Literal active-template CIDs, including pure pointer-cast forwarding getters."""
    result = set(re.findall(r'\bgetActiveTemplate\s*\(\s*CID_(\w+)\s*\)', expression))
    seen = set() if seen is None else seen
    for getter in re.findall(r'\b([\w:]+)\s*\(\s*\)', expression):
        name = getter.split('::')[-1]
        if name in seen or len(helpers.get(name, [])) != 1:
            continue
        seen.add(name)
        body = helpers[name][0]
        result.update(re.findall(r'\bgetActiveTemplate\s*\(\s*CID_(\w+)\s*\)', body))
        forward = re.fullmatch(r'\s*\{?\s*return\s+(?:static_cast\s*<[^>]+>\s*\(\s*)?'
                               r'([\w:]+)\s*\(\s*\)\s*\)?\s*;\s*\}?\s*', body)
        if forward:
            result.update(receiver_queries(forward[1] + '()', helpers, seen))
    return result


def virtual_targets(elf, sites, repo, paths, parser=None):
    """Unique source receiver types and original primary-vtable slots.

    Qualified getter names retain their scope. Extern pointer declarations can
    supply a receiver declared in another file only when every declaration of
    that name has the same type. A pure interface without its own table uses
    RTTI-proved descendants through nonvirtual offset-zero bases only when all
    of their operation slots agree. Field offsets are read inside the exact
    source class definition, whether it is in a header or a source file.
    Adapter bodies supply the receiver of their actual member operation, never
    merely the active-object test.
    """
    returns, bodies, tables = {}, {}, collections.defaultdict(list)
    return_citations = collections.defaultdict(set)
    globals_ = collections.defaultdict(set)
    for rel in paths:
        with open(os.path.join(repo, rel), errors="replace") as f:
            raw = f.read()
        if "extern" not in raw:
            continue
        code, _ = srv.bl.blank_code(raw)
        for m in re.finditer(r"\bextern\s+([\w:]+)\s*\*\s*(\w+)\s*;", code):
            globals_[m[2]].add(m[1].split("::")[-1])
    for rel in sorted({s["file"] for s in sites}):
        with open(os.path.join(repo, rel), errors="replace") as f:
            code, _ = srv.bl.blank_code(f.read())
        returns[rel] = collections.defaultdict(set)
        if parser:
            bodies[rel] = collections.defaultdict(list)
            line_starts = [0] + [m.end() for m in re.finditer("\n", code)]
            for d in parser(rel)[0]:
                bodies[rel][d["comps"][-1]].append(srv.bl.blank_code(d["body"])[0])
                start = line_starts[d["line"] - 1]
                head = code[start:code.find("{", start)]
                ret = re.search(r"\b([\w:]+)\s*\*\s*" + re.escape(d["qual"]) + r"\s*\(", head)
                if ret:
                    returns[rel]["::".join(d["comps"])].add(ret[1].split("::")[-1])
                    from bf2_identity import citations
                    return_citations[(rel, "::".join(d["comps"]))].update(citations(d["comment"]))
        for m in re.finditer(r"\b([\w:]+)\s*\*\s*([\w:]+)\s*\([^;{}]*\)\s*\{", code):
            returns[rel][m[2]].add(m[1].split("::")[-1])
    for s in elf.syms:
        if s["mangled"].startswith("_ZTV") and not console_key(s["mangled"]):
            cls = s["dem"].removeprefix("vtable for ").split("::")[-1]
            tables[cls].append(s)
    result, methods_cache, field_cache = {}, {}, None
    parents = type_parents(elf, primary_only=True)

    def table_methods(cls):
        if cls in methods_cache:
            return methods_cache[cls]
        candidates = [cls] if len(tables[cls]) == 1 else [] if tables[cls] else [
            c for c in tables if len(tables[c]) == 1 and receiver_type_agrees(c, cls, parents)]
        variants = []
        for c in candidates:
            table = tables[c][0]
            methods = collections.defaultdict(set)
            for off in range(0, table["size"] - 8, 4):
                fs = [s for s in elf.sym_at(elf.u32(table["addr"] + 8 + off)) if
                      "F" in s["flags"] and s["sec"] != "*UND*"]
                if not fs:
                    break
                for f in fs:
                    methods[srv.bl.parse_demangled(f["dem"])["comps"][-1]].add(off)
            variants.append(methods)
        methods = {n: offsets for n, offsets in variants[0].items() if all(
            v.get(n) == offsets for v in variants)} if variants else {}
        methods_cache[cls] = methods
        return methods

    def receiver_types(expr, rel):
        cast = re.search(r"static_cast\s*<\s*([\w:]+)\s*\*", expr)
        singleton = re.search(r"\b(\w+)::(?:m_instance|instance)\b", expr)
        getter = re.match(r"\s*([\w:]+)\s*\(", expr)
        if cast:
            return {cast[1].split("::")[-1]}
        if singleton:
            return {singleton[1]}
        if getter:
            return returns[rel].get(getter[1], set())
        variable = re.fullmatch(r"\s*(?:::)?(?:\w+::)*(\w+)\s*", expr)
        return globals_.get(variable[1], set()) if variable else set()

    def field_offset(cls, member):
        nonlocal field_cache
        if field_cache is None:
            field_cache = collections.defaultdict(set)
            for rel in paths:
                with open(os.path.join(repo, rel), errors="replace") as f:
                    raw = f.read()
                # A layout comment is used only inside the exact class body.
                if not re.search(r"/\*\s*\+?(?:0x[0-9a-fA-F]+|\d+)\s*\*/", raw):
                    continue
                code, _ = srv.bl.blank_code(raw)
                for m in re.finditer(r"\b(?:class|struct)\s+(\w+)\b[^;{]*\{", code):
                    if m[1] not in tables:
                        continue
                    end = srv.bl.find_matching(code, m.end() - 1, "{", "}")
                    for fm in re.finditer(r"/\*\s*\+?(0x[0-9a-fA-F]+|\d+)\s*\*/\s*[\w:<>* ]+?\s+(\w+)\s*(?:;|\[)", raw[m.end():end]):
                        field_cache[(m[1], fm[2])].add(int(fm[1], 0))
        return field_cache.get((cls, member), set())
    for site in sites:
        args, macro = site["args"], site["macro"]
        adapter = ""
        if macro in ("BF2_CONSOLE_PROPERTY", "BF2_CONSOLE_PROPERTY_RANGED", "BF2_CONSOLE_FIELD", "HUD_PROPERTY"):
            expr = args[2]
        elif macro.startswith("BF2_CONSOLE_METHOD"):
            target = args[1]
            adapter = target.split("::")[-1] + "()" if "->" not in target else ""
            expr = target.rsplit("->", 1)[0] if "->" in target else ""
            if not expr:
                adapters = bodies.get(site["file"], {}).get(target.split("::")[-1], [])
                receivers = {m[1].strip() for body in adapters for m in
                             re.finditer(r"((?:::)?[\w:]+(?:\([^;{}]*?\))?)\s*->\s*\w+\s*\(", body)}
                if len(receivers) == 1:
                    expr = next(iter(receivers))
        elif macro.startswith("BF2_CONSOLE_PROPERTY_FN"):
            expr = args[2]
        else:
            continue
        # A cast inside a value-returning adapter need not expose a pointer
        # return type. Its literal query still constrains the receiver CID.
        site["receiver_query_types"] = receiver_queries(expr + " " + adapter, bodies.get(site["file"], {}))
        types = receiver_types(expr, site["file"])
        if macro.startswith("BF2_CONSOLE_PROPERTY_FN"):
            operation_text = list(args[3:5])
            for n in target_names(site):
                operation_text.extend(bodies.get(site["file"], {}).get(n, []))
            operation_types = [receiver_types(m[1], site["file"]) for text in operation_text for m in
                               re.finditer(r"((?:::)?[\w:]+(?:\([^;{}]*?\))?)\s*->\s*\w+", text)]
            known = set().union(*operation_types) if operation_types else set()
            if len(known) == 1 and all(operation_types):
                types = known
        if len(types) != 1:
            continue
        cls = next(iter(types))
        site["receiver_type"] = cls
        getter = re.fullmatch(r"\s*([\w:]+)\s*\(\s*\)\s*", expr)
        if getter:
            site["receiver_citations"] = return_citations[(site["file"], getter[1])]
        methods = table_methods(cls)
        names = target_names(site)
        if macro.startswith("BF2_CONSOLE_METHOD"):
            names |= {m[1] for body in bodies.get(site["file"], {}).get(args[1].split("::")[-1], [])
                      for m in re.finditer(r"->\s*(\w+)\s*\(", body)}
            names -= bodies.get(site["file"], {}).keys()
        field_names = {args[3]} if macro == "BF2_CONSOLE_FIELD" else set()
        if macro.startswith("BF2_CONSOLE_PROPERTY_FN"):
            expressions = list(args[3:5])
            for name in sorted(names):
                expressions.extend(bodies.get(site["file"], {}).get(name, []))
            text = " ".join(expressions)
            calls = set(re.findall(r"(?:->|\.)\s*(\w+)\s*\(", text))
            names = calls - returns[site["file"]].keys()
            field_names = set(re.findall(r"(?:->|\.)\s*(\w+)\s*(?!\s*\()\b", text))
            field_names -= calls
        if macro == "BF2_CONSOLE_FIELD":
            offsets = field_offset(cls, args[3])
            if len(offsets) == 1:
                result[(site["file"], site["line"])] = (cls, {}, offsets)
        elif names and all(n in methods for n in names):
            result[(site["file"], site["line"])] = (cls, {n: methods[n] for n in names}, set())
        elif len(field_names) == 1:
            offsets = field_offset(cls, next(iter(field_names)))
            if len(offsets) == 1:
                result[(site["file"], site["line"])] = (cls, {}, offsets)
    return result


def type_parents(elf, primary_only=False):
    """Original RTTI bases, optionally only nonvirtual bases at offset zero."""
    tis = {s["addr"]: s for s in elf.syms if s["mangled"].startswith("_ZTI") and s["size"] >= 8}
    parents = collections.defaultdict(set)
    for addr, s in tis.items():
        cls = s["dem"].removeprefix("typeinfo for ").split("::")[-1]
        kind = elf.word_symbol(addr) or ""
        if not re.search(r"__(?:si|vmi)_class_type_info", kind) and hasattr(elf, "u32") and hasattr(elf, "sym_at"):
            # A non-PIC executable can store the linked RTTI vtable's address
            # point directly, without a relocation at the typeinfo word.
            pointer = elf.u32(addr)
            if pointer is not None:
                kinds = {v["mangled"] for v in elf.sym_at(pointer - 8) if v["mangled"].startswith("_ZTV")}
                if len(kinds) == 1:
                    kind = next(iter(kinds))
        offsets = [8] if "__si_class_type_info" in kind else (
            [16 + 8 * n for n in range(elf.u32(addr + 12) or 0)] if "__vmi_class_type_info" in kind else [])
        for off in offsets:
            if primary_only and "__vmi_class_type_info" in kind:
                flags = elf.u32(addr + off + 4)
                if flags is None or flags & 1 or flags >> 8:
                    continue
            base = tis.get(elf.u32(addr + off))
            if base:
                parents[cls].add(base["dem"].removeprefix("typeinfo for ").split("::")[-1])
    return parents


def receiver_type_agrees(receiver, owner, parents):
    pending, seen = [receiver], set()
    while pending:
        cls = pending.pop()
        if cls == owner:
            return True
        if cls not in seen:
            seen.add(cls)
            pending.extend(parents.get(cls, []))
    return False


def executor_calls(insns, demangled):
    """Operation-call candidates, excluding STL/runtime argument plumbing."""
    names = [i.tsym.replace("@plt", "") for i in insns if i.tsym and "+0x" not in i.tsym and
             i.mn.startswith(("call", "jmp")) and not gc.PLUMBING_RE.match(i.tsym)]
    return [demangled[n] for n in names]


def match_consoles(rows, files, paths, binary, cache, parser=None):
    elf, funcs = load_binary(binary, cache)
    callees = {i.tsym.replace("@plt", "") for insns in funcs.values() for i in insns
               if i.tsym and "+0x" not in i.tsym and i.mn.startswith(("call", "jmp"))}
    demangled = dict(zip(sorted(callees), gc.demangle(sorted(callees))))
    regs = registrations(elf, funcs, files, rows)
    sites = source_bindings(paths, srv.REPO)
    from bf2_console_links import ownership
    list_ownership = ownership(elf, funcs, regs, paths, parser, srv.REPO) if elf is not None and parser else {}
    handwritten = collections.defaultdict(set)
    for rel in paths:
        with open(os.path.join(srv.REPO, rel), errors="replace") as f:
            raw = f.read()
        if "m_functionName" not in raw:
            continue
        code, _ = srv.bl.blank_code(raw)
        def remember(name, location):
            defaults = list(re.finditer(r'BF2_CONSOLE_OBJECT\s*\(\s*"([^"\n]+)"', raw[:location]))
            if defaults:
                handwritten[(defaults[-1][1].lower(), name.lower())].add(rel)
        for m in re.finditer(r'\bm_functionName\s*=\s*"[^"\n]*"', code):
            name = re.search(r'"([^"\n]*)"', raw[m.start():m.end()])
            if name:
                remember(name[1], m.start())
        for m in re.finditer(r'\b\w*(?:Binding|Console)\w*\s*\(\s*"[^"\n]*"', code):
            name = re.search(r'"([^"\n]*)"', raw[m.start():m.end()])
            if name:
                remember(name[1], m.start())
    virtual = virtual_targets(elf, sites, srv.REPO, paths, parser=parser) if elf is not None else {}
    parents = type_parents(elf) if elf is not None else {}
    cid_at, cid_values = {}, collections.defaultdict(set)
    original_types = set()
    if elf is not None:
        for s in elf.syms:
            if s["mangled"].startswith("_ZTI"):
                original_types.add(s["dem"].removeprefix("typeinfo for ").split("::")[-1])
            name = s["dem"].split("::")[-1]
            if name.startswith("CID_") and s["size"] == 4:
                cid_at[s["addr"]] = name[4:]
                cid_values[elf.u32(s["addr"])].add(name[4:])
    method_owners = collections.defaultdict(set)
    if elf is not None:
        classes = {s["dem"].removeprefix("typeinfo for ").split("::")[-1]
                   for s in elf.syms if s["mangled"].startswith("_ZTI")}
        for r in rows:
            if console_key(r["mangled"]):
                continue
            comps = r["info"]["comps"]
            if len(comps) > 1 and comps[-2] in classes:
                method_owners[comps[-1]].add(comps[-2])
    local_calls = collections.defaultdict(set)
    if parser:
        for rel in sorted({s["file"] for s in sites}):
            for d in parser(rel)[0]:
                # Follow a written adapter only to its actual target call. A
                # receiver lookup alone cannot establish the bound operation.
                code, _ = srv.bl.blank_code(d["body"])
                calls = set()
                for call in re.finditer(r"(?:->|\.|::)\s*(\w+)\s*\(", code):
                    close = srv.bl.find_matching(code, call.end() - 1, "(", ")")
                    if not code[close + 1:].lstrip().startswith(("->", ".")):
                        calls.add(call[1])
                calls -= {n for n in calls if n.startswith("getActive") or n in
                          ("queryInterface", "abort", "fprintf", "fflush", "getInstance", "instance",
                           "consoleReadAccess", "consoleWriteAccess", "engine", "getLocalHumanPlayer",
                           "getPlayerManager", "getGameLogic", "getGameServer", "getPlayerFromId")}
                local_calls[(rel, d["comps"][-1])].update(calls)

    targets_at = {}
    for site in sites:
        names = target_names(site)
        targets_at[(site["file"], site["line"])] = names | {
            c for n in names for c in local_calls.get((site["file"], n), [])}

    def targets(site):
        return targets_at[(site["file"], site["line"])]

    call_infos = {}

    def call_components(call):
        if call not in call_infos:
            call_infos[call] = srv.bl.parse_demangled(call)["comps"]
        return call_infos[call]
    groups = collections.defaultdict(list)
    for row in rows:
        key = console_key(row["mangled"])
        if key:
            # A handwritten class can retain an old ConsoleClassN spelling.
            # That line-derived name alone is never registration evidence.
            if row["status"] == "done":
                row.update(status="todo", file="", inferred=1, evidence="")
            groups[key].append(row)
    matched_sites = set()
    named_sites = set()
    report = []
    for key, members in sorted(groups.items()):
        reg = regs.get(key)
        entry = dict(key=key, name=reg["name"] if reg else "(registration unresolved)",
                     tu=(files[reg["tu"]] + (" (FILE %d)" % reg["tu"] if files.count(files[reg["tu"]]) > 1 else "")) if reg else "", rows=len(members),
                     evidence="", file="", reason="registration unresolved")
        if reg:
            entry.update(prefix=reg.get("prefix", ""), init=reg["init"], instance=reg["instance"],
                         vtable=reg["vtable"], list_link=reg.get("list_link", ""),
                         declaration=reg.get("declaration"), defaults=reg.get("defaults"))
            for row in members:
                row.update(tu=reg["tu"], tuname=files[reg["tu"]], cands=[reg["tu"]])
        shape = binary_shape(reg, members, funcs) if reg else {}
        entry["binary_shape"] = shape_text(shape)
        entry["shape"] = shape
        entry["target_proved"] = False
        # Namespace path and original initializer's FILE identity must agree.
        path = re.search(r"_GLOBAL__N_(.*?\.cpp)", key[0])
        original = path[1].replace("_", "/") if path else ""
        # Original findInMultiMap 0x083bf1e0 calls lower_bound 0x083bf8b0;
        # its comparator calls strcasecmp at 0x083bf8fd. Case is not identity.
        all_candidates = [s for s in sites if reg and s["name"].lower() == reg["name"].lower() and
                          anonymous_tu.allows(key[0], s["file"], paths) and
                          (not reg.get("prefix") or not s.get("prefix") or
                           reg["prefix"].lower() == s["prefix"].lower())]
        # Mutually exclusive image arms are distinct invocations. Prefer the
        # dedicated arm only when the same name also has a client-only arm.
        if any(s.get("dedicated") is True for s in all_candidates):
            all_candidates = [s for s in all_candidates if s.get("dedicated") is not False]
        # File names cannot hide a second, shape-compatible split-file binding.
        # Decide ownership after shape and target evidence, in the second pass.
        candidates = all_candidates
        if len(candidates) == 1:
            site = candidates[0]
            entry.update(source_line=site["line"], macro=site["macro"], candidate_file=site["file"],
                         source_shape=shape_text(site.get("shape", {})))
        eligible = [s for s in candidates if not shape_disagreement(shape, s, members)]
        if candidates and not eligible:
            marked = all(s.get("difference_marker") for s in candidates)
            entry["reason"] = ("marked difference: " if marked else "shape contradiction: ") + " | ".join(
                "%s:%d %s%s" % (s["file"], s["line"], shape_disagreement(shape, s, members),
                                 "; marker " + s["difference_marker"] if s.get("difference_marker") else "") for s in candidates)
        candidates = eligible
        entry["candidates"] = len(candidates)
        if reg:
            if not entry["reason"].startswith(("shape contradiction", "marked difference")):
                entry["reason"] = "no invocation" if not candidates else "target unresolved"
            if not all_candidates and (reg.get("prefix", "").lower(), reg["name"].lower()) in handwritten:
                entry["reason"] = "handwritten binding candidate"
            for site in all_candidates:
                named_sites.add((site["file"], site["line"]))
        executor = next((r for r in members if "::executeObjectMethod(" in r["symbol"]), None)
        calls = []
        if executor:
            calls = executor_calls(funcs.get(executor["addr"], []), demangled)
        slots, fields = receiver_accesses(funcs.get(executor["addr"], [])) if executor else (set(), set())
        binary_calls = []
        if executor:
            for insn in funcs.get(executor["addr"], []):
                if not insn.mn.startswith("call"):
                    continue
                if insn.target is None:
                    binary_calls.append("[UNRESOLVED] " + insn.text)
                elif insn.tsym and not gc.PLUMBING_RE.match(insn.tsym):
                    name = insn.tsym.replace("@plt", "")
                    binary_calls.append(demangled.get(name, name))
        entry.update(executor=executor["addr"] if executor else None,
                     binary_calls="; ".join(sorted(set(binary_calls))),
                     receiver_slots="/".join("+0x%x" % n for n in sorted(slots)),
                     receiver_fields="/".join("+0x%x" % n for n in sorted(fields)))
        cid_types = set()
        if executor:
            for insn in funcs.get(executor["addr"], []):
                for op in insn.ops:
                    if re.fullmatch(r"0x[0-9a-f]+", op) and int(op, 16) in cid_at:
                        cid_types.add(cid_at[int(op, 16)])
                    elif re.fullmatch(r"\$0x[0-9a-f]+", op):
                        value = int(op[1:], 16)
                        if value >= 65536 and len(cid_values.get(value, set())) == 1:
                            cid_types.update(cid_values[value])

        def cid_agrees(site):
            cls = site.get("receiver_type")
            # A secondary interface can hide the concrete template's type, but
            # an explicit CID in its receiver getter still constrains selection.
            queries = site.get("receiver_query_types", set())
            if queries and cid_types and not queries <= cid_types:
                return False
            # Runtime objects can test their template's CID; that CID does not
            # describe the runtime receiver. A receiver without its own CID is
            # comparable only when original RTTI proves IObjectTemplate ancestry.
            comparable = cls in cid_at.values() or cls in original_types and receiver_type_agrees(cls, "IObjectTemplate", parents)
            return not (cls and comparable and cid_types and not any(
                cls == cid for cid in cid_types))

        compatible = [s for s in candidates if cid_agrees(s)]
        if candidates and not compatible:
            entry["reason"] = "receiver CID contradiction: binary=%s; source=%s" % (
                "/".join(sorted(cid_types)), " | ".join("%s:%d %s" % (
                    s["file"], s["line"], s.get("receiver_type") or "unknown") for s in candidates))
        candidates = compatible
        helper_proved = [s for s in candidates if executor and any(
            i.mn.startswith("call") and i.target in s.get("receiver_citations", set())
            for i in funcs.get(executor["addr"], []))]
        if helper_proved:
            candidates = helper_proved

        def virtual_agrees(site):
            v = virtual.get((site["file"], site["line"]))
            # An overloaded method name can occupy several slots. Without
            # overload type evidence, one of those slots is not an exact target
            # identity; unique name/shape/list ownership remains available.
            return cid_agrees(site) and v and (bool(v[1]) and all(len(offsets) == 1 and offsets <= slots for offsets in v[1].values()) or
                          bool(v[2]) and v[2] <= fields)

        def direct_agrees(site):
            if not cid_agrees(site):
                return []
            accepted = []
            for call in calls:
                comps = call_components(call)
                if any(c.startswith("getActive") for c in comps):
                    continue  # activity/receiver selection never proves the operation
                if not comps or comps[-1] not in targets(site):
                    continue
                owners = method_owners.get(comps[-1], set())
                owner = comps[-2] if len(comps) > 1 else ""
                receiver = site.get("receiver_type")
                if owner in owners:
                    if receiver:
                        if not receiver_type_agrees(receiver, owner, parents):
                            continue
                    elif len(owners) > 1:
                        # Repeated member names do not identify an unknown receiver.
                        continue
                accepted.append(call)
            return accepted

        proven = [s for s in candidates if not shape_disagreement(shape, s, members) and
                  (direct_agrees(s) or virtual_agrees(s))]
        if proven:
            candidates = proven
        if len(candidates) == 1:
            site = candidates[0]
            entry.update(source_line=site["line"], macro=site["macro"], candidate_file=site["file"])
            entry["source_shape"] = shape_text(site.get("shape", {}))
            direct = direct_agrees(site)
            if direct or virtual_agrees(site):
                if direct:
                    proof = ", ".join(sorted(set(direct)))
                else:
                    cls, methods, offsets = virtual[(site["file"], site["line"])]
                    proof = ("field %s %s" % (cls, ", ".join("+0x%x" % n for n in sorted(offsets)))
                             if offsets else "virtual %s %s" % (cls, ", ".join(
                                 "%s@%s" % (n, "/".join("+0x%x" % o for o in sorted(oset)))
                                 for n, oset in sorted(methods.items()))))
                entry.update(evidence="console-binding", file=site["file"], reason="",
                             target=proof, target_proved=True)
                matched_sites.add((site["file"], site["line"]))
                for row in members:
                    fn = row["info"]["comps"][-1]
                    fn = "~ConsoleClass" if fn.startswith("~ConsoleClass") else fn
                    fn = "ConsoleClass" if re.fullmatch(r"ConsoleClass\d+", fn) else fn
                    if fn in site["members"] and row["status"] == "todo":
                        row.update(status="done", file=site["file"], inferred=0,
                                   evidence="console-binding")
        report.append(entry)
        entry["cid_types"] = cid_types
        entry["eligible"] = candidates
    # A current split file's object-name block may represent one original TU.
    # Establish that identity from independently target-proved bindings, never
    # from line numbers or order. One file can combine several original modules.
    source_tus = collections.defaultdict(set)
    tu_proofs = collections.defaultdict(set)
    def block(site):
        return (site["file"], ("block", site.get("prefix_block", site.get("prefix", "").lower())))

    sites_at = {(s["file"], s["line"]): s for s in sites}
    for row in rows:
        if (not row.get("weak", True) and row.get("tu") is not None and
                row.get("file") and not row.get("inferred", 1) and
                (row.get("fileno") == row["tu"] or row.get("cands") == [row["tu"]]) and
                not console_key(row.get("mangled", "")) and
                row.get("why", "").startswith(("address ", "name "))):
            source_tus[(row["file"], None)].add(row["tu"])
            tu_proofs[(row["file"], None)].add("source-body 0x%08x" % row["addr"])
    for entry in report:
        if entry["target_proved"]:
            identity = block(sites_at[(entry["file"], entry["source_line"])])
            source_tus[identity].add(regs[entry["key"]]["tu"])
            source_tus[(entry["file"], None)].add(regs[entry["key"]]["tu"])
            tu_proofs[identity].add("target-binding")
        elif entry.get("executor") is not None:
            cited = [s for s in entry["eligible"] if entry["executor"] in s.get("citations", set()) and
                     s.get("prefix") and s["prefix"].lower() == entry.get("prefix", "").lower()]
            if len(cited) == 1:
                s = cited[0]
                source_tus[block(s)].add(regs[entry["key"]]["tu"])
                tu_proofs[block(s)].add("executor-citation 0x%08x" % entry["executor"])
    for entry in report:
        if entry["evidence"] or entry["key"] not in regs:
            continue
        reg = regs[entry["key"]]
        path = re.search(r"_GLOBAL__N_(.*?\.cpp)", entry["key"][0])
        original = path[1].replace("_", "/") if path else ""
        candidates = [s for s in entry["eligible"] if
                      reg.get("prefix") and s.get("prefix") and
                      (s["file"].endswith("/" + original) or
                       os.path.basename(s["file"]) == files[reg["tu"]] or
                       (entry.get("executor") in s.get("citations", set())) or
                       source_tus[block(s)] == {reg["tu"]} or
                       source_tus[(s["file"], None)] == {reg["tu"]} or
                       s.get("list_tag") in list_ownership.get(entry["key"], {})) and
                      all(k in s.get("shape", {}) and k in entry["shape"] for k in
                          ("kind", "min", "max", "dynamic", "returns", "active", "range")) and
                      all(k in s["shape"] for k in entry["shape"])]
        entry["owned_candidates"] = candidates
        if len(candidates) != 1:
            if entry["eligible"]:
                details = []
                for s in entry["eligible"]:
                    missing = sorted(set(entry["shape"]) - set(s.get("shape", {})))
                    tus = source_tus[block(s)] or source_tus[(s["file"], None)]
                    details.append("%s:%d prefix=%s; receiver=%s; missing shape=%s; proven FILEs=%s" % (
                        s["file"], s["line"], s.get("prefix") or "unknown", s.get("receiver_type") or "unknown",
                        "/".join(missing) or "none",
                        "/".join(str(t) for t in sorted(tus)) or "none"))
                entry["reason"] = ("ambiguous invocations: " if len(candidates) > 1 else
                                   "insufficient TU/prefix/shape evidence: ") + " | ".join(details)
                if not candidates and reg.get("list_link"):
                    entry["reason"] = "registration list mismatch: binary " + reg["list_link"] + "; source " + " | ".join(
                            "%s:%d tag=%s registered by %s" % (s["file"], s["line"], s.get("list_tag") or "unknown",
                                "/".join("%s::init %s:%d" % (m[0], m[1], m[2]) for m in sorted(
                                    reg.get("source_lists", {}).get(s.get("list_tag"), set()))) or "unknown")
                            for s in entry["eligible"])
            continue
        site = candidates[0]
        proof = ("original-file" if site["file"].endswith("/" + original) or
                 os.path.basename(site["file"]) == files[reg["tu"]] else
                 "executor-citation 0x%08x" % entry["executor"] if entry.get("executor") in site.get("citations", set()) else
                 ", ".join(sorted(tu_proofs[block(site)]))
                 if source_tus[block(site)] == {reg["tu"]} else
                 ", ".join(sorted(tu_proofs[(site["file"], None)]))
                 if source_tus[(site["file"], None)] == {reg["tu"]} else
                 list_ownership[entry["key"]][site["list_tag"]])
        rule = "console-list" if proof.startswith("list ") else "console-name"
        entry.update(evidence=rule, file=site["file"], reason="",
                     tu_evidence=proof,
                     source_line=site["line"], macro=site["macro"], source_shape=shape_text(site["shape"]))
        matched_sites.add((site["file"], site["line"]))
        for row in groups[entry["key"]]:
            if row["status"] == "todo":
                row.update(status="done", file=site["file"], inferred=0, evidence=rule)
    resolve_duplicates(report, groups, regs, sites_at, funcs, elf, matched_sites)
    for entry in report:
        location = (entry["file"] or entry.get("candidate_file"), entry.get("source_line"))
        if location in sites_at:
            site = sites_at[location]
            entry.update(list_tag=site.get("list_tag"), source_declaration=site.get("declaration_line"),
                         source_citations=site.get("citations", set()),
                         receiver_citations=site.get("receiver_citations", set()))
    from console_defaults import compare
    counts, errors = compare(report, sites, getattr(elf, "console_defaults_trace", {}), srv.REPO)
    return dict(classes=report, sites=sites, matched_sites=matched_sites,
                named_sites=named_sites, registrations=len(regs), elf=elf,
                defaults_counts=counts, defaults_errors=errors)


def executor_identity(insns, elf):
    """Instruction identity modulo local labels and named per-class statics.

    Every opcode/operand is retained. Internal branch targets use instruction
    indices. Absolute references must resolve to exact symbols; only generated
    ConsoleClass digits inside those symbols are replaced. Unnamed addresses
    remain literal, so differing unknown references prevent equivalence.
    """
    labels = {i.addr: n for n, i in enumerate(insns)}
    result = []
    for i in insns:
        def address(m):
            a = int(m[0], 16)
            if i.mn.startswith("j") and a in labels:
                return "label:%d" % labels[a]
            names = sorted(s["mangled"] for s in elf.sym_at(a)) if elf else []
            return re.sub(r"ConsoleClass\d+", "ConsoleClassN", names[0]) if names else m[0]
        operands = [re.sub(r"0x[0-9a-f]+", address, op.split(" <", 1)[0]) for op in i.ops]
        result.append((i.mn, tuple(operands)))
    return tuple(result)


def resolve_duplicates(report, groups, regs, sites_at, funcs, elf, matched_sites):
    """Resolve duplicate names only within independently identified declarations.

    Original SetConsoleClassDefaults calls delimit declaration blocks. Already
    tied bindings identify the corresponding current block. Class numbers give
    relative position only inside that block, never current line equality.
    Reordered blocks abstain. Identical source invocations with identical complete
    executor instruction identities and metadata count with multiplicity; their
    correspondence is explicitly reported as interchangeable.
    """
    def source_block(s):
        return s["file"], s.get("prefix_block")

    block_ids = collections.defaultdict(set)
    anchors = collections.defaultdict(list)
    occupied = {(e["file"], e["source_line"]) for e in report if e["evidence"]}
    for e in report:
        reg = regs.get(e["key"], {})
        if e["evidence"] and reg.get("declaration") is not None:
            s = sites_at[(e["file"], e["source_line"])]
            identity = (e["key"][0], reg["declaration"])
            block_ids[source_block(s)].add(identity)
            anchors[(source_block(s), identity)].append((e["key"][1], s["line"]))

    def finish(e, site, rule, proof):
        e.update(evidence=rule, file=site["file"], source_line=site["line"], macro=site["macro"],
                 source_shape=shape_text(site["shape"]), reason="", tu_evidence=proof)
        matched_sites.add((site["file"], site["line"]))
        occupied.add((site["file"], site["line"]))
        for row in groups[e["key"]]:
            if row["status"] == "todo":
                row.update(status="done", file=site["file"], inferred=0, evidence=rule)

    for e in report:
        reg = regs.get(e["key"], {})
        if e["evidence"] or reg.get("declaration") is None:
            continue
        identity = (e["key"][0], reg["declaration"])
        candidates = e.get("owned_candidates", [])
        filtered = []
        for s in candidates:
            if (s["file"], s["line"]) in occupied:
                continue
            ids = block_ids[source_block(s)]
            if len(ids) != 1 or identity not in ids:
                continue
            bounds = sorted(anchors[(source_block(s), identity)])
            if len(bounds) < 2 or any(a[1] >= b[1] for a, b in zip(bounds, bounds[1:])):
                continue
            if all((n < e["key"][1]) == (line < s["line"]) for n, line in bounds):
                filtered.append(s)
        if len(filtered) == 1:
            finish(e, filtered[0], "console-order", "declaration 0x%08x; relative class position among tied bindings" % reg["declaration"])

    repeated = collections.defaultdict(list)
    for e in report:
        if not e["evidence"] and e.get("owned_candidates"):
            repeated[(e["key"][0], e["name"].lower(), e.get("prefix", "").lower())].append(e)
    for entries in repeated.values():
        locations = {tuple((s["file"], s["line"]) for s in e["owned_candidates"]) for e in entries}
        if len(entries) < 2 or len(locations) != 1:
            continue
        locations = next(iter(locations))
        if len(locations) != len(entries):
            continue
        source = [sites_at[p] for p in locations]
        def tokens(arg):
            _, comments = srv.bl.blank_code(arg)
            for start, end in reversed(comments):
                arg = arg[:start] + " " + arg[end:]
            return tuple(re.findall(r'''"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|\w+|[^\s]''', arg))
        if len({(s["macro"], tuple(tokens(arg) for arg in s["args"]), source_block(s)) for s in source}) != 1:
            continue
        if len({shape_text(e["shape"]) for e in entries}) != 1:
            continue
        if not all(e.get("executor") in funcs for e in entries):
            continue
        identities = {executor_identity(funcs[e["executor"]], elf) for e in entries}
        if len(identities) != 1:
            continue
        for e, s in zip(sorted(entries, key=lambda e: e["key"]), sorted(source, key=lambda s: (s["file"], s["line"]))):
            finish(e, s, "console-identical", "identical registrations and invocations; multiplicity %d; interchangeable source lines %s" %
                   (len(entries), "/".join(str(s["line"]) for s in source)))


def class_definitions(raw):
    """Qualified definitions, retaining namespaces (unlike the legacy class list)."""
    code, _ = srv.bl.blank_code(raw)
    result = []

    def walk(lo, hi, scope):
        boundary, i = lo, lo
        while i < hi:
            if code[i] == ";":
                boundary = i + 1
            elif code[i] == "{":
                head = code[boundary:i]
                # Do not feed large data initializers to the function-head regex.
                kind, name = (srv.bl.parse_head(head) if len(head) < 10000 and
                              re.search(r"\b(namespace|class|struct|extern)\b", head)
                              else (None, None))
                end = srv.bl.find_matching(code, i, "{", "}")
                if kind in ("namespace", "class"):
                    chain = scope + [name]
                    if kind == "class":
                        result.append(("::".join(chain), code[i + 1:end]))
                    walk(i + 1, end, chain)
                elif kind == "transparent":
                    walk(i + 1, end, scope)
                i, boundary = end, end + 1
            i += 1
    walk(0, len(code), [])
    return result


def mark_generated(rows, paths, repo):
    """Mark static helpers and undeclared special members of unique source classes.

    Anonymous classes may use the exact embedded-TU path and identical class
    suffix documented by bf2_open.anonymous_source. A declaration or possible
    constructor/assignment macro still prevents implicit-member classification.
    """
    from bf2_open import anonymous_source
    classes = collections.defaultdict(list)
    required = {r["info"]["comps"][-2] for r in rows if r["status"] == "todo" and
                len(r["info"]["comps"]) > 1 and r["info"]["comps"][-1] in
                (r["info"]["comps"][-2], "~" + r["info"]["comps"][-2], "operator=")}
    wanted = re.compile(r"\b(?:class|struct)\s+(?:[A-Z_][A-Z_0-9]*\s+)?(?:" +
                        "|".join(re.escape(n) for n in sorted(required)) + r")\b") if required else None
    for rel in paths:
        if wanted is None:
            break
        with open(os.path.join(repo, rel), errors="replace") as f:
            raw = f.read()
        if not wanted.search(raw):
            continue
        for qual, body in class_definitions(raw):
            classes[qual].append((rel, body))
    for row in rows:
        if row["status"] != "todo":
            continue
        name = row["info"]["qual"]
        if (re.fullmatch(r"(?:__static_initialization_and_destruction_\d+|__tcf_\d+)", name) or
                row.get("mangled", "").startswith(("_GLOBAL__I_", "_GLOBAL__D_"))):
            row.update(status="generated", evidence="static-helper")
            continue
        comps = row["info"]["comps"]
        if len(comps) < 2:
            continue
        cls, member = comps[-2:]
        if member not in (cls, "~" + cls, "operator="):
            continue
        qual = "::".join(comps[:-1]).replace("(anonymous namespace)", "{anon}")
        definitions = classes.get(qual, [])
        path = anonymous_source(row.get("mangled", ""), paths) if "{anon}" in qual else None
        mapped = False
        if not definitions and path:
            suffix = qual.split("{anon}::", 1)[-1]
            definitions = [(rel, body) for name, ds in classes.items() if "{anon}::" in name and
                           name.split("{anon}::", 1)[-1] == suffix for rel, body in ds if rel == path]
            mapped = bool(definitions)
        # No unqualified fallback: same class names exist in unrelated namespaces.
        if len(definitions) != 1:
            continue
        rel, body = definitions[0]
        pattern = r"(?<![\w~])" + re.escape(member) + r"\s*\("
        if re.search(pattern, body):
            continue
        # Constructors and assignment can be hidden in source macros. Abstain.
        if re.search(r"\b[A-Z][A-Z_0-9]+\s*\(", body):
            continue
        row.update(status="generated", file=rel, inferred=0,
                   evidence="implicit-member-tu" if mapped else "implicit-member")
