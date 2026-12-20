"""Supplemental exact source identities shared by the two server inventories.

[CHOSEN, not recovered] bookkeeping. Existing matched statuses are never changed.
Types use the ledger's qualifier normalization, plus only explicit STL defaults
(vector/list allocators, map comparator/allocator, basic string/stream aliases).
Class scope aliases require an actual unique qualified typedef in the source.
An attached ELF/engine address may identify a renamed method only with the same
qualified receiver, parameter types and constness. Anonymous helpers require an
exact encoded TU path or a unique original FILE and identical local suffix.
Neither a familiar class spelling nor similar instructions establish identity.
"""

import collections
import functools
import os
import re
import anonymous_tu

import srv_ledger as srv


@functools.lru_cache(maxsize=None)
def canonical_type(text):
    """Remove only the standard defaults written explicitly by old demanglers."""
    text = text.replace("{anon}::", "")
    # Work from inner templates out, preserving non-default template arguments.
    def expand(value):
        out, pos = "", 0
        while pos < len(value):
            match = re.search(r"\b(\w+)<", value[pos:])
            if not match:
                return out + value[pos:]
            start = pos + match.start()
            opening = pos + match.end() - 1
            end = srv.bl.find_matching(value, opening, "<", ">")
            if end >= len(value):
                return out + value[pos:]
            name = match[1]
            args = [expand(a.strip()) for a in srv.bl.split_top(value[opening + 1:end], ",")]
            if name in ("vector", "list", "deque") and len(args) == 2 and args[1] == "allocator<%s>" % args[0]:
                args.pop()
            elif name == "map" and len(args) == 4 and args[2] == "less<%s>" % args[0] and args[3] in (
                    "allocator<pair<%s const,%s>>" % tuple(args[:2]),
                    "allocator<pair<%sconst,%s>>" % tuple(args[:2]) if args[0].endswith("*") else "",
                    "allocator<pair<const %s,%s>>" % tuple(args[:2])):
                args = args[:2]
            replacement = name + "<" + ",".join(args) + ">"
            if name == "basic_string" and len(args) == 3 and args[1:] == ["char_traits<%s>" % args[0], "allocator<%s>" % args[0]]:
                replacement = {"char": "string", "wchar_t": "wstring"}.get(args[0], replacement)
            elif name in ("basic_istream", "basic_ostream") and len(args) == 2 and args[1] == "char_traits<%s>" % args[0]:
                replacement = {"char": name[6:], "wchar_t": "w" + name[6:]}.get(args[0], replacement)
            out += value[pos:start] + replacement
            pos = end + 1
        return out
    text = expand(text)
    text = re.sub(r"^(\w[\w<>,]*)\s*const([*&])", r"const \1\2", text)
    return text


def components(d):
    ns, comps = d["namespaces"], d["comps"]
    return tuple(comps if comps[:len(ns)] == ns else ns + comps)


def scope_aliases(paths, repo):
    """Read qualified, non-template typedefs without assuming their namespace."""
    candidates = collections.defaultdict(set)
    for rel in paths:
        if not os.path.isfile(os.path.join(repo, rel)):
            continue
        with open(os.path.join(repo, rel), errors="replace") as f:
            raw = f.read()
        if "typedef" not in raw:
            continue
        code, _ = srv.bl.blank_code(raw)
        matches = [m for m in re.finditer(r"\btypedef\s+([\w:]+)\s+(\w+)\s*;", code) if "::" in m[1]]
        if not matches:
            continue
        aliases = {}
        for n, m in reversed(list(enumerate(matches))):
            token = "__ledger_alias_%d" % n
            aliases[token] = (m[1], m[2])
            code = code[:m.start()] + "void " + token + "() {}" + code[m.end():]
        for d in srv.bl.parse_file(rel, text=code)[0]:
            if d["comps"][-1] not in aliases:
                continue
            target, name = aliases[d["comps"][-1]]
            scope = components(d)[:-1]
            # Only explicitly qualified targets establish class scope identity.
            if "::" in target:
                dest = tuple(target.lstrip(":").split("::"))
                if not target.startswith("::") and dest[0] not in ("std", "dice"):
                    dest = scope + dest
                candidates[scope + (name,)].add(dest)
    return {k: next(iter(v)) for k, v in candidates.items() if len(v) == 1}


