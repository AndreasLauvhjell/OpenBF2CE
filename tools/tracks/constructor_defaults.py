#!/usr/bin/env python3
"""Generate the original server template-constructor comparison table.

[CHOSEN, not recovered] audit bookkeeping. Maps documented offsets and validated
i386 declaration layouts; reads literal, enum and selected aggregate source
initializers. Computed values, unexpanded callees, indexed stores and conditional
writes stay open. Native STL offsets never replace original x86 offsets.
"""

import argparse
import ast
import collections
import csv
import functools
import hashlib
import io
import json
from pathlib import Path
import re
import struct
import sys

from constructor_stores import Image, constructor, extract
from constructor_ranges import ELF_SHA256
import constructor_layouts

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/ai-reconstruct"))
import build_ledger as source

FIELDS = ("class", "constructor", "member", "offset", "width", "store", "kind", "image_value",
          "source_value", "outcome", "reason", "source", "conditional", "loop")
STORE_KINDS = ("store", "member store", "factory store", "setter store")

# Explicit declarations whose interior/callee consumers still need inspection.
# Generic field names in other records do not establish an opaque boundary.
OPAQUE_MEMBERS = {
    ("dice::hfe::world::VehicleHudInfo", "unknownBool"),
    ("dice::hfe::world::WeaponHudInfo", "unknownBool0"),
    ("dice::hfe::world::WeaponHudInfo", "unknownBool1"),
    ("dice::hfe::world::QuadTreeCuller", "m_queryPlanes"),
    ("dice::hfe::world::BinTreeCuller", "m_queryFrustum"),
}


def priority(name):
    groups = (r"Engine|Floating|LandingGear", r"Spring|Wheel", r"Wing|Rotor",
              r"Fire|Ammo|Recoil|Deviation|Zoom|TargetComp", r"Projectile|CollisionComp|Detonation|FollowComp|Penetrate|Ricochet",
              r"Soldier|Animation|RagDoll", r"Armor|Armour", r"PlayerControl|Camera",
              r"Effect|Particle|Emitter|Decal", r"Sound", r"Hud")
    return next((n for n, p in enumerate(groups) if re.search(p, name)), len(groups)), name


def classes(image):
    result = collections.defaultdict(list)
    for s in image.symbols:
        if s["function"] and s["name"].startswith("_ZN") and re.search(r"Template(?:Base)?C[12]E", s["name"]):
            scope = s["demangled"].split("(", 1)[0].rsplit("::", 1)[0]
            result[scope].append(s)
    chosen = {c: sorted(ss, key=lambda s: ("C2E" not in s["name"], s["address"]))[0]
              for c, ss in result.items()}
    vtables = {s["demangled"].removeprefix("vtable for ") for s in image.symbols
               if s["name"].startswith("_ZTV") and s["name"].endswith("TemplateE")}
    factories = collections.defaultdict(dict)
    for s in image.symbols:
        if (s["function"] and "12ClassFactoryI" in s["name"] and "E6createE" in s["name"]):
            # The mangled name establishes the factory operation; the normalized
            # display supplies its source-level type for the header lookup.
            match = re.search(r"ClassFactory<(.+)>::create\(", s["demangled"])
            if match:
                factories[match[1]][s["address"]] = s
    for cls in vtables - chosen.keys():
        candidates = factories[cls]
        if len(candidates) == 1:
            chosen[cls] = dict(next(iter(candidates.values())), factory=True)
    return chosen


def world_constructor_name(name):
    """Find a constructor token after complete length-prefixed scope names.

    Old GCC anonymous-namespace identifiers can embed another mangled name;
    a C1/C2 substring inside such an identifier is not a constructor token.
    """
    prefix = "_ZN4dice3hfe5world"
    if not name.startswith(prefix):
        return None
    pos = len(prefix)
    while True:
        length = re.match(r"\d+", name[pos:])
        if not length:
            return name[pos:] if re.match(r"C[12]E", name[pos:]) else None
        start = pos + len(length[0])
        part = name[start:start + int(length[0])]
        if "Template" in part:
            return None
        pos = start + int(length[0])


def instance_classes(image):
    """Keep every distinct world-class constructor signature, merging C1/C2."""
    groups = collections.defaultdict(list)
    for s in image.symbols:
        if not (s["function"] and s["name"].startswith("_ZN") and re.search(r"C[12]E", s["name"])):
            continue
        qual = s["demangled"].split("(", 1)[0]
        scope, _, leaf = qual.rpartition("::")
        signature = world_constructor_name(s["name"])
        if signature is not None:
            groups[scope, signature[3:]].append(s)
    # Audit the common soldier, projectile, weapon and vehicle paths before
    # specialized effects, HUD components and value records. This is a scope
    # priority, not a claim of measured run-time allocation frequencies.
    common = ("Soldier", "GenericProjectile", "GenericFireArm", "PlayerControlObject", "Bundle", "SimpleObject",
              "RotationalBundle", "EngineBase", "Engine", "Spring", "Camera", "ControlPoint")
    result = [(scope, sorted(ss, key=lambda s: ("C2E" not in s["name"], s["address"]))[0])
              for (scope, _), ss in groups.items()]
    return sorted(result, key=lambda item: (common.index(item[0].rsplit("::", 1)[-1])
                                           if item[0].rsplit("::", 1)[-1] in common else len(common), priority(item[0]), item[1]["address"]))


def offset_on_line(line):
    # A PE-only comment cannot establish an ELF member offset.
    explicit = re.search(r"ELF\s*\+\s*(?:0x)?([0-9a-fA-F]+)\b", line)
    if explicit:
        return int(explicit[1], 16)
    m = re.match(r"\s*/\*\s*\+?\s*(0x[0-9a-fA-F]+|[0-9]+)\s*\*/", line)
    if m:
        return int(m[1], 0 if m[1].startswith("0x") else 10)
    m = re.search(r"//\s*\+\s*(0x[0-9a-fA-F]+)\b", line)
    return int(m[1], 16) if m else None


def header_members(raw, qualified=False, extra_records=(), all_records=False):
    code, _ = source.blank_code(raw)
    result = {}
    pe_offsets = bool(re.search(r"offsets[^\n]*describe BF2\.exe", raw))
    names = r"\w+" if all_records else r"\w*Template(?:Base)?" + ("|" + "|".join(re.escape(n) for n in extra_records) if extra_records else "")
    for m in re.finditer(r"\b(?:class|struct)\s+(" + names + r")\b[^;{}]*\{", code):
        start = m.end() - 1
        end = source.find_matching(code, start, "{", "}")
        members = []
        pos = start + 1
        depth = 0
        parens = 0
        for line in raw[pos:end].splitlines(True):
            clean = code[pos:pos + len(line)]
            # Headers use one declaration per line for the directly attested fields.
            # Inline methods cannot establish field declarations.
            if depth == 0 and parens == 0:
                if re.search(r"\bBF2_TEMPLATE_LEAF_IBASE\s*;", clean):
                    # The named macro in TemplateLeaves.h ends with exactly this
                    # declaration. Its preceding tokens declare virtual methods.
                    members.append(dict(name="m_refCount", type="int", array="", offset=None,
                                        init=None, line=raw[:pos].count("\n") + 1))
                decl = re.search(r"(?:^|\*/|public:|protected:|private:)\s*((?:(?:unsigned|signed)\s+)?long\s+long|(?:(?:mutable|const)\s+)?[\w:]+(?:<[^;{}]+>)?(?:\s+\w+)?\s*[*&]?)\s+([A-Za-z_]\w*[^;]*);", clean)
                if decl and "(" not in clean[:decl.start()]:
                    typ, declarations = decl.groups()
                    if (typ.split()[0] in ("static", "typedef", "using", "friend", "virtual", "return")
                            or re.fullmatch(r"\s*(?:class|struct)\s+\w+\s*;\s*", clean)):
                        pos += len(line)
                        depth += clean.count("{") - clean.count("}")
                        parens += clean.count("(") - clean.count(")")
                        continue
                    item_start = decl.start(2)
                    for index, item in enumerate(source.split_top(declarations, ",")):
                        field = re.fullmatch(r"\s*([A-Za-z_]\w*)(\s*\[[^\]]+\])?\s*(?::\s*(\d+))?\s*(?:=(.*))?\s*", item)
                        if field:
                            name, array, bit_width, init = field.groups()
                            if init is not None:
                                init = without_comments(line)[item_start + field.start(4):item_start + field.end(4)].strip()
                            # A shared offset comment establishes the first field only.
                            off = offset_on_line(line) if index == 0 else None
                            if pe_offsets and not re.search(r"ELF\s*\+", line):
                                off = None
                            if off is None and index == 0:
                                attached = re.search(r"(?:(?:^[ \t]*//[^\n]*\n)+)\s*\Z", raw[:pos], re.M)
                                if attached and re.search(r"ELF\s*\+\s*(?:0x)?[0-9a-fA-F]+\b", attached[0]):
                                    off = offset_on_line(attached[0])
                            members.append(dict(name=name, type=typ.strip().removeprefix("mutable "), array=array or "",
                                                offset=off,
                                                init=init, bit_width=int(bit_width) if bit_width else None,
                                                line=raw[:pos].count("\n") + 1))
                        item_start += len(item) + 1
            depth += clean.count("{") - clean.count("}")
            parens += clean.count("(") - clean.count(")")
            pos += len(line)
        key = m[1]
        if qualified:
            enclosing = []
            for scope in re.finditer(r"\b(namespace|class|struct)\s+(\w+)\b[^;{}]*\{", code[:m.start()]):
                brace = scope.end()-1
                if source.find_matching(code, brace, "{", "}") > m.start():
                    enclosing.append(scope[2])
            key = "::".join(enclosing + [key])
        result[key] = members
    return result


