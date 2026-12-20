"""Mechanical work groups for non-console todo functions.

[CHOSEN, not recovered] inventory only. Groups never change a ledger status.
Expected files are existing source candidates, or an absent original FILE name;
they are not recovered source-placement claims.
"""

import collections
import os
import re
import anonymous_tu

import bf2_evidence as evidence
import srv_ledger as srv

FIELDS = "address,size,symbol,tu,owner,group,expected_file,open_reason".split(",")


def image_view(text, dedicated):
    """Select only literal DEDICATED conditions, preserving lines and other arms.

    This is not a C preprocessor. Unknown expressions are retained, never
    evaluated. Selecting both image views independently avoids adding the brace
    counts of mutually exclusive function prefixes (notably Player.cpp).
    """
    output, stack, active = [], [], True
    for line in text.splitlines(keepends=True):
        directive = re.match(r"\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)", line)
        if directive:
            op, expr = directive.groups()
            expr = re.sub(r"/\*.*?\*/|//.*", "", expr).strip().replace(" ", "")
            if op in ("if", "ifdef", "ifndef"):
                value = (bool(dedicated) if expr in ("DEDICATED", "(DEDICATED)") and op == "if" else
                         not dedicated if expr in ("!DEDICATED", "!(DEDICATED)") and op == "if" else
                         op == "ifdef" if expr == "DEDICATED" and op in ("ifdef", "ifndef") else None)
                stack.append([active, value, value])
                active = active and value is not False
            elif stack and op in ("else", "elif"):
                parent, known, taken = stack[-1]
                if known is None:
                    active = parent
                elif op == "else":
                    active = parent and not taken
                    stack[-1][2] = True
                else:
                    active = parent and not taken
                    if not taken:
                        # Retain every remaining arm when its condition is
                        # unknown, including the final else.
                        stack[-1][1] = None
            elif stack and op == "endif":
                active = stack.pop()[0]
            output.append(line)
        else:
            output.append(line if active else "".join("\n" if c == "\n" else " " for c in line))
    return "".join(output)


def branch_parser(rel, parser):
    """Supplement missing definitions with independently parsed image views."""
    original = parser(rel)
    with open(os.path.join(srv.REPO, rel), errors="replace") as f:
        raw = f.read()
    if not re.search(r"(?m)^\s*#\s*(?:if|ifdef|ifndef)\s+!?\(?DEDICATED\b", raw):
        return original
    code, _ = srv.bl.blank_code(raw)
    if code.count("{") == code.count("}"):
        return original
    # Only add signatures the original parse missed; retain its existing status
    # and frontier decisions, and leave the independent srv pool untouched.
    def identity(d):
        return (tuple(d["namespaces"]), tuple(d["comps"]), d["types"], d["const"])
    definitions = list(original[0])
    seen = {identity(d) for d in definitions}
    for dedicated in (1, 0):
        view = image_view(raw, dedicated)
        extra = srv.bl.parse_file(rel, text=view)[0]
        for d in extra:
            key = identity(d)
            if key not in seen:
                definitions.append(d)
                seen.add(key)
    return definitions, original[1], original[2]


def full_components(definition):
    comps, ns = definition["comps"], definition["namespaces"]
    return comps if comps[:len(ns)] == ns else ns + comps


def anonymous_source(mangled, paths):
    """Decode an anonymous TU key only when its exact encoded path is unique.

    GCC embeds the source path with '/' replaced by '_', followed by a suffix.
    Compare encoded paths instead of replacing every underscore with a slash:
    underscores can also be part of a real file name. No basename fallback.
    """
    return anonymous_tu.source(mangled, paths)


