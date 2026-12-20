"""[CHOSEN, not recovered] Compare executed ELF console defaults with source metadata."""
import collections
import functools
from pathlib import Path
import re

BLOCK = re.compile(r'\bBF2_CONSOLE_OBJECT\s*\(\s*"([^"\n]+)"\s*,\s*(\d+)\s*,\s*(\d+)\s*\)')


@functools.lru_cache(maxsize=128)
def blocks(raw):
    from bf2_open import image_view
    from srv_ledger import bl
    view = image_view(raw, True)
    code, _ = bl.blank_code(view)
    return [m for m in BLOCK.finditer(view) if code[m.start():m.start() + 3] == "BF2"]


def source_values(site, raw):
    position = sum(map(len, raw.splitlines(True)[:site.get("instance_line", site["line"]) - 1]))
    preceding = [m for m in blocks(raw) if m.start() < position]
    values = [int(preceding[-1][i]) if preceding else None for i in (2, 3)]
    # Handwritten constructors can set metadata independently of the defaults.
    for n, member in enumerate(("m_access", "m_category")):
        literal = re.search(r'\b' + member + r'\s*=\s*\(*\s*(\d+)\s*\)*\s*;', site.get("expanded", ""))
        if literal:
            values[n] = int(literal[1])
    return tuple(values)


def compare(classes, sites, traces, root):
    """Check bindings and each split file's final defaults in executed ELF order.

    Each split file leaves its original TU's final defaults so the linker's order
    among these files cannot leak a different final access/category.
    """
    if not any(e.get("defaults") for e in classes):
        return {}, []
    at = {(s["file"], s["line"]): s for s in sites}
    raw = {s["file"]: (Path(root) / s["file"]).read_text(errors="replace") for s in sites}
    counts, errors, finals = collections.defaultdict(collections.Counter), [], {}
    for entry in classes:
        file = entry["file"] or entry.get("candidate_file")
        site = at.get((file, entry.get("source_line")))
        expected = entry.get("defaults")
        if not expected:
            continue
        tu = entry["tu"]
        counts[tu]["bindings"] += 1
        if site is None:
            counts[tu]["unlocated"] += 1
            errors.append(f'{tu} {entry["name"]}: no source location for metadata comparison')
            continue
        actual = source_values(site, raw[file])
        # This detects image exclusions, independently of matching a source
        # declaration. The compiled-registry manifest is checked separately by
        # bf2_ledger --registered (including argument shape and list identity).
        counts[tu]["dedicated"] += bool(site.get("dedicated", True))
        if not site.get("dedicated", True) and (entry.get("prefix", "") + "." + entry["name"]).lower() not in (
                "game.lockfps", "game.allowtogglefullscreen"):
            errors.append(f'{file}:{site["line"]} {entry["name"]}: excluded from DEDICATED=1')
        entry["source_defaults"] = actual
        if actual != expected[1:]:
            counts[tu]["mismatches"] += 1
            errors.append(f'{file}:{site["line"]} {entry["name"]}: ELF {expected[1:]}, source {actual}')
        trace = traces.get(entry.get("init"), [])
        if trace:
            final = tuple(trace[-1][1:])
            if file in finals and finals[file] != final:
                raise ValueError("source file combines TUs with different final defaults: " + file)
            finals[file] = final
    for file, expected in sorted(finals.items()):
        declarations = blocks(raw[file])
        actual = ((declarations[-1][1], int(declarations[-1][2]), int(declarations[-1][3]))
                  if declarations else None)
        if actual != expected:
            errors.append(f'{file}: TU-final ELF {expected}, source {actual}')
    return counts, errors