def without_comments(raw):
    _, spans = source.blank_code(raw)
    chars = list(raw)
    for begin, end in spans:
        chars[begin:end] = ["\n" if c == "\n" else " " for c in raw[begin:end]]
    return "".join(chars)


def source_inventory(root, include_instances=False):
    members, definitions = {}, collections.defaultdict(list)

    def collect_definitions(path, raw):
        rel = str(path.relative_to(root))
        code, _ = source.blank_code(raw)
        captured = set()
        for d in source.parse_file(rel, text=raw)[0]:
            if len(d["comps"]) >= 2 and d["comps"][-1] == d["comps"][-2] and (include_instances or d["comps"][-1].endswith(("Template", "TemplateBase"))):
                line_start = sum(len(s) for s in raw.splitlines(True)[:d["line"] - 1])
                line_end = code.find("\n", line_start)
                candidates = []
                params = re.sub(r"\s+", "", source.blank_code(d["params"])[0])
                for match in re.finditer(r"\b" + re.escape(d["comps"][-1]) + r"\s*\(", code[line_start:line_end if line_end >= 0 else len(code)]):
                    opening = line_start + match.end() - 1
                    closing = source.find_matching(code, opening, "(", ")")
                    if re.sub(r"\s+", "", code[opening + 1:closing]) == params:
                        candidates.append(line_start + match.start())
                if len(candidates) != 1:
                    continue
                declarator = candidates[0]
                bounds = constructor_body(raw, declarator)
                if bounds is None:
                    continue
                begin, end = bounds
                prefix = raw[declarator:begin]
                scope = "::".join(d["namespaces"] + d["comps"][:-1])
                definitions[scope].append(dict(d, prefix=prefix, body=raw[begin:end + 1]))
                captured.add(begin)
        # Leaf registration macros can precede an ordinary constructor without
        # a semicolon. The general function scanner then misses that definition.
        # Recover only an explicit Class::Class declarator with a complete body;
        # scope comes from enclosing namespace braces, never the filename.
        for match in re.finditer(r"\b((?:\w+::)*(\w+))::\2\s*\(", code):
            if not include_instances and not match[2].endswith(("Template", "TemplateBase")):
                continue
            bounds = constructor_body(raw, match.start())
            if bounds is None or bounds[0] in captured:
                continue
            begin, end = bounds
            namespaces = [n[1] for n in re.finditer(r"\bnamespace\s+(\w+)\s*\{", code[:match.start()])
                          if source.find_matching(code, n.end() - 1, "{", "}") > match.start()]
            opening = match.end() - 1
            closing = source.find_matching(code, opening, "(", ")")
            params = raw[opening + 1:closing]
            scope = "::".join(namespaces + match[1].split("::"))
            definitions[scope].append(dict(file=rel, line=raw[:match.start()].count("\n") + 1,
                                           prefix=raw[match.start():begin], body=raw[begin:end + 1],
                                           params=params, nparams=source.count_params(params)))

    roots = [root / "Code/BF2" / p for p in ("Game/Objects", "Animation", "Sound", "AI", "Scene", "Physics")]
    for base in roots:
        for path in sorted(base.rglob("*.h")):
            raw = path.read_text(encoding="utf-8-sig", errors="replace")
            declared = header_members(raw, qualified=True, extra_records=constructor_layouts.RECORDS, all_records=include_instances)
            for c, fields in declared.items():
                if c in members:
                    # Two declaring scopes need an explicit mapping, not a name guess.
                    members[c] = []
                else:
                    members[c] = [dict(f, file=str(path.relative_to(root))) for f in fields]
            ctor_names = "|".join(re.escape(c.rsplit("::", 1)[-1]) for c in declared)
            has_inline_ctor = ctor_names and re.search(r"\b(?:" + ctor_names + r")\s*\([^;{}]*\)\s*(?::[^;{}]*)?\{", raw)
            if has_inline_ctor:
                collect_definitions(path, raw)
        for path in sorted(base.rglob("*.cpp")):
            raw = path.read_text(encoding="utf-8-sig", errors="replace")
            if include_instances and not re.search(r"\b(\w+)::\1\s*\(", raw):
                continue
            if not include_instances and not re.search(r"Template(?:Base)?::\w*Template(?:Base)?\s*\(", raw):
                continue
            collect_definitions(path, raw)
    # std::string::assign on a distinct, owned string cannot initialize or
    # overwrite a scalar member. Keep other helpers conservative.
    def owned_strings(cls, prefix="", active=()):
        if cls in active:
            return set()
        names = set()
        for field in members.get(cls, []):
            if field["array"]:
                continue
            path = prefix + field["name"]
            if field["type"] == "std::string":
                names.add(path)
            elif field["type"] in constructor_layouts.RECORDS:
                nested = cls.rsplit("::", 1)[0] + "::" + field["type"]
                names.update(owned_strings(nested, path + ".", active + (cls,)))
        return names
    for cls, constructors in definitions.items():
        strings = owned_strings(cls)
        for definition in constructors:
            definition["owned_strings"] = strings
    return members, definitions


def constructor_body(raw, start=0):
    """Skip complete member initializers before selecting the function body.

    An aggregate initializer's opening brace is not the constructor's body.
    Unrecognized declarations are rejected rather than partially interpreted.
    """
    code, _ = source.blank_code(raw)
    paren = code.find("(", start)
    if paren < 0:
        return None
    pos = source.find_matching(code, paren, "(", ")") + 1

    def spaces(p):
        while p < len(code) and code[p].isspace():
            p += 1
        return p

    pos = spaces(pos)
    if code[pos:pos + 1] == ":":
        pos += 1
        while True:
            pos = spaces(pos)
            name = re.match(r"[\w:]+(?:<[^{};]+?>)?\s*", code[pos:])
            if not name:
                return None
            pos += name.end()
            opening = code[pos:pos + 1]
            if opening not in ("(", "{"):
                return None
            pos = spaces(source.find_matching(code, pos, opening, ")" if opening == "(" else "}") + 1)
            if code[pos:pos + 1] != ",":
                break
            pos += 1
    if code[pos:pos + 1] != "{":
        return None
    return pos, source.find_matching(code, pos, "{", "}")