def match_bodies(rows, paths, parser, protected):
    """Resolve exact typed overloads and TU-local anonymous helpers.

    A relocated anonymous namespace needs the same unique current/original TU,
    identical class/member suffix, parameter types and constness. Weak members
    also qualify when GCC's embedded original path uniquely names that exact
    source file. This does not bridge renamed classes or altered signatures.
    The srv pool stays unchanged.
    """
    by_name, basenames = collections.defaultdict(list), collections.Counter(os.path.basename(p) for p in paths)
    for rel in paths:
        for d in parser(rel)[0]:
            by_name[d["comps"][-1]].append(d)
    matched = []
    anonymous_files = {}
    for row in rows:
        if row["status"] != "todo" or row["addr"] in protected or "ConsoleClass" in row["symbol"]:
            continue
        info = row["info"]
        key = re.search(r"_GLOBAL__N_(.*?\.cpp)", row.get("mangled", ""))
        if key and key[1] not in anonymous_files:
            anonymous_files[key[1]] = anonymous_source(row["mangled"], paths)
        attested_file = anonymous_files.get(key[1]) if key else None
        matches = []
        for d in by_name[info["comps"][-1]]:
            if not anonymous_tu.allows(row.get("mangled", ""), d["file"], paths):
                continue
            if d["template"] or d["types"] != info["types"] or d["const"] != info["const"]:
                continue
            exact = full_components(d) == info["comps"]
            local = (not row["weak"] and "{anon}" in info["comps"] and "{anon}" in d["namespaces"] and
                     row["tuname"] == os.path.basename(d["file"]) and basenames[row["tuname"]] == 1 and
                     info["comps"][-len(d["comps"]):] == d["comps"])
            attested_local = (attested_file == d["file"] and "{anon}" in info["comps"] and
                              "{anon}" in d["namespaces"] and
                              info["comps"][info["comps"].index("{anon}") + 1:] == d["comps"])
            if exact or local or attested_local:
                matches.append(d)
        if len(matches) != 1:
            continue
        d = matches[0]
        status = "stop" if srv.bl.frontier_in(d["body"]) else "chosen" if srv.CHOSEN in d["comment"] else "done"
        row.update(status=status, file=d["file"], inferred=0)
        if attested_file == d["file"]:
            row["evidence"] = "anonymous-tu"
        matched.append(row)
    # The independent image views can recover definitions hidden by unmatched
    # braces in mutually exclusive prefixes. Apply the same exact signature
    # rules to those extra definitions, without touching the srv pool.
    import bf2_identity
    matched += bf2_identity.match([r for r in rows if r["addr"] not in protected],
                                  [d for ds in by_name.values() for d in ds], paths, srv.REPO, aliases={})
    return matched


