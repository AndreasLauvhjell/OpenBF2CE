"""Report address-cited data names without assigning function-ledger statuses.

[CHOSEN, not recovered] inventory only. nm -C -S names are restricted to exact
ELF .data/.bss symbols in dice::hfe namespaces. A source variable declaration
must cite that exact address in its trailing or immediately attached comment.
Only ordinary single declarators with static storage (or extern declarations)
are supported; forward types, functions, typedefs, using declarations and
automatic locals are excluded. An ambiguous multi-symbol paragraph, a secondary
address or an explicitly approximate citation does not count. A citation reports the
written association, not proof of equal type, storage, initialization or lifetime.
"""

import collections
import os
import re
import subprocess

import srv_ledger as srv

FIELDS = ("address", "original_name", "source_name", "file")


def data_names(elf):
    sections = {s["addr"] for s in elf.syms if s["sec"] in (".data", ".bss")}
    listing = subprocess.run(["nm", "-C", "-S", elf.path], check=True, capture_output=True, text=True).stdout
    names = collections.defaultdict(set)
    for line in listing.splitlines():
        m = re.fullmatch(r"([0-9a-fA-F]+)\s+[0-9a-fA-F]+\s+[bBdD]\s+(.+)", line)
        if m and int(m[1], 16) in sections and m[2].startswith("dice::hfe::"):
            names[int(m[1], 16)].add(m[2])
    return names


def declarations(raw):
    """Yield (name, comment) for ordinary, single-line variable declarations."""
    code, _ = srv.bl.blank_code(raw)
    lines, clean = raw.splitlines(), code.splitlines()
    attached = []
    scopes, head = [], ""
    for original, line in zip(lines, clean):
        if not line.strip():
            if original.lstrip().startswith("//"):
                attached.append(original)
            elif original.strip():
                attached = []
            continue
        m = re.fullmatch(r"\s*(?:[\w:<>*,&]+\s+)+[*&]*([A-Za-z_]\w*)\s*(?:\[[^]]*\])?\s*(?:=[^;]*)?;\s*", line)
        storage = all(s in ("namespace", "transparent") for s in scopes) or re.search(r"\b(?:static|extern)\b", line)
        if m and storage and not re.search(r"\b(?:return|typedef|using|delete|new|class|struct|enum)\b", line) and "(" not in line.split("=", 1)[0]:
            yield m[1], "\n".join(attached + [original[len(line.rstrip()):]])
        attached = []
        for token in re.split(r"([{};])", line):
            if token == "{":
                kind, _ = srv.bl.parse_head(head)
                scopes.append(kind)
                head = ""
            elif token == "}":
                if scopes:
                    scopes.pop()
                head = ""
            elif token == ";":
                head = ""
            else:
                head += token + " "


def report(names, paths, repo):
    rows, cited = set(), set()
    for rel in paths:
        with open(os.path.join(repo, rel), errors="replace") as f:
            raw = f.read()
        for name, comment in declarations(raw):
            associations = set()
            first_address = None
            for m in srv.ADDR_RE.finditer(comment):
                # Explicit foreign-image labels never establish ELF identity.
                before = comment[:m.start()]
                labels = list(re.finditer(r"\b(PE|BF2\.exe|ELF|engine)\b", before, re.I))
                if labels and labels[-1][1].lower() in ("pe", "bf2.exe"):
                    continue
                if re.match(r"(?:-ish|\s*\(approx)", comment[m.end():], re.I):
                    continue
                address = int(m[1], 16)
                if first_address is None:
                    first_address = address
                for original in names.get(address, ()):
                    associations.add((address, original))
            # A paragraph listing several statics does not associate all of
            # their addresses with the next single declarator.
            if len(associations) == 1 and next(iter(associations))[0] == first_address:
                address, original = next(iter(associations))
                cited.add((address, original))
                if original.split("::")[-1] != name:
                    rows.add(("0x%08x" % address, original, name, rel))
    return [dict(zip(FIELDS, r)) for r in sorted(rows)], dict(
        symbols=sum(len(v) for v in names.values()), cited=len(cited),
        renamed=len({(r[0], r[1]) for r in rows}), declarations=len(rows))