def subfields(fields, root=ROOT):
    """Map only types whose field representation is explicit in current headers."""
    result = []
    for field in fields:
        off = field["offset"]
        typ = field["type"].split("::")[-1]
        if off is not None and not field["array"] and typ in ("Vec2", "Vec3", "Vec4"):
            for n, axis in enumerate("xyzw"[:int(typ[-1])]):
                result.append(dict(field, name=field["name"] + "." + axis, type="float", offset=off + 4*n, init=None))
        elif off is not None and not field["array"] and typ == "LocalBoundingBox":
            path = root / "Code/BF2/Math/LocalBoundingBox.h"
            raw = path.read_text()
            children = header_members(raw, extra_records=("LocalBoundingBox",))["LocalBoundingBox"]
            start = re.search(r"\bLocalBoundingBox\s*\(\s*\)\s*\{", source.blank_code(raw)[0])
            bounds = constructor_body(raw, start.start()) if start else None
            if not bounds or any(f["offset"] is None for f in children):
                result.append(field)
                continue
            definition = dict(prefix="", body=raw[bounds[0]:bounds[1] + 1])
            for child in subfields(children, root):
                result.append(dict(field, name=field["name"] + "." + child["name"], type=child["type"],
                                   offset=off + child["offset"], init=None,
                                   fallback=initializers(definition, child["name"]),
                                   parent=field["name"], strict_fallback=True))
        elif off is not None and not field["array"] and typ == "RandomDistribution":
            raw = (root / "Code/BF2/Core/Random.h").read_text()
            for suffix, suboff, scalar in (("distribution", 0, "int"), ("value", 4, "float"),
                                           ("variation", 8, "float"), ("relative", 12, "bool")):
                init = re.search(r"\b" + suffix + r"\(([^\n]*)\)", raw)
                expression = init[1] if init else None
                if expression and expression.startswith("static_cast<ContRandDist>("):
                    expression = expression[len("static_cast<ContRandDist>("):-1]
                result.append(dict(field, name=field["name"] + "." + suffix, type=scalar,
                                   offset=off+suboff, init=None, fallback=expression, parent=field["name"]))
            seed = re.search(r"m_seed\((0x[0-9a-fA-F]+u?)\)", raw)
            result.append(dict(field, name=field["name"] + ".random.m_seed", type="unsigned int",
                               offset=off+16, init=None, fallback=seed[1] if seed else None, parent=field["name"]))
        elif off is not None and not field["array"] and typ == "PlayerInput":
            raw = (root / "Code/BF2/IO/Input/Input.h").read_text()
            children = header_members(raw, extra_records=("Input",)).get("Input", [])
            shape = [(f["name"], f["type"], f["array"]) for f in children]
            expected = [("inputs", "float", "[N]"), ("mappingFlags", "unsigned long long", ""),
                        ("dword0", "unsigned int", ""), ("dword1", "unsigned int", ""),
                        ("flag", "unsigned char", ""), ("byte1", "unsigned char", ""),
                        ("byte2", "unsigned char", ""), ("byte3", "unsigned char", "")]
            if shape != expected:
                result.append(field)
                continue
            # ELF PCO C2 0819666F..081966A7: 64 float axes, four state
            # words, one byte. Split only the mask's two original words;
            # never impose their representation on a native object.
            result.append(dict(field, name=field["name"] + ".inputs", type="float", array="[64]", init=None))
            for word in range(2):
                result.append(dict(field, name=field["name"] + ".mappingFlags.word%d" % word,
                                   type="unsigned int", offset=off + 0x100 + 4*word, init=None,
                                   wide_source=field["name"] + ".mappingFlags", word_shift=32*word))
            for name, delta, scalar in (("dword0", 0x108, "unsigned int"), ("dword1", 0x10c, "unsigned int"),
                                         ("flag", 0x110, "unsigned char"), ("byte1", 0x111, "unsigned char"),
                                         ("byte2", 0x112, "unsigned char"), ("byte3", 0x113, "unsigned char")):
                result.append(dict(field, name=field["name"] + "." + name, type=scalar, offset=off+delta, init=None))
        elif off is not None and typ == "OverTimeDistribution":
            raw = (root / "Code/BF2/Core/OverTimeDistribution.h").read_text()
            default = re.search(r"defaultValue\s*=\s*([0-9.]+f)", raw)
            bits = literal(default[1], "float", 4) if default else None
            result.append(dict(field, name=field["name"] + ".m_field00", type="int", offset=off, init=None,
                               fallback=hex(bits) if bits is not None else None, parent=field["name"]))
            # The indexed stores stay ranges in the output; no element is invented.
            result.append(dict(field, name=field["name"] + ".m_samples", type="float", offset=off+4, array="[102]", init=None))
            result.append(dict(field, name=field["name"] + ".m_authored", type="unsigned int", offset=off+0x19c, array="[4]", init=None))
        elif (off is not None and not field["array"] and field["type"].startswith("std::vector<")
              and not re.search(r"[*&]\s*(?:const\s*)?$", field["type"])
              and not re.fullmatch(r"std::vector<\s*bool\s*>", field["type"])):
            for index, word in enumerate(("begin", "end", "capacity")):
                result.append(dict(field, name=field["name"] + "." + word, type="original vector word",
                                   offset=off + 4 * index, vector_offset=off, vector_parent=field["name"]))
        else:
            result.append(field)
    return result