def citations(comment):
    """Accept attached ELF or engine citations, excluding PE and data addresses."""
    result = set()
    for line in comment.splitlines():
        for m in re.finditer(r"(?<![+\w])(?:0x)?(0?8[0-9A-Fa-f]{6})\b", line):
            before = line[:m.start()]
            labels = list(re.finditer(r"\b(ELF|engine|PE|BF2\.exe|Memory\.dll|RendDX9\.dll)\b", before, re.I))
            if (labels and labels[-1][1].lower() in ("elf", "engine") and
                    not srv.ADDR_EXCLUDE_RE.search(before[max(0, len(before) - 24):])):
                result.add(int(m[1], 16))
    return result


def match(rows, definitions, paths, repo, aliases=None):
    """Tie unique typed definitions, explicit class aliases and cited renames."""
    aliases = scope_aliases(paths, repo) if aliases is None else aliases
    python_header = os.path.join(repo, "Code/BF2/External/python-embedded/py-src-2.3.4/Include/object.h")
    python_object_alias = False
    if os.path.isfile(python_header):
        with open(python_header, errors="replace") as f:
            python_object_alias = bool(re.search(r"typedef\s+struct\s+_object\s*\{[^{}]*\}\s*PyObject\s*;", f.read()))
    by_leaf = collections.defaultdict(list)
    by_address = collections.defaultdict(list)
    basenames = collections.Counter(os.path.basename(p) for p in paths)
    for d in definitions:
        if d["template"] and not d.get("specialization"):
            continue
        by_leaf[d["comps"][-1]].append(d)
        for address in citations(d["comment"]):
            by_address[address].append(d)

    def resolve(scope):
        for n in range(len(scope), 0, -1):
            if scope[:n] in aliases:
                return aliases[scope[:n]] + scope[n:]
        return scope

    matched = []
    for row in rows:
        if row["status"] != "todo" or row["info"]["thunk"] or "ConsoleClass" in row["symbol"]:
            continue
        info = row["info"]
        orig = tuple(info["comps"])
        if orig[0] in ("std", "__gnu_cxx", "__cxxabiv1"):
            continue
        types = tuple(canonical_type(t) for t in info["types"])
        hits = {}
        for d in by_leaf[orig[-1]] + by_address[row["addr"]]:
            if not anonymous_tu.allows(row.get("mangled", ""), d["file"], paths):
                continue
            if d.get("specialization"):
                # A concrete specialization must name exactly the original
                # arguments; parameter shape or a citation cannot replace them.
                original_leaf = srv.bl.split_top(info["qual"], "::")[-1]
                source_leaf = srv.bl.split_top(d["specialization"], "::")[-1]
                if canonical_type(original_leaf) != canonical_type(source_leaf):
                    continue
            source_types = tuple(canonical_type(t) for t in d["types"])
            python_alias = python_object_alias and components(d)[:3] == ("dice", "hfe", "python")
            if python_alias:
                source_types = tuple(re.sub(r"\bPyObject\b", "_object", t) for t in source_types)
            if d["const"] != info["const"] or source_types != types:
                continue
            current = components(d)
            rule = None
            if resolve(current) == resolve(orig):
                rule = ("typedef-signature" if python_alias and source_types != tuple(canonical_type(t) for t in d["types"]) else
                        "typed-identity" if current == orig else "typedef-scope")
            elif "{anon}" in orig and "{anon}" in current and orig[orig.index("{anon}") + 1:] == current[current.index("{anon}") + 1:]:
                from bf2_open import anonymous_source
                path = anonymous_source(row.get("mangled", ""), paths)
                local = row.get("tuname") == os.path.basename(d["file"]) and basenames[os.path.basename(d["file"])] == 1
                if path == d["file"] or (not row.get("weak", True) and local):
                    rule = "anonymous-identity"
            if row["addr"] in citations(d["comment"]) and resolve(current[:-1]) == resolve(orig[:-1]):
                rule = "cited-identity"
            if rule:
                hits[(d["file"], d["line"])] = (d, rule)
        if len(hits) != 1:
            continue
        d, rule = next(iter(hits.values()))
        row.update(file=d["file"], inferred=0, evidence=rule,
                   why="name %s:%d (%s)" % (d["file"], d["line"], rule),
                   status="stop" if srv.bl.frontier_in(d["body"]) else "chosen" if srv.CHOSEN in d["comment"] else "done")
        matched.append(row)
    return matched
