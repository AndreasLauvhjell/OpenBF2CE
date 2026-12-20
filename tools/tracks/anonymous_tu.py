"""[CHOSEN, not recovered] Exact GCC anonymous-namespace source identities."""

import re


# Original encoded paths -> intentional source splits, with their placement basis.
RENAMES = {
    "Memory_CallStack.cpp": (
        "Code/BF2/Memory/Callstack.cpp",
        "Current filename case; ELF anonymous TU key at 0x0804FF10"),
    "Physics_ResponseManager.cpp": (
        "Code/BF2/Physics/ResponsePhysicsManager.cpp",
        "Current class-based filename; original path attested in source and ELF 0x08372AA0"),
    "Game_GameLogic_VoiceMessages_VoiceMessages.cpp": (
        "Code/BF2/Game/GameLogic/VoiceMessages.cpp",
        "Current flattened source directory; ELF TU key at 0x08120470"),
    "Memory_AllocInfoManager.cpp": (
        "Code/BF2/Memory/AllocInfo.cpp",
        "Memory.dll-oriented split; ELF 0x0804F5B0 / PE 0x10001000"),
    "Memory_TraceInfoManager.cpp": (
        "Code/BF2/Memory/MemoryTrace.cpp",
        "Memory.dll-oriented split; ELF 0x08051210 / PE 0x100029D0"),
}

# The Fx list and its anonymous helpers now share the original single TU.
SPLITS = {}


def key(mangled):
    match = re.search(r"_GLOBAL__N_(.*?\.cpp)", mangled)
    return match[1] if match else None


def source(mangled, paths):
    """Resolve the complete encoded path, preserving underscores in filenames."""
    original = key(mangled)
    if original is None:
        return None
    if original in RENAMES:
        destination = RENAMES[original][0]
        return destination if destination in paths else None
    matches = [p for p in paths if p.removeprefix("Code/BF2/").replace("/", "_") == original]
    return matches[0] if len(matches) == 1 else None


def allows(mangled, file, paths):
    original = key(mangled)
    if original in SPLITS:
        return file in SPLITS[original]
    return original is None or source(mangled, paths or [file]) == file


def check(rows, paths):
    """Reject cross-TU source ties, including a definition reused for distinct keys."""
    definitions = {}
    errors = []
    for row in rows:
        original = key(row.get("mangled", ""))
        if original is None or row["status"] not in ("done", "chosen", "stop") or row.get("inferred", 1):
            continue
        if not allows(row["mangled"], row["file"], paths):
            errors.append("0x%08x: %s -> %s" % (row["addr"], original, row["file"]))
        # The matcher's source location identifies the actual definition. Constructor
        # and destructor variants with the same key legitimately share one definition.
        location = re.search(r"(?:address|name|template) (.*?:\d+)", row.get("why", ""))
        if location:
            definitions.setdefault(location[1], set()).add(original)
    for location, keys in definitions.items():
        if len(keys) > 1:
            errors.append(location + " tied to several anonymous TU keys: " + ", ".join(sorted(keys)))
    if errors:
        raise ValueError("anonymous TU tie disagreement: " + "; ".join(errors))