def array_stores(fields, events):
    """Name individually addressed elements; never expand an image loop/range."""
    result = []
    for field in fields:
        size = constructor_layouts.representation(field["type"])
        count = re.fullmatch(r"\s*\[\s*(0x[0-9a-fA-F]+|\d+)\s*\]\s*", field["array"])
        if field["offset"] is None or size is None or not count:
            result.append(field)
            continue
        indexes = set()
        for e in events:
            if (e["kind"] not in STORE_KINDS or
                    e.get("offset") is None or e.get("indexed") or e.get("loop")):
                continue
            delta = e["offset"] - field["offset"]
            if 0 <= delta < size[0] * int(count[1], 16 if count[1].lower().startswith("0x") else 10):
                indexes.add(delta // size[0])
        if not indexes:
            result.append(field)
            continue
        # Retain the array row for an indexed store, but never let it compete
        # with its individually addressed first element.
        result.append(dict(field, range_only=True))
        for index in sorted(indexes):
            result.append(dict(field, name=field["name"] + "[%d]" % index, array="",
                               offset=field["offset"] + size[0] * index, array_parent=field["name"], index=index))
    return subfields(result)


def aggregate_expression(definition, member):
    """Read scalar entries of a braced Vec initializer or a literal lookup array."""
    m = re.fullmatch(r"(.+?)(?:\.([xyzw])|\[(\d+)\])", member)
    if not m:
        return None
    parent, axis, index = m.groups()
    index = "xyzw".index(axis) if axis else int(index)
    prefix, _ = source.blank_code(definition["prefix"])
    key = re.escape(parent)
    init = re.search(r"\b" + key + r"\s*\{([^{}]*)\}", prefix)
    body, _ = source.blank_code(definition["body"])
    if init and not re.search(r"\b" + key + r"\b", body):
        values = source.split_top(init[1], ",")
        return values[index].strip() if index < len(values) else None
    if axis:
        return None
    # A deliberately narrow source-loop idiom: every iteration copies the
    # same-index element of a local, literal const float array exactly once.
    loop = re.search(r"for\s*\(\s*int\s+(\w+)\s*=\s*0\s*;\s*\1\s*<\s*(\d+)\s*;\s*\+\+\1\s*\)\s*"
                     + key + r"\s*\[\s*\1\s*\]\s*=\s*(\w+)\s*\[\s*\1\s*\]\s*;", body)
    if (not loop or index >= int(loop[2]) or re.search(r"\b(?:if|switch|goto|return|throw)\b", body)
            or re.search(r"&\s*" + key + r"\b", body)
            or body[:loop.start()].count("{") - body[:loop.start()].count("}") != 1):
        return None
    writes = re.findall(key + r"\s*\[[^]]+\]\s*=", body)
    if len(writes) != 1:
        return None
    values = re.search(r"\b(?:static\s+)?const\s+float\s+" + re.escape(loop[3]) +
                       r"\s*\[\s*" + loop[2] + r"\s*\]\s*=\s*\{([^{}]*)\}\s*;", body)
    if not values:
        return None
    entries = source.split_top(values[1], ",")
    return entries[index].strip() if len(entries) == int(loop[2]) else None


def constant_number(expression, constants=None):
    """Evaluate a small literal expression with C++ float/int arithmetic.

    Float operands must all be binary32 literals; unsuffixed floating arithmetic,
    casts, signed overflow and unknown identifiers are deliberately unsupported.
    """
    constants = constants or {}
    expression = expression.strip()
    if expression in constants:
        return constants[expression]
    if expression in ("false", "nullptr", "NULL"):
        return 0
    if expression == "true":
        return 1
    original = expression
    if re.fullmatch(r"[-+]?0[xX][0-9a-fA-F]+[uUlL]*", expression):
        expression = re.sub(r"[uUlL]+$", "", expression)
    else:
        expression = re.sub(r"(?<=[0-9.])[fFuUlL]+\b", "", expression)
    try:
        node = ast.parse(expression, mode="eval").body

        def evaluate(n):
            if isinstance(n, ast.Constant) and type(n.value) in (int, float):
                value = n.value
                return struct.unpack("<f", struct.pack("<f", value))[0] if type(value) is float and "f" in original.lower() else value
            if isinstance(n, ast.UnaryOp) and isinstance(n.op, (ast.USub, ast.UAdd)):
                operand = evaluate(n.operand)
                return -operand if isinstance(n.op, ast.USub) else operand
            if isinstance(n, ast.BinOp) and isinstance(n.op, (ast.Add, ast.Sub, ast.Mult, ast.Div)):
                left, right = evaluate(n.left), evaluate(n.right)
                floating = type(left) is float or type(right) is float
                if floating:
                    tokens = re.findall(r"(?:\d+\.\d*|\.\d+|\d+[eE][-+]?\d+)(?:[eE][-+]?\d+)?[fF]?", original)
                    if not tokens or not all(t.lower().endswith("f") for t in tokens):
                        raise ValueError("unsupported floating evaluation type")
                    left = struct.unpack("<f", struct.pack("<f", left))[0]
                    right = struct.unpack("<f", struct.pack("<f", right))[0]
                if isinstance(n.op, ast.Add):
                    value = left + right
                elif isinstance(n.op, ast.Sub):
                    value = left - right
                elif isinstance(n.op, ast.Mult):
                    value = left * right
                else:
                    value = left / right if floating else (abs(left) // abs(right)) * (-1 if (left < 0) != (right < 0) else 1)
                if floating:
                    return struct.unpack("<f", struct.pack("<f", value))[0]
                if not -(1 << 31) <= value < (1 << 31):
                    raise ValueError("integer overflow")
                return value
            raise ValueError("unsupported expression")

        return evaluate(node)
    except (SyntaxError, ValueError, TypeError, ZeroDivisionError, OverflowError):
        return None


def literal(expression, typ, width, constants=None):
    text = expression.strip()
    number = constant_number(text, constants)
    if number is None:
        return None
    if typ == "bool" and width == 1:
        return int(number != 0) if isinstance(number, int) else None
    if typ == "float" and width == 4:
        return int.from_bytes(struct.pack("<f", number), "little")
    if typ == "double" and width == 8:
        return int.from_bytes(struct.pack("<d", number), "little")
    if isinstance(number, int) and width:
        return number & ((1 << (8 * width)) - 1)
    return None


def enum_constants(root):
    """Admit only unambiguous integral enumerators from current declarations."""
    values, types = collections.defaultdict(set), set()
    for path in sorted((root / "Code/BF2").rglob("*.h")):
        raw = path.read_text(encoding="utf-8-sig", errors="replace")
        if "enum " not in raw:
            continue
        code, _ = source.blank_code(raw)
        for m in re.finditer(r"\benum\s+(?:(class|struct)\s+)?(\w+)\s*(?::\s*(int|unsigned int))?\s*\{", code):
            begin = m.end() - 1
            end = source.find_matching(code, begin, "{", "}")
            body = code[begin + 1:end]
            if "#" in body:
                continue
            scopes = []
            for scope in re.finditer(r"\b(?:namespace|class|struct)\s+(\w+)\b[^;{}]*\{", code[:m.start()]):
                if source.find_matching(code, scope.end() - 1, "{", "}") > m.start():
                    scopes.append(scope[1])
            for pos in range(len(scopes) + 1):
                types.add("::".join(scopes[pos:] + [m[2]]))
            current, local = -1, {}
            for entry in source.split_top(body, ","):
                e = re.fullmatch(r"\s*(\w+)\s*(?:=\s*(.*))?\s*", entry)
                if not e:
                    current = None
                    continue
                current = constant_number(e[2], local) if e[2] is not None else (current + 1 if current is not None else None)
                if type(current) is not int or not -(1 << 31) <= current < (1 << 32):
                    current = None
                    continue
                local[e[1]] = current
                enum_scope = scopes + ([m[2]] if m[1] else [])
                for pos in range(len(enum_scope) + 1):
                    values["::".join(enum_scope[pos:] + [e[1]])].add(current)
    return {k: next(iter(v)) for k, v in values.items() if len(v) == 1}, types


def source_helpers(definition, field=None):
    body, _ = source.blank_code(definition["body"])
    for call in re.finditer(r"\b([A-Za-z_]\w*(?:::\w+)*)\s*\(", body):
        if call[1] in {"if", "for", "while", "switch", "sizeof", "alignof",
                       "static_cast", "reinterpret_cast", "const_cast", "dynamic_cast"}:
            continue
        receiver = re.search(r"\b([A-Za-z_]\w*(?:\.\w+)*)\s*\.\s*$", body[:call.start()])
        if (field is not None and call[1] == "assign" and receiver
                and receiver[1] in definition.get("owned_strings", ())
                and field != receiver[1] and not field.startswith(receiver[1] + ".")):
            continue
        return True
    return False


def prefix_initializer(definition, field):
    """Read a visible member initializer without claiming it survives body calls."""
    prefix, _ = source.blank_code(definition["prefix"])
    match = re.search(r"\b" + re.escape(field) + r"\s*\(([^()]*)\)", prefix)
    return without_comments(definition["prefix"])[match.start(1):match.end(1)].strip() if match else None


def initializers(definition, field):
    raw = definition["body"]
    if "#" in raw:
        raw = dedicated_source(raw)
        if raw is None:
            return None
    body, _ = source.blank_code(raw)
    # An unexpanded helper can change this member after any visible assignment.
    # Setter forwarding supplies the setter's own body separately when proven.
    if source_helpers(definition, field):
        return None
    key = re.escape(field)
    if (re.search(r"\b" + key + r"\s*(?:[+*/%&|^-]=|\+\+|--)|(?:\+\+|--)\s*\b" + key, body)
            or re.search(r"&\s*\b" + key + r"\b", body)
            or re.search(r"\b(?:goto|return|throw)\b", body)):
        return None

    def rhs(text):
        parts = text.split("=")
        value = parts[-1].strip()
        # Zero and one survive every ordinary scalar conversion in a chain.
        # Other chains can round through an intermediate member of another type.
        if len(parts) > 1 and value not in ("0", "1", "0.0f", "1.0f", "false", "true"):
            return None
        return value

    # Chained assignments resolve to the last RHS. Refuse control flow and
    # preprocessor arms here instead of choosing an unverified execution path.
    matches = [without_comments(raw)[m.start(1):m.end(1)] for m in re.finditer(r"(?<![\w.>])" + key + r"\s*=([^;]+);", body)]
    if len(matches) > 1:
        return None  # a conditional later write may replace an outer assignment
    values = [rhs(v) for v in matches]
    if len(values) == 1 and not re.search(r"\b(?:if|switch|for|while)\b|#", body[:body.find(field)]):
        return values[0]
    # Most scalar assignments after distribution loops are unconditional; use
    # only a literal assignment at the constructor body's outer brace depth.
    outer = []
    for m in re.finditer(r"(?<![\w.>])" + key + r"\s*=([^;]+);", body):
        if body[:m.start()].count("{") - body[:m.start()].count("}") == 1:
            if not re.search(r"\b(?:if|switch|for|while)\b|#", body[max(body.rfind(";", 0, m.start()), body.rfind("}", 0, m.start())) + 1:m.start()]):
                outer.append(rhs(without_comments(raw)[m.start(1):m.end(1)]))
    if len(outer) == 1 and "#" not in body:
        return outer[0]
    if matches:
        return None  # do not fall back to an initializer overridden conditionally
    prefix = prefix_initializer(definition, field)
    return prefix if prefix is not None else aggregate_expression(definition, field)


def dedicated_source(text):
    """Select only explicitly supported original Linux dedicated predicates."""
    active = [True]
    condition = []
    output = []
    known = {"!DEDICATED || defined(_WIN32)": False, "DEDICATED": True,
             "!DEDICATED": False, "defined(_WIN32)": False, "!defined(_WIN32)": True}
    for line in text.splitlines(True):
        m = re.match(r"\s*#\s*(\w+)\s*(.*?)\s*$", line)
        if not m:
            if active[-1]:
                output.append(line)
        elif m[1] == "if" and m[2] in known:
            condition.append(known[m[2]])
            active.append(active[-1] and condition[-1])
        elif m[1] == "else" and condition:
            condition[-1] = not condition[-1]
            active[-1] = active[-2] and condition[-1]
        elif m[1] == "endif" and condition:
            condition.pop()
            active.pop()
        else:
            return None
    return "".join(output) if not condition else None


def bit_text(value, width):
    return ("0x%0*x" % (2 * width, value)) if value is not None and width else ""


def setter_stores(image, events, definitions, root=ROOT, cache=None):
    """Follow one call-free float setter, forwarding only its proven argument.

    Arithmetic in the image remains computed. The source comparison binds the
    actual constructor argument in the current setter body; it never assumes
    that a setter's implementation is correct merely because its name agrees.
    """
    cache = cache if cache is not None else {}
    result = []
    definition = definitions[0] if len(definitions) == 1 else None
    for call in events:
        result.append(call)
        if (call["kind"] not in ("call", "tail call") or call.get("offset") is None
                or call.get("argument_word") is None or call.get("target") is None):
            continue
        if not re.search(r"\d+set\w+Ef$", call.get("callee_mangled", "")):
            continue
        name = re.fullmatch(r"(.+)::(set\w+)\(float\)", call["callee"])
        if not name:
            continue
        body = image.instructions(call["target"])
        if any(i.mnemonic.startswith(("call", "j")) for i in body):
            continue
        current, argument = None, None
        if definition:
            raw = dedicated_source(definition["body"])
            code, _ = source.blank_code(raw or "")
            calls = list(re.finditer(r"\b" + re.escape(name[2]) + r"\s*\(([^()]*)\)", code))
            if len(calls) == 1:
                match = calls[0]
                preceding = code[max(code.rfind(";", 0, match.start()), code.rfind("}", 0, match.start())) + 1:match.start()]
                if (code[:match.start()].count("{") - code[:match.start()].count("}") == 1
                        and not re.search(r"\b(?:if|switch|for|while)\b", preceding)):
                    argument = match[1].strip()
                    path = root / definition["file"]
                    if path not in cache:
                        cache[path] = source.parse_file(str(path.relative_to(root)), text=path.read_text(encoding="utf-8-sig", errors="replace"))[0]
                    candidates = [d for d in cache[path] if "::".join(d["namespaces"] + d["comps"]) == name[1] + "::" + name[2]
                                  and d["types"] == ("float",)]
                    if len(candidates) == 1:
                        current = dict(candidates[0], prefix="")
        for store in extract(body, image, argument_word=call["argument_word"]):
            if store["kind"] != "store" or store.get("offset") is None:
                continue
            bindings = {}
            if current and argument:
                parameter = re.fullmatch(r"float\s+(\w+)", current["params"])
                bits = literal(argument, "float", 4)
                if parameter and bits is not None:
                    bindings[parameter[1]] = struct.unpack("<f", struct.pack("<I", bits))[0]
            result.append(dict(store, kind="setter store", offset=store["offset"] + call["offset"],
                               conditional=call["conditional"] or store["conditional"],
                               loop=call["loop"] or store["loop"],
                               source_definition=current if bindings else None, source_parameters=bindings,
                               source_call=name[2] + "(" + (argument or "?") + ")"))
    return result


def empty_string_default(field, definition):
    """Recognize default construction or an explicit empty string, without writes."""
    name = field.get("lookup", field["name"])
    if field["init"] is not None and field["init"].strip() != '""':
        return False
    if definition is None:
        return field["init"] == '""'
    if source_helpers(definition):
        assign = re.search(r"\b" + re.escape(name) + r'\s*\.assign\(\s*""\s*\)\s*;', without_comments(definition["body"]))
        if not assign or source_helpers(dict(body=definition["body"][:assign.start()] + definition["body"][assign.end():])):
            return False
    body, _ = source.blank_code(definition["body"])
    if re.search(r"\b" + re.escape(name) + r"\b", body):
        if initializers(definition, name) == '""':
            return True
        assign = re.search(r"\b" + re.escape(name) + r'\s*\.assign\(\s*""\s*\)\s*;', without_comments(definition["body"]))
        return bool(assign and len(re.findall(r"\b" + re.escape(name) + r"\b", body)) == 1
                    and not re.search(r"\b(?:if|switch|for|while|goto|return|throw)\b", body)
                    and body[:assign.start()].count("{") - body[:assign.start()].count("}") == 1)
    prefix, _ = source.blank_code(definition["prefix"])
    if not re.search(r"\b" + re.escape(name) + r"\b", prefix):
        return True
    return bool(re.search(r"\b" + re.escape(name) + r'\s*\(\s*(?:"")?\s*\)', without_comments(definition["prefix"])))


def empty_vector_default(field, definition, events):
    """Compare emptiness, without projecting a native vector's pointer layout."""
    parent = field["vector_parent"]
    if definition is None or field["init"] is not None or source_helpers(definition):
        return False
    body, _ = source.blank_code(definition["body"])
    prefix, _ = source.blank_code(definition["prefix"])
    if re.search(r"\b" + re.escape(parent) + r"\b", body):
        return False
    if re.search(r"\b" + re.escape(parent) + r"\b", prefix) and not re.search(r"\b" + re.escape(parent) + r"\s*\(\s*\)", prefix):
        return False
    base = field["vector_offset"]
    words = {}
    for e in events:
        if e.get("offset") is None or not base <= e["offset"] < base + 12:
            continue
        if (e["kind"] not in STORE_KINDS or e.get("width") != 4
                or e.get("indexed") or e.get("loop") or e.get("conditional")):
            return False
        words[e["offset"] - base] = e.get("value")
    return words == {0: 0, 4: 0, 8: 0}


def untouched_default(cls, symbol, field, definition):
    """Use a hand-inspected no-write proof only while source remains untouched."""
    short = cls.rsplit("::", 1)[-1]
    proof = constructor_layouts.UNTOUCHED.get(short) if cls.startswith("dice::hfe::world::") else None
    if (not proof or proof[0] != symbol["address"] or field["name"] not in proof[1]
            or definition is None or field["init"] is not None):
        return False
    body, _ = source.blank_code(definition["body"])
    prefix, _ = source.blank_code(definition["prefix"])
    if re.search(r"\b" + re.escape(field["name"]) + r"\b", body + prefix):
        return False
    calls = set(re.findall(r"\b([\w:]+)\s*\(", body))
    return calls <= proof[2]


def image_untouched(cls, symbol, field):
    """A pinned instruction proof is independent of a deterministic source write."""
    short = cls.rsplit("::", 1)[-1]
    proof = constructor_layouts.UNTOUCHED.get(short) if cls.startswith("dice::hfe::world::") else None
    return bool(proof and proof[0] == symbol["address"] and field["name"] in proof[1])


def rows_for(cls, symbol, events, fields, definitions, constants=None, enum_types=(), allow_implicit_initializers=True):
    ctor = "0x%08x" % symbol["address"]
    short = cls.rsplit("::", 1)[-1]
    ds = definitions
    definition = ds[0] if len(ds) == 1 else None
    mapped = set()
    rows = []
    for event_index, event in enumerate(events):
        offset, w = event.get("offset"), event.get("width")
        candidates = [f for f in fields if offset is not None and f["offset"] == offset and
                      (not f.get("range_only") or event.get("indexed") or event.get("loop"))]
        if not candidates and offset is not None and w and event["kind"] in STORE_KINDS and not event.get("indexed"):
            # A byte written inside a declared word is also a layout/width
            # discrepancy. Preserve it as a fragment, without treating the
            # fragment's offset as the declaration's offset in later inventories.
            for f in fields:
                size = constructor_layouts.representation(f["type"], f["array"])
                if (f["offset"] is not None and not f["array"] and size and size[0] in (2, 4, 8)
                        and f["offset"] < offset and offset + w <= f["offset"] + size[0]):
                    candidates.append(dict(f, name=f["name"] + "+0x%x" % (offset - f["offset"]),
                                           lookup=f.get("lookup", f["name"]), fragment=True))
        field = candidates[0] if len(candidates) == 1 else None
        member = field["name"] if field else ""
        typ = field["type"] if field else ""
        lookup = field.get("lookup", member) if field else member
        field_definition = field.get("definition", definition) if field else definition
        if event["kind"] == "setter store":
            field_definition = event.get("source_definition")
            # A direct write elsewhere in the source constructor may supersede
            # this call. Keep such a source lifetime open for manual inspection.
            if definition and re.search(r"\b" + re.escape(lookup) + r"\b", source.blank_code(definition["body"] + definition["prefix"])[0]):
                field_definition = None
        expression = initializers(field_definition, lookup) if member and field_definition else None
        if field and field.get("wide_source") and field_definition:
            wide_expression = initializers(field_definition, field["wide_source"])
            bits = literal(wide_expression, "unsigned long long", 8) if wide_expression is not None else None
            if bits is not None:
                expression = "0x%08x" % ((bits >> field["word_shift"]) & 0xffffffff)
        if field_definition and "[" in lookup:
            body, _ = source.blank_code(field_definition["body"])
            ancestors = lookup.split("[")[0].split(".")
            for length in range(1, len(ancestors) + 1):
                parent = re.escape(".".join(ancestors[:length]))
                if re.search(r"\b" + parent + r"\.\w+\s*\(|&\s*" + parent + r"\b", body):
                    expression = None
        if (expression is None and field and field["init"] is not None and event["kind"] != "setter store"
                and len(ds) <= 1 and (field_definition is not None or allow_implicit_initializers)):
            untouched = True
            if field_definition:
                text, _ = source.blank_code(field_definition["body"] + field_definition["prefix"])
                untouched = not source_helpers(field_definition) and not re.search(r"\b" + re.escape(lookup) + r"\b", text)
            if untouched:
                expression = field["init"]
        if expression is None and field and field.get("fallback") is not None and field_definition and event["kind"] != "setter store":
            parent = field["parent"]
            setter = "set" + parent.removeprefix("m_")[:1].upper() + parent.removeprefix("m_")[1:]
            body, _ = source.blank_code(field_definition["body"])
            prefix, _ = source.blank_code(field_definition["prefix"])
            # A whole-object assignment, explicit nondefault construction or a
            # setter may replace implicit member defaults. Do not reason through it.
            if (not source_helpers(field_definition)
                    and not ("[" in parent and re.search(r"\b" + re.escape(parent.split("[")[0]) + r"\b", body))
                    and not (field.get("strict_fallback") and re.search(r"\b" + re.escape(parent) + r"\b", body))
                    and not re.search(r"\b" + re.escape(parent) + r"\s*=|\b" + re.escape(parent) + r"\.\w+\s*\(|\b" + setter + r"\s*\(", body)
                    and not re.search(r"&\s*" + re.escape(parent) + r"\b", body)
                    and not re.search(r"\b" + re.escape(parent) + r"\s*\(\s*[^)\s]", prefix)):
                expression = field["fallback"]
        scalar_width = {"float": 4, "double": 8, "int": 4, "unsigned int": 4, "char": 1,
                        "unsigned char": 1, "short": 2, "unsigned short": 2, "bool": 1,
                        "intptr_t": 4, "uintptr_t": 4, "std::intptr_t": 4, "std::uintptr_t": 4}.get(typ)
        if typ in ("long long", "unsigned long long", "signed long long", "std::uint64_t", "std::int64_t"):
            scalar_width = 8
        if typ in enum_types:
            scalar_width = 4
        if typ.endswith("*"):
            scalar_width = 4  # documented original x86 member, not a native pointer layout
        source_constants = dict(constants or {}, **event.get("source_parameters", {}))
        source_bits = literal(expression, typ, w, source_constants) if expression is not None and field and scalar_width == w and not field["array"] else None
        packed_members = []
        if field and scalar_width == 1 and w in (2, 4, 8) and event["kind"] in STORE_KINDS:
            packed_bits, packed_expressions = 0, []
            for byte in range(w):
                adjacent = [f for f in fields if f["offset"] == offset + byte and not f["array"]
                            and f["type"] in ("bool", "char", "unsigned char") and not f.get("bit_width")]
                if len(adjacent) != 1:
                    break
                adjacent = adjacent[0]
                adjacent_definition = adjacent.get("definition", definition)
                value = initializers(adjacent_definition, adjacent.get("lookup", adjacent["name"])) if adjacent_definition else None
                if value is None:
                    value = adjacent["init"] if adjacent_definition is None else None
                bits = literal(value, adjacent["type"], 1, source_constants) if value is not None else None
                if bits is None:
                    break
                packed_bits |= bits << (8*byte)
                packed_members.append(adjacent["name"])
                packed_expressions.append(value)
            if len(packed_members) == w:
                source_bits = packed_bits
                expression = "; ".join(packed_expressions)
            else:
                packed_members = []
        if field and field.get("bit_width"):
            source_bits = None  # a byte store also contains bits outside this field
        if field and field.get("fragment"):
            source_bits = None
        symbolic_empty = (field and typ == "std::string" and not field["array"] and w == 4 and
                          re.fullmatch(r"_ZNSs(?:4_Rep)?20_S_empty_rep_storageE(?:@@?[^+]+)?\+0xc",
                                       event.get("symbol_mangled", "")) and (field_definition is not None or allow_implicit_initializers)
                          and empty_string_default(field, field_definition))
        if symbolic_empty:
            expression = "empty std::string"
        empty_vector = (field and "vector_parent" in field and w == 4 and
                        empty_vector_default(field, field_definition, events))
        if empty_vector:
            expression = "empty std::vector"
        outcome = "not established"
        reason = "no explicit member offset mapping"
        if member:
            mapped.add(member)
            overwritten = False
            later_unknown = False
            if event["kind"] in STORE_KINDS and offset is not None and w:
                for later in events[event_index + 1:]:
                    lo, lw = later.get("offset"), later.get("width")
                    if later["kind"] in STORE_KINDS:
                        if later.get("range_start") is not None:
                            later_unknown |= later["range_start"] < offset + w and offset < later["range_end"]
                        elif later.get("indexed") or lo is None:
                            later_unknown = True
                        elif lw and lo < offset + w and offset < lo + lw:
                            if later.get("conditional") or later.get("loop"):
                                later_unknown = True
                            else:
                                overwritten = True
                    elif later["kind"] in ("call", "tail call"):
                        ranges = later.get("write_ranges")
                        if ranges is None:
                            later_unknown |= lo is None or lo < offset + w
                        else:
                            later_unknown |= any(a < offset + w and offset < b for a, b in ranges)
            if overwritten:
                reason = "earlier initialization overlaps a later own-body store"
            elif later_unknown:
                reason = "later conditional/range store or unexpanded callee may overwrite member"
            elif event["kind"] in ("call", "tail call"):
                reason = "callee boundary: " + event["callee"]
            elif event.get("indexed") or event["loop"]:
                reason = "loop/indexed store; no element expansion"
            elif event["conditional"]:
                reason = "conditional store"
            elif event.get("value") is None:
                reason = "computed store"
            elif symbolic_empty:
                outcome = "equal"
                reason = "original empty-string object and source empty construction/assignment"
            elif empty_vector:
                outcome = "equal"
                reason = "original null vector words and source empty construction; native representation is not compared"
            elif (source_bits is None and field_definition and field["init"] is None
                  and not source_helpers(field_definition)
                  and (re.match(r"^(?:_(?:pad|byte|dword|unknown|field)|m_unresolved)", lookup)
                       or (typ in ("char", "unsigned char") and field.get("array_parent")))
                  and not re.search(r"\b" + re.escape(field.get("array_parent", lookup.split("[")[0])) + r"\b",
                                    source.blank_code(field_definition["prefix"] + field_definition["body"])[0])):
                outcome = "differs"
                expression = "uninitialized"
                reason = "original initializes unmodelled storage; source leaves it untouched"
            elif source_bits is None:
                reason = "source constructor body not uniquely identified" if field_definition is None and not allow_implicit_initializers else "source initializer/type requires inspection"
            else:
                outcome = "equal" if source_bits == event["value"] else "differs"
                reason = "literal source initializer and " + (field.get("layout") or "explicit header offset")
            # A proven missing source write is a difference independently of
            # whether subsequent image effects establish the final image value.
            # Retain those effects in the reason, rather than hiding the gap.
            # Unknown source helpers can still write an otherwise absent member.
            source_name = field.get("array_parent", lookup.split("[")[0]).split(".")[0]
            no_explicit_write = (
                expression is None and field_definition is not None and field["init"] is None
                and scalar_width is not None and not field["array"]
                and "." not in lookup  # an aggregate's constructor may initialize its components
                and field.get("fallback") is None and not symbolic_empty and not empty_vector
                and not re.search(r"\b" + re.escape(source_name) + r"\b",
                                  source.blank_code(field_definition["prefix"] + field_definition["body"])[0]))
            if no_explicit_write and event["kind"] in STORE_KINDS:
                if not source_helpers(field_definition, lookup):
                    image_uncertainty = reason if outcome == "not established" else ""
                    outcome, expression = "differs", "uninitialized"
                    reason = "image stores %s; source constructor never writes the member" % (bit_text(event.get("value"), w) or "a computed value")
                    if image_uncertainty:
                        reason += "; final image value requires inspection: " + image_uncertainty
                elif outcome == "not established":
                    reason += "; source scalar has no explicit constructor write; inspect helper effects"
            if (event["kind"] in STORE_KINDS and scalar_width is not None and w
                    and scalar_width != w and not field.get("bit_width")
                    and not event.get("indexed") and not event["loop"]):
                reason += "; width mismatch: image store %d byte(s), source element %d byte(s)" % (w, scalar_width)
                if packed_members:
                    reason += "; store covers adjacent declared members: " + "; ".join(packed_members)
        elif event["kind"] in ("call", "tail call"):
            reason = "callee boundary: " + event["callee"]
        elif event.get("symbol_mangled", "").startswith("_ZTV"):
            reason = "ABI vptr; native compiler supplies its own table"
        rows.append(dict(zip(FIELDS, (cls, ctor, member, "0x%x" % offset if offset is not None else "", w or "",
                                     "0x%08x" % event["address"], event["kind"],
                                     bit_text(event.get("value"), w), (event["source_call"] + ": " if expression and event.get("source_call") else "") + (expression or ""), outcome, reason,
                                     (field["file"] + ":" + str(field["line"])) if field else "",
                                     str(event["conditional"]).lower(), str(event["loop"]).lower()))))
    for f in fields:
        if f["name"] not in mapped and not f.get("range_only"):
            untouched = untouched_default(cls, symbol, f, definition)
            source_default = initializers(definition, f.get("lookup", f["name"])) if definition else None
            shown_prefix = False
            if source_default is None and definition is not None:
                source_default = prefix_initializer(definition, f.get("lookup", f["name"]))
                shown_prefix = source_default is not None
            source_default = source_default if source_default is not None else f["init"] or ""
            known_unwritten = image_untouched(cls, symbol, f)
            reason = ("original body/callees leave storage untouched; allocation and first-read value require inspection" if untouched else
                      "image leaves storage unwritten; source explicitly initializes it; allocation and first-read value require inspection" if known_unwritten and source_default else
                      "no offset evidence" if f["offset"] is None else
                      "no own-body store; inspect base/member construction or untouched storage")
            if shown_prefix:
                reason += "; visible source initializer shown, later helper effects not established"
            rows.append(dict(zip(FIELDS, (cls, ctor, f["name"], "0x%x" % f["offset"] if f["offset"] is not None else "",
                                         "", "", "member", "untouched" if untouched else "", "untouched" if untouched else source_default, "not established",
                                         reason,
                                         f["file"] + ":" + str(f["line"]), "", ""))))
    if not rows:
        rows.append(dict(zip(FIELDS, (cls, ctor, "", "", "", "", "constructor", "", "", "not established",
                                     "no attributed stores or mapped fields", "", "", ""))))
    return rows


def call_write_ranges(image, events):
    """Bound only call-free callees with fully attributed, nonindexed writes."""
    result = []
    for event in events:
        if event["kind"] in ("call", "tail call") and event.get("offset") is not None and event.get("target"):
            try:
                body = image.instructions(event["target"])
            except ValueError:
                body = None
            if body is not None and not any(i.mnemonic.startswith("call") or
                                           (i.mnemonic.startswith("j") and i.target is None) for i in body):
                effects = extract(body, image)
                if all(e["kind"] == "store" and e.get("offset") is not None and e.get("width")
                       and not e.get("indexed") and not e.get("loop") for e in effects):
                    event = dict(event, write_ranges=[(event["offset"] + e["offset"],
                                                      event["offset"] + e["offset"] + e["width"]) for e in effects])
        result.append(event)
    return result


def generate(image, root=ROOT, cache=None, progress=True, instances=False, source_data=None, enum_data=None):
    if hashlib.sha256(image.data).hexdigest() != ELF_SHA256:
        raise ValueError("constructor comparison requires the recorded original BF2 1.50 ELF")
    members, definitions = source_data if source_data is not None else source_inventory(root, include_instances=instances)
    members, layouts = constructor_layouts.augment(members, image)
    constants, enum_types = enum_data if enum_data is not None else enum_constants(root)
    setters = {}
    output = []
    inventory = instance_classes(image) if instances else sorted(classes(image).items(), key=lambda item: priority(item[0]))
    seen_classes = set()
    for n, (cls, symbol) in enumerate(inventory, 1):
        seen_classes.add(cls)
        key = "%08x" % symbol["address"]
        # Optional raw-instruction cache lives in the caller's existing build
        # directory. It is never accepted as image identity or evidence alone.
        events = constructor(image, symbol["address"], factory=symbol.get("factory", False))
        if symbol.get("factory"):
            events = [dict(e, kind="factory store") if e["kind"] == "store" else e for e in events]
        ds = definitions.get(cls, [])
        if instances:
            params = symbol["demangled"].split("(", 1)[1].rsplit(")", 1)[0]
            arity = len(source.split_top(params, ",")) if params else 0
            ds = [d for d in ds if d["nparams"] == arity]
        events = setter_stores(image, events, ds, root, setters)
        events = call_write_ranges(image, events)
        if cache:
            (cache / (key + ".json")).write_text(json.dumps(events, indent=2) + "\n")
        fields = array_stores(subfields(members.get(cls, []), root), events)
        # These primary bases are inlined in the leaf's C2 body. Their current
        # leaf constructors change only their own fields (checked below).
        inlined = {
            "LPTargetCompTemplate": "TargetCompTemplate",
            "SimpleTargetCompTemplate": "TargetCompTemplate",
            "MultiFireArmTargetCompTemplate": "TargetCompTemplate",
            "SimpleDeviationCompTemplate": "DeviationCompTemplate",
            "SoldierDeviationCompTemplate": "DeviationCompTemplate",
            "TargetDeviationCompTemplate": "DeviationCompTemplate",
            "DefaultZoomCompTemplate": "ZoomCompTemplate",
            "ToggleCameraCompTemplate": "ZoomCompTemplate",
        }
        base = inlined.get(cls.rsplit("::", 1)[-1])
        inherited = {(cls.rsplit("::", 1)[0] + "::" + base, 0)} if base else set()
        for e in events:
            if e["kind"] not in ("call", "tail call") or e.get("offset") is None:
                continue
            if not re.search(r"C[12]E", e.get("callee_mangled", "")):
                continue
            callee = e["callee"].split("(", 1)[0]
            scope, _, name = callee.rpartition("::")
            if scope in members and scope != cls:
                inherited.add((scope, e["offset"]))
        for base_cls, suboffset in sorted(inherited):
            base = base_cls.rsplit("::", 1)[-1]
            base_ds, leaf_ds = definitions.get(base_cls, []), ds
            leaf_text = " ".join(d["prefix"] + d["body"] for d in leaf_ds)
            if len(base_ds) == len(leaf_ds) == 1:
                base_fields = []
                for f in subfields(members.get(base_cls, []), root):
                    f = dict(f)
                    if f["offset"] is not None:
                        f["offset"] += suboffset
                    if "vector_offset" in f:
                        f["vector_offset"] += suboffset
                    base_fields.append(f)
                for f in array_stores(base_fields, events):
                    # Refuse a changed or passed-by-reference base member; the
                    # base constructor is not proof of the leaf's final value.
                    own_names = {own["name"] for own in members.get(cls, [])}
                    source_reference = re.search(r"\b" + re.escape(f["name"]) + r"\b", leaf_text)
                    if f["name"] in own_names and not re.search(r"\b" + re.escape(base + "::" + f["name"]), leaf_text):
                        source_reference = False  # the leaf declaration hides the base member
                    if (f["offset"] is not None and not source_reference
                            and any(e.get("offset") == f["offset"] for e in events)
                            and not any(own["offset"] == f["offset"] and not own.get("range_only") for own in fields)):
                        fields.append(dict(f, name=base + "::" + f["name"], lookup=f["name"], definition=base_ds[0]))
        output.extend(rows_for(cls, symbol, events, fields, ds, constants, enum_types, allow_implicit_initializers=not instances))
        if cls in layouts and not layouts[cls].startswith("validated"):
            output.append(dict(zip(FIELDS, (cls, "0x%08x" % symbol["address"], "", "", "", "", "layout", "", "", "not established",
                                           layouts[cls], "", "", ""))))
        last_for_class = n == len(inventory) or inventory[n][0] != cls
        if progress and last_for_class and (len(seen_classes) % 10 == 0 or n == len(inventory)):
            compared = {(r["class"], r["member"]) for r in output if r["outcome"] in ("equal", "differs")}
            differs = {(r["class"], r["member"]) for r in output if r["outcome"] == "differs"}
            print("%d classes (%d constructor bodies) inspected; %d members compared; %d differing" % (len(seen_classes), n, len(compared), len(differs)), file=sys.stderr, flush=True)
    known_classes = {cls for cls, _ in inventory}
    vtable_classes = {s["demangled"].removeprefix("vtable for ") for s in image.symbols
                     if s["name"].startswith("_ZTV") and s["name"].endswith("TemplateE")}
    rtti_classes = {s["demangled"].removeprefix("typeinfo for ") for s in image.symbols
                    if s["name"].startswith("_ZTI") and s["name"].endswith("TemplateE")}
    for cls in sorted((vtable_classes | rtti_classes) - known_classes, key=priority) if not instances else ():
        fields = members.get(cls, [])
        output.append(dict(zip(FIELDS, (cls, "", "", "", "", "", "constructor", "", "", "not established",
                                       "RTTI/vtable name without a constructor symbol or unique factory", "", "", ""))))
        for f in fields:
            output.append(dict(zip(FIELDS, (cls, "", f["name"], "0x%x" % f["offset"] if f["offset"] is not None else "", "", "", "member", "", "", "not established",
                                           "constructor has no out-of-line ELF symbol", f["file"] + ":" + str(f["line"]), "", ""))))
    if not instances:
        output.sort(key=lambda r: priority(r["class"]))
    stream = io.StringIO(newline="")
    writer = csv.DictWriter(stream, FIELDS, lineterminator="\n")
    writer.writeheader()
    writer.writerows(output)
    return stream.getvalue()


def opaque_range_rows(cls, symbol, fields, events):
    """Inventory stores into opaque declarations without guessing their types or readers."""
    result = []
    for field in fields:
        if not ((cls, field["name"]) in OPAQUE_MEMBERS
                or re.match(r"^(?:_(?:pad|byte|dword|unknown|field)|m_(?:unresolved|unaccessed|field))", field["name"])
                or re.search(r"padding|opaque", field["name"], re.I)
                or (field["array"] and field["type"] in ("char", "unsigned char"))):
            continue
        start = field["offset"]
        size = constructor_layouts.representation(field["type"], field["array"])
        base = dict(class_name=cls, constructor="0x%08x" % symbol["address"] if symbol else "",
                    member=field["name"], range_start="0x%x" % start if start is not None else "",
                    range_end="0x%x" % (start + size[0]) if start is not None and size else "",
                    store="", offset="", width="", image_value="", kind="", conditional="", loop="",
                    reason="", source=field["file"] + ":" + str(field["line"]))
        if start is None or size is None or symbol is None:
            result.append(dict(base, reason="constructor, offset or extent not established"))
            continue
        matched = False
        for event in events:
            if event["kind"] not in STORE_KINDS:
                continue
            off, width = event.get("offset"), event.get("width")
            bounded = event.get("range_start") is not None
            unbounded = not bounded and (event.get("indexed") or off is None or not width)
            lo, hi = (event["range_start"], event["range_end"]) if bounded else (off, off + width if off is not None and width else None)
            if unbounded or (hi is not None and lo < start + size[0] and start < hi):
                matched = True
                result.append(dict(base, store="0x%08x" % event["address"],
                                   offset="0x%x" % off if off is not None else "", width=width or "",
                                   image_value=bit_text(event.get("value"), width), kind=event["kind"],
                                   conditional=str(event["conditional"]).lower(), loop=str(event["loop"]).lower(),
                                   reason="unbounded object write; intersection not established" if unbounded else
                                   "bounded fill intersects opaque declaration; strided holes and readers require inspection" if bounded else
                                   "store intersects opaque declaration; reader and final value require inspection"))
        if not matched:
            result.append(dict(base, reason="no attributed store into range; callees and other receivers not established"))
    return result


def generate_opaque_ranges(image, root=ROOT, source_data=None):
    """Cover template and instance inventories, including ranges with missing evidence."""
    if hashlib.sha256(image.data).hexdigest() != ELF_SHA256:
        raise ValueError("opaque range inventory requires the recorded original BF2 1.50 ELF")
    members, _ = source_data if source_data is not None else source_inventory(root, include_instances=True)
    members, _ = constructor_layouts.augment(members, image)
    inventory = list(sorted(classes(image).items(), key=lambda item: priority(item[0]))) + instance_classes(image)
    rows = []
    seen = set()
    for cls, symbol in inventory:
        seen.add(cls)
        fields = members.get(cls, [])
        # Discover relevant declarations before extracting a potentially large body.
        if not opaque_range_rows(cls, symbol, fields, []):
            continue
        events = constructor(image, symbol["address"], factory=symbol.get("factory", False))
        rows.extend(opaque_range_rows(cls, symbol, fields, events))
    for cls, fields in sorted(members.items()):
        if cls not in seen and cls.endswith("Template"):
            rows.extend(opaque_range_rows(cls, None, fields, []))
    fields = ("class_name", "constructor", "member", "range_start", "range_end", "store", "offset", "width",
              "image_value", "kind", "conditional", "loop", "reason", "source")
    stream = io.StringIO(newline="")
    writer = csv.DictWriter(stream, fields, lineterminator="\n")
    writer.writeheader()
    writer.writerows(rows)
    return stream.getvalue()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, required=True)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--instances", action="store_true", help="audit world-object constructors instead of template constructors")
    parser.add_argument("--opaque-ranges", action="store_true", help="inventory opaque declarations in both constructor inventories")
    parser.add_argument("--cache", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    image = Image(args.binary)
    # Resolve each original symbol once; instructions and source are still read
    # afresh, including in --check mode. This cache contains no default values.
    image.name = functools.lru_cache(maxsize=None)(image.name)
    if args.opaque_ranges and args.instances:
        parser.error("--opaque-ranges already includes instance classes")
    text = generate_opaque_ranges(image) if args.opaque_ranges else generate(image, cache=args.cache, instances=args.instances)
    output = args.output or ROOT / "docs/tracks/bf2" / ("constructor-opaque-ranges.csv" if args.opaque_ranges else
                                                      "instance-defaults.csv" if args.instances else "template-defaults.csv")
    if args.check:
        if not output.exists() or output.read_text() != text:
            raise SystemExit("constructor comparison table is stale")
        print("constructor comparison table is current")
    else:
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(text)


if __name__ == "__main__":
    main()