def classify(rows, paths, parser):
    from bf2_memory import OPEN as memory_open
    opened = [r for r in rows if r["status"] == "todo" and "::ConsoleClass" not in r["symbol"]]
    infos = {r["address"]: srv.bl.parse_demangled(r["symbol"].split(" | ")[0]) for r in opened}
    required = {i["comps"][-2] for i in infos.values() if len(i["comps"]) > 1}
    classes, leaves, bodies, basenames = (collections.defaultdict(set) for _ in range(4))
    signatures = collections.defaultdict(list)
    raw_members = collections.defaultdict(set)
    namespaces = set(srv.bl.KNOWN_NAMESPACES)
    wanted = re.compile(r"\b(?:class|struct)\s+(?:[A-Z_][A-Z_0-9]*\s+)?(?:" +
                        "|".join(re.escape(n) for n in sorted(required)) + r")\b")
    for rel in paths:
        basenames[os.path.basename(rel)].add(rel)
        definitions, _, _ = parser(rel)
        for d in definitions:
            namespaces.update(d["namespaces"])
            bodies[d["comps"][-1]].add((tuple(full_components(d)), rel))
            signatures[d["comps"][-1]].append(d)
        with open(os.path.join(srv.REPO, rel), errors="replace") as f:
            raw = f.read()
        # A qualified definition can be visible in text even when the parser
        # cannot establish its surrounding scope. Keep that distinct from an
        # absent member; it is not sufficient evidence to mark a body done.
        code = None
        for m in re.finditer(r"\b(\w+)::(~?\w+)\s*\(", raw):
            if m[1] not in required:
                continue
            if code is None:
                code, _ = srv.bl.blank_code(raw)
            if code[m.start():m.end()] != raw[m.start():m.end()]:
                continue
            end = srv.bl.find_matching(code, m.end() - 1, "(", ")")
            if re.match(r"\s*(?:(?:const|volatile|override|final|noexcept)\s*)*\{", code[end + 1:]):
                raw_members[(m[1], m[2])].add(rel)
        if not wanted.search(raw):
            continue
        for qual, _ in evidence.class_definitions(raw):
            classes[qual].add(rel)
            leaves[qual.split("::")[-1]].add(rel)
    result = []
    for row in opened:
        info = infos[row["address"]]
        comps = info["comps"]
        scope = "::".join(comps[:-1])
        leaf = comps[-2] if len(comps) > 1 else ""
        exact = classes.get(scope, set())
        # A qualified body name is a review candidate, not proof that its
        # overload, signature and linkage scope identify this original row.
        candidates = set()
        for key, rel in bodies.get(comps[-1], set()):
            if list(key) == comps:
                candidates.add(rel)
        known_tu = bool(row["tu"] and "|" not in row["tu"])
        if "operator" in comps[-1]:
            group = "operators and stream helpers"
        elif candidates:
            group = "source body candidates: signature or scope unresolved"
        elif raw_members.get((leaf, comps[-1])):
            group = "raw body candidates: parser or scope unresolved"
        elif exact:
            group = "weak member missing in defined class" if not row["tu"] else "written member missing in defined class"
        elif leaf in leaves:
            group = "class name present in another namespace"
        elif leaf and leaf not in namespaces and leaf != "{anon}":
            group = "class or scope absent from source"
        elif known_tu:
            group = "written helper missing in known TU"
        else:
            group = "helper with unresolved placement"
        expected = row["file"]
        if not expected:
            choices = exact or candidates or raw_members.get((leaf, comps[-1]), set()) or leaves.get(leaf, set()) or basenames.get(row["tu"], set())
            expected = " | ".join(sorted(choices))
        if not expected and known_tu:
            expected = row["tu"] + " (absent)"
        reason = ""
        if group in ("source body candidates: signature or scope unresolved", "raw body candidates: parser or scope unresolved",
                     "class name present in another namespace", "operators and stream helpers"):
            from bf2_identity import canonical_type
            nearby = [d for d in signatures[comps[-1]] if
                      tuple(full_components(d)) == tuple(comps) or d["file"] in expected.split(" | ")]
            # Show the actual signature disagreement rather than implying the
            # method is absent. Candidate signatures do not change status.
            normalized = ",".join(canonical_type(t) for t in info["types"])
            reason = "no unique exact identity; binary (%s)%s" % (normalized, " const" if info["const"] else "")
            if nearby:
                reason += "; source " + " | ".join(sorted({
                    "%s:%d %s(%s)%s%s" % (d["file"], d["line"], "::".join(full_components(d)),
                                           ",".join(canonical_type(t) for t in d["types"]),
                                           " const" if d["const"] else "", " [template]" if d["template"] else "")
                    for d in nearby}))
            elif group.startswith("raw body"):
                reason += "; raw qualified text is not a parsed body (including inherited-member declarations)"
            else:
                reason += "; no parsed body with the required qualified scope/signature or attached ELF address"
        if int(row["address"], 16) in memory_open:
            filename, reason = memory_open[int(row["address"], 16)]
            expected = "Code/BF2/Memory/" + filename
            group = "Memory-image candidate: identity or contract differs"
        if row.get("evidence", "").startswith("open-fact: "):
            reason = row["evidence"].removeprefix("open-fact: ")
        result.append({k: row[k] for k in FIELDS if k not in ("group", "expected_file", "open_reason")})
        result[-1].update(group=group, expected_file=expected, open_reason=reason)
    return sorted(result, key=lambda r: (r["owner"], r["tu"], r["address"]))
