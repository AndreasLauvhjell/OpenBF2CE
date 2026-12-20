#!/usr/bin/env python3
"""Join native dedicated library helpers to the original call-site inventory.

[CHOSEN, not recovered] This checks width selection and mapping coverage, not
whole-function equivalence. The ordinal counts a library function's helper
tokens in one source file, including inactive arms, so unrelated line edits do
not change its identity. Multiple records express inlining and image copies.

Failures: a live inventory row whose source site uses a stored-width helper or
stores the extended result at once; a stored row whose source site keeps the
extended result past the store; an active helper without a mapping, a mapping
without an inventory row, an inventory call without an active source site;
with --binary, a built dedicated image that imports a prohibited maths function.
Source host references are early warnings; preprocessed dedicated calls fail,
including calls folded to constants before the binary import check. Mapping rows
without an address are listed (UNMAPPED) and must name an unreached definition.
"""
import argparse
from collections import Counter, defaultdict
import csv
from pathlib import Path
import re
import subprocess
import hashlib
import json

from extended_narrowing import conversions, warnings as conversion_warnings, template_instantiation_sites
from library_image_facts import derive, FIELDS as FACT_FIELDS

ROOT = Path(__file__).resolve().parents[2]
HELPER = re.compile(r"\b(?:bf2x87::)?lib(Sinf|Cosf|Tanf|Asinf|Acosf|Atanf|Atan2f|Powf|Expf|Logf|Log10f|Sin|Cos|Acos|Log)(StoredDouble|StoredFloat|Stored)?\b")
# Library-dependent functions in every spelling a source can call: bare, global,
# std::, __builtin_, float and long double suffixes; a call or an address taken.
BLANK = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', re.S)
FIELDS = "file,library_function,ordinal,image,call_address,note".split(",")
SUPPORTED = {"sinf", "cosf", "tanf", "asinf", "acosf", "atanf", "atan2f", "powf", "expf", "logf", "log10f",
             "sin", "cos", "acos", "log"}
# Host imports a dedicated image must not have: every function whose result
# depends on the library implementation. Exact functions (floor, ceil, sqrt,
# fmod, modf, finite) are library-independent and stay host calls.
# Every math-library function a built image can import, by base name (C99/C11
# <math.h> and <complex.h>, glibc and Darwin entry points). An import whose base
# name is listed here fails unless it is in ALLOWED_IMPORTS.
MATH_BASES = {
    "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "sinh", "cosh", "tanh", "asinh", "acosh", "atanh",
    "exp", "exp2", "exp10", "expm1", "log", "log2", "log10", "log1p", "logb", "pow", "hypot", "cbrt",
    "erf", "erfc", "tgamma", "lgamma", "gamma", "j0", "j1", "jn", "y0", "y1", "yn",
    "sincos", "sincospi", "sinpi", "cospi", "tanpi", "powr", "rsqrt",
    "sqrt", "floor", "ceil", "trunc", "round", "lround", "llround", "rint", "lrint", "llrint", "nearbyint",
    "fmod", "remainder", "remquo", "modf", "frexp", "ldexp", "scalbn", "scalbln", "ilogb", "fabs",
    "copysign", "fmin", "fmax", "fdim", "fma", "nan", "nextafter", "nexttoward",
    "cexp", "cexp2", "cexp10", "clog", "clog2", "clog10", "cpow", "csin", "ccos", "ctan", "casin", "cacos", "catan", "csinh", "ccosh", "ctanh",
    "casinh", "cacosh", "catanh", "csqrt", "cabs", "carg", "cproj", "creal", "cimag", "conj",
    "finite", "isfinite", "isinf", "isnan", "signbit",
}
# Exact or correctly rounded by IEEE 754 in every implementation: the result does
# not depend on the library.
ALLOWED_IMPORTS = {
    "sqrt": "correctly rounded square root", "floor": "exact", "ceil": "exact", "trunc": "exact (integer helper)",
    "round": "exact", "lround": "exact", "llround": "exact", "rint": "exact in the current rounding mode",
    "lrint": "exact in the current rounding mode", "llrint": "exact in the current rounding mode",
    "nearbyint": "exact in the current rounding mode", "fmod": "exact remainder", "remainder": "exact remainder",
    "remquo": "exact remainder", "modf": "exact split", "frexp": "exact", "ldexp": "exact up to range",
    "scalbn": "exact up to range", "scalbln": "exact up to range", "ilogb": "exact", "logb": "exact",
    "fabs": "exact", "copysign": "exact", "fmin": "exact", "fmax": "exact", "fdim": "correctly rounded",
    "fma": "correctly rounded", "nan": "constant", "nextafter": "exact", "nexttoward": "exact",
    "creal": "exact component", "cimag": "exact component", "conj": "exact sign change",
    "finite": "exact classification", "isfinite": "exact classification", "isinf": "exact classification",
    "isnan": "exact classification", "signbit": "exact classification",
}

_FUNCTIONS = (r"(?:" + "|".join(sorted(MATH_BASES - ALLOWED_IMPORTS.keys() | {"polar"},
                                       key=lambda name: (-len(name), name))) +
              r")(?:f128x|f128|f64x|f64|f32x|f32|f16|f|l|q)?")
# References include macro expansions, namespace aliases and function pointers.
HOST = re.compile(r"(?<![\w.>:])(?!(?:renddx9abi|swiffplayerabi)::)"
                  r"(?:(?:[A-Za-z_]\w*\s*::\s*)|::\s*)*(?:__builtin_)?"
                  r"(_{0,2}" + _FUNCTIONS + r"(?:_finite|_stret|_r)*|(?:sin|cos|atan)Value)\b(?=\s*(?:\(|;|$))")

NONMATH_TRACE_LOGS = {
    "grenade_trace::log": "object/tag/format diagnostic sink; not the unary math function",
    "tv_missile_trace::log": "object/tag/format diagnostic sink; not the unary math function",
}


def host_reference(code, match):
    """Disambiguate known non-math calls without exempting their enclosing code."""
    if DEFINITION.search(code[:match.start()]):
        return False
    suffix = code[match.end():].lstrip()
    # Every prohibited math function takes at least one argument. In particular,
    # Ext::exp() reads its exponent; it is not the exponential function.
    if re.match(r"\(\s*\)", suffix):
        return False
    qualified = re.sub(r"\s+", "", match[0]).lstrip(":")
    if suffix.startswith("(") and any(qualified == name or qualified.endswith("::" + name)
                                      for name in NONMATH_TRACE_LOGS):
        depth = 0
        commas = 0
        for character in suffix[1:]:
            if character in "([{<": depth += 1
            elif character in ")]}>":
                if not depth: break
                depth -= 1
            elif character == "," and not depth: commas += 1
        if commas >= 2:  # C/complex log is unary; these sinks have three fixed inputs.
            return False
    return True


def import_base(name):
    """The math base name of an imported symbol, or None."""
    name = name.split("@", 1)[0].lstrip("_")
    name = re.sub(r"(?:_finite|_stret|_r)+$", "", name)
    if name in MATH_BASES:
        return name
    for suffix in ("f128x", "f128", "f64x", "f64", "f32x", "f32", "f16", "f", "l", "q"):
        if name.endswith(suffix) and name[:-len(suffix)] in MATH_BASES:
            return name[:-len(suffix)]
    return None


# The text view cannot resolve all build macros in these files. These directories
# DO compile into the dedicated engine. --compile-commands checks their actual
# preprocessed arms; --binary checks all imports, including Platform helpers.
# "definition" files define an unrelated method named log.
ALLOWED_HOST_FILES = {
    "Code/BF2/Game/Objects/Projectiles/GrenadeTrace.h": "definition",
    "Code/BF2/Game/Objects/Projectiles/TVMissileTrace.h": "definition",
    "Code/BF2/Game/VoipClient/VoipClient.cpp": "client",
    "Code/BF2/Game/VoipClient/VoipFakeDevice.cpp": "client",
}
ALLOWED_HOST_DIRECTORIES = {
    "Code/BF2/Geom/": "preprocessed and binary checks",
    "Code/BF2/GeomMisc/": "preprocessed and binary checks",
    "Code/BF2/RendDX9/": "preprocessed and binary checks",
    "Code/BF2/RendMisc/": "preprocessed and binary checks",
    "Code/BF2/Sound/SoundEngine/": "preprocessed and binary checks",
}


def allowed_host_file(relative):
    if relative in ALLOWED_HOST_FILES:
        return ALLOWED_HOST_FILES[relative]
    for prefix, reason in ALLOWED_HOST_DIRECTORIES.items():
        if relative.startswith(prefix):
            return reason
    return None


def blank(text):
    return BLANK.sub(lambda m: "".join("\n" if c == "\n" else " " for c in m[0]), text)


def native_view(text):
    # unifdef -b emits one blank for a removed logical directive, including a
    # continued directive. Keep its physical line count for source-site joins.
    text = re.sub(r'^[ \t]*#(?:if|ifdef|ifndef|elif)\b[^\n]*\\\n(?:[^\n]*\\\n)*[^\n]*',
                  lambda m: m[0].replace('\\\n', ' ') + '\n' * m[0].count('\n'),
                  text, flags=re.M)
    args = ["unifdef", "-k", "-b", "-DDEDICATED=1", "-U_MSC_VER", "-U_WIN32", "-U_M_X64",
            "-D__APPLE__=1", "-DBF2_NATIVE_X87=1", "-DBF2X87_NATIVE_EXTENDED=1"]
    result = subprocess.run(args, input=text, text=True, capture_output=True)
    if result.returncode not in (0, 1):
        raise ValueError(result.stderr)
    return blank(result.stdout).splitlines()


def function_lines(text, name):
    """Line extent of a named inline definition, including nested braces."""
    code = blank(text)
    result = set()
    for match in re.finditer(r"\b" + re.escape(name) + r"\s*\([^;{}]*\)\s*\{", code):
        start = code.index("{", match.start())
        depth = 1
        end = start + 1
        while depth and end < len(code):
            depth += (code[end] == "{") - (code[end] == "}")
            end += 1
        result.update(range(code.count("\n", 0, start) + 1, code.count("\n", 0, end) + 2))
    return result


def sites(path, root=ROOT):
    text = path.read_text()
    code = blank(text)
    matches = list(HELPER.finditer(code))
    if not matches:
        return []
    view = native_view(text)
    functions = source_functions("\n".join(view))
    counts = Counter()
    found = []
    for match in matches:
        name, suffix = match.groups()
        function = name.lower()
        counts[function] += 1
        line = code.count("\n", 0, match.start()) + 1
        active = line <= len(view) and bool(re.search(r"\blib" + name + (suffix or "") + r"\b", view[line - 1]))
        found.append(dict(file=path.relative_to(root).as_posix(), library_function=function,
                          ordinal=str(counts[function]), helper="lib" + name + (suffix or ""),
                          suffix=suffix or "", line=line, active=active,
                          source_function=next((name for start, end, name in reversed(functions)
                                                if start <= line <= end), ""),
                          immediate_store=immediate_store(code[:match.start()], code[call_end(code, match.end()):])))
    return found


def source_functions(code):
    """Named definition extents, independent of call ordinals and their citations.

    The lexical check deliberately refuses an unknown context rather than
    claiming to parse all C++. Lambdas retain their enclosing named function.
    """
    pattern = re.compile(r"\b((?:[A-Za-z_]\w*::)*~?[A-Za-z_]\w*)\s*\([^;{}]*\)\s*"
                         r"(?:const\s*)?(?:noexcept\s*)?(?:->\s*[^;{}]+)?\{")
    result = []
    for match in pattern.finditer(code):
        if match[1] in {"if", "for", "while", "switch", "catch"}:
            continue
        start = code.index("{", match.start())
        depth, end = 1, start + 1
        while depth and end < len(code):
            depth += (code[end] == "{") - (code[end] == "}")
            end += 1
        result.append((code.count("\n", 0, start) + 1, code.count("\n", 0, end) + 1, match[1]))
    return result


def call_end(code, position):
    """Index just past the helper call's balanced argument list (position if there is none)."""
    start = position
    while start < len(code) and code[start].isspace():
        start += 1
    if start >= len(code) or code[start] != "(":
        return position
    depth = 0
    for index in range(start, len(code)):
        depth += (code[index] == "(") - (code[index] == ")")
        if depth == 0:
            return index + 1
    return len(code)


def immediate_store(prefix, suffix=")"):
    """Width of a store applied to the helper's result before any other operation, else None.

    Recognised: store(...), storeDouble(...), static_cast<float|double>(...),
    float(...)/double(...) around the call alone, and a float or double
    declaration initialised by the call alone."""
    rest = suffix.lstrip()
    # Identity carriers do not consume the live result. Do not let wrapping a
    # call in wide() hide the same premature store from the join.
    identity = re.compile(r"\b(?:bf2x87::)?wide\s*\(\s*$")
    while rest.startswith(")"):
        wrapper = identity.search(prefix)
        if not wrapper:
            break
        prefix = prefix[:wrapper.start()]
        rest = rest[1:].lstrip()
    match = re.search(r"(?:\b(?:bf2x87::)?(store|storeDouble)\s*\(|static_cast<\s*(float|double)\s*>\s*\(|"
                      r"(?<![\w:])(float|double)\s*\()\s*$", prefix)
    if match and rest.startswith(")"):
        return match[2] or match[3] or ("double" if match[1] == "storeDouble" else "float")
    match = re.search(r"\b(float|double)\s+[A-Za-z_]\w*\s*=\s*$", prefix)
    if match and rest.startswith(";"):
        return match[1]
    declaration = re.search(r"\b(?:Real|LibraryReal|auto)\s+([A-Za-z_]\w*)\s*=\s*$", prefix)
    if declaration and rest.startswith(";"):
        name = declaration[1]
        following = rest[1:]
        first_use = re.search(r"\b" + re.escape(name) + r"\b", following)
        if first_use:
            # FSTS can publish a float copy while the carrier is still consumed
            # live afterwards. Only a carrier discarded after its store is an
            # immediate narrowing; no arithmetic path is inferred here.
            remainder = following[first_use.end():].split("}", 1)[0]
            if re.search(r"\b" + re.escape(name) + r"\b", remainder):
                return None
            return immediate_store(following[:first_use.start()], following[first_use.end():])
    return None


def width_error(site, row):
    consumption = row["consumption_class"].split("; ")
    live = any(item.startswith("live-") for item in consumption)
    if live and site["suffix"]:
        return "live inventory result uses " + site["helper"]
    if live and site.get("immediate_store"):
        return "live inventory result is stored as " + site["immediate_store"] + " at once"
    if not live and consumption == ["stored-float"]:
        expected = "Stored" if site["library_function"].endswith("f") else "StoredFloat"
        if (site["suffix"] and site["suffix"] != expected) or (not site["suffix"] and site.get("immediate_store") != "float"):
            return "binary32 inventory store requires the stored-float helper"
    if not live and consumption == ["stored-double"]:
        expected = "StoredDouble" if site["library_function"].endswith("f") else "Stored"
        if (site["suffix"] and site["suffix"] != expected) or (not site["suffix"] and site.get("immediate_store") != "double"):
            return "binary64 inventory store requires the stored-double helper"
    return None


STORED_FIRST = re.compile(r"^stored-first: ([0-9A-Fa-f]{8}) (fsts|fstps|fstl|fstpl)\b")


def stored_first_problem(note, call_address, facts=()):
    """An immediate store must be the first result read in this call's function."""
    match = STORED_FIRST.match(note)
    if not match:
        return "note does not name a store"
    if match[2] in ("fsts", "fstl"):
        return "a non-popping store does not retire the live result"
    address = int(match[1], 16)
    if re.search(r"\bafter\s+(?:0[xX])?[0-9A-Fa-f]{6,8}\b", note, re.I):
        return "an after anchor cannot replace the library call"
    if not facts:
        return "call has no image-derived first-consumer fact"
    for fact in facts:
        start, end = int(fact["function_address"], 16), int(fact["function_end"], 16)
        if not start <= int(call_address, 16) < address < end:
            return f"store address {match[1]} is outside the call's function or does not follow it"
        if int(fact["first_address"], 16) != address or fact["first_operation"] != match[2]:
            return f'first consumer is {fact["first_address"]} {fact["first_operation"]}, not {match[1]} {match[2]}'
    return None


def audit(inventory, mapping, source_sites, notices=None, facts=None):
    """Join source sites, mapping and inventory. Returns (errors, covered inventory identities).

    A live row whose source stores the extended result at once is accepted only
    when its mapping note starts with "stored-first: <address> <store>", naming
    the image's first instruction on the result; such rows go to notices."""
    rows = {(r["image"], r["call_address"].lower()): r for r in inventory}
    if facts is None:
        facts = read_table(ROOT / "docs/tracks/bf2/library-first-consumers.csv")
    by_call = defaultdict(list)
    for fact in facts:
        by_call[(fact["image"], fact["call_address"].lower())].append(fact)
    mapped = defaultdict(list)
    errors = []
    for row in mapping:
        key = (row["file"], row["library_function"], row["ordinal"])
        mapped[key].append(row)
    source_keys = set()
    covered = set()
    for site in source_sites:
        key = (site["file"], site["library_function"], site["ordinal"])
        source_keys.add(key)
        label = f'{site["file"]}:{site["line"]} {site["helper"]} ordinal={site["ordinal"]}'
        if not site["active"]:
            continue
        entries = mapped.get(key, [])
        if not entries:
            errors.append(label + ": no source mapping")
        for entry in entries:
            if not entry["image"] and not entry["call_address"] and entry["note"].startswith("unreached-definition:"):
                continue
            identity = (entry["image"], entry["call_address"].lower())
            original = rows.get(identity)
            if original is None:
                errors.append(label + ": mapping has no inventory row " + str(identity))
                continue
            covered.add(identity)
            if original["library_function"] != site["library_function"]:
                errors.append(label + ": inventory library function differs")
            first = None
            if entry["note"].startswith("stored-first:"):
                first = stored_first_problem(entry["note"], identity[1], by_call[identity])
                if first:
                    errors.append(label + f': {identity[0]} {identity[1]}: stored-first: ' + first)
            problem = width_error(site, original)
            if problem and problem.startswith("live inventory result is stored") and entry["note"].startswith("stored-first:"):
                if not first:
                    width = "float" if STORED_FIRST.match(entry["note"])[2] == "fstps" else "double"
                    if site["immediate_store"] != width:
                        errors.append(label + f": first image store is {width}, source stores {site['immediate_store']}")
                    elif notices is not None:
                        notices.append(f'STORED-FIRST {label}: {identity[0]} {identity[1]}: {entry["note"]}')
                continue
            if problem:
                errors.append(label + f': {identity[0]} {identity[1]}: ' + problem)
    for key in mapped.keys() - source_keys:
        errors.append("stale source mapping: " + str(key))
    for identity, row in rows.items():
        if row["library_function"] in SUPPORTED and identity not in covered:
            errors.append("inventory call has no active source mapping: " + str(identity))
    return errors, covered


CALL_CITATION = re.compile(r"\bELF calls? ((?:0x)?[0-9A-Fa-f]{8}(?:\s*/\s*(?:0x)?[0-9A-Fa-f]{8})*)\b")

# Named source helpers representing inlined image bodies. These relations are
# independent of helper ordinals and call citations: moving both together must
# not change which original function a source definition represents.
INLINE_SOURCE_FUNCTIONS = {
    ("Game/Objects/Fx/EffectBundle.cpp", "sampleValue"): {"EffectBundle::EffectBundle", "EffectBundleTemplate::addBundleInstances"},
    ("Game/Objects/Fx/Emitter.cpp", "sampleDistribution"): {"Emitter::calcInvItensity", "Emitter::handleMessage"},
    ("Game/Objects/Fx/Particle.cpp", "sampleDistribution"): {"Particle::Particle", "Particle::init"},
    ("Game/Objects/Fx/ParticleTemplate.cpp", "randomNormalExtended"): {"Random::getNormal"},
    ("Game/Objects/Game/AmbientEffectArea.cpp", "ambientLifetimeSample"): {"AmbientEffectArea::playEffect"},
    ("Game/Objects/Game/AntennaArithmetic.h", "target"): {"AntennaObject::handleVisualUpdate"},
    ("Game/Objects/Game/EnginePhysics.inl", ""): {"Engine::updatePhysics"}, # included function-body fragment
    ("Game/Objects/Game/LibrarySiteArithmetic.h", "ropeYaw"): {"GrapplingHookRope::checkForEntry", "GrapplingHookRope::findAttachAngle"},
    ("Game/Objects/Game/MissionArithmetic.h", "angle"): {"TurnableRemoteControlledObject::initMission", "TurnableRemoteControlledObject::updateMission"},
    ("Game/Objects/Game/TriggerArithmetic.h", "chance"): {"Trigger::handleTrigger"},
    ("Game/Objects/Game/UAVVehicleMath.h", "turnRateELF"): {"UAVVehicleManager::initUAVVehicle"},
    ("Game/Objects/Projectiles/GenericProjectile.cpp", "sampleRandomDistribution"): {"GenericProjectile::activate", "GenericProjectile::getTimeToLive", "GenericProjectile::penetrate", "GenericProjectile::ricochet"},
    ("Game/Objects/Projectiles/ProjectileCompTemplates.h", "getMaxStickAngleDegrees"): {"ConsoleClass628::executeObjectMethod"},
    ("Game/Objects/Weapons/DeviationComponents/TargetDeviationComp.cpp", "targetPositionOffsets"): {"TargetDeviationComp::deviatePosition"},
    ("Game/Objects/Weapons/RecoilComponents/SoldierBasedRecoilComp.cpp", "sampleDistribution"): {"SoldierBasedRecoilComp::calcRecoil"},
    ("IO/NormalVectorArithmetic.h", "decode"): {"BitStream::readNormalVector", "BitStream::shrinkNormalVector"},
    ("Math/Polynom.h", "complexPow"): {"std::pow<float>"},
    ("Physics/HeightmapClusterEditable.cpp", "brushWeight"): {"HeightmapClusterEditable::modifyHeight", "HeightmapClusterEditable::setHeight", "HeightmapClusterEditable::smooth"},
    ("Physics/PlayerControlMotionArithmetic.h", "angle"): {"PlayerControlObject::regulateInput"},
    ("Physics/SoldierPoseArithmetic.h", "lookAngle"): {"Soldier::updateThirdPersonAnimations"},
    ("Physics/WingArithmetic.h", "libraryAsin"): {"calculateLift"},
}


def source_function_errors(inventory, mapping, source_sites, facts):
    """Tie a cited callee and enclosing image function to its source definition."""
    originals = {(r["image"], int(r["call_address"], 16)): r for r in inventory}
    saved = {(r["image"], int(r["call_address"], 16)): r for r in facts}
    sources = {(s["file"], s["library_function"], s["ordinal"]): s for s in source_sites if s["active"]}
    errors = []
    for entry in mapping:
        if not entry["call_address"]:
            continue
        key = entry["file"], entry["library_function"], entry["ordinal"]
        source = sources.get(key)
        identity = entry["image"], int(entry["call_address"], 16)
        original, fact = originals.get(identity), saved.get(identity)
        if not source or not original or not fact:
            continue # coverage and fact_errors report missing rows
        expected = (original.get("enclosing_function") or original["caller"]).replace("(anonymous namespace)::", "").split("(", 1)[0]
        actual = source.get("source_function", "")
        aliases = INLINE_SOURCE_FUNCTIONS.get((entry["file"].removeprefix("Code/BF2/"), actual), set())
        names = {actual} if actual else set()
        names.update(aliases)
        function_ok = any(expected == name or expected.endswith("::" + name) or
                          (name.startswith("std::") and expected.endswith(" " + name)) for name in names)
        if (not function_ok or fact["library_function"] != source["library_function"] or
                int(fact["function_address"], 16) != int(original.get("enclosing_function_address") or original["caller_address"], 16)):
            errors.append(f'{entry["file"]}:{source["line"]}: source function {actual or "<unknown>"} '
                          f'does not identify image function {expected} / {entry["call_address"]}')
    return errors


def citation_check(mapping, source_sites, root=ROOT):
    """Require exact call citations on the helper line or immediately above it.

    Every mapped image copy must be cited. Broad ranges and nearby addresses do
    not identify a call, including within an order-exempt group.
    """
    rows = defaultdict(list)
    for entry in mapping:
        if entry["call_address"]:
            rows[(entry["file"], entry["library_function"], entry["ordinal"])].append(int(entry["call_address"], 16))
    errors, tied, uncorroborated, uncited = [], 0, 0, 0
    tied_keys = set()
    texts = {}
    for site in source_sites:
        key = (site["file"], site["library_function"], site["ordinal"])
        if not site["active"] or key not in rows:
            continue
        if site["file"] not in texts:
            texts[site["file"]] = (root / site["file"]).read_text().split("\n")
        current = texts[site["file"]][site["line"] - 1]
        window = current if CALL_CITATION.search(current) else "\n".join(
            texts[site["file"]][max(0, site["line"] - 2):site["line"]])
        addresses = {int(a, 16) for group in CALL_CITATION.findall(window)
                     for a in re.split(r"\s*/\s*", group.replace("0x", ""))}
        if not addresses:
            uncited += 1
            errors.append(f'{site["file"]}:{site["line"]}: missing exact ELF call citation for {site["helper"]} ordinal={site["ordinal"]}')
            continue
        if set(rows[key]) <= addresses:
            tied += 1
            tied_keys.add(key)
            continue
        others = [(other, address) for other, calls in rows.items()
                  if other[:2] == key[:2] and other != key for address in calls if address in addresses]
        if others:
            errors.append(f'{site["file"]}:{site["line"]} {site["helper"]} ordinal={site["ordinal"]}: '
                          f'the cited ELF addresses belong to ordinal {others[0][0][2]} ({others[0][1]:08X})')
        else:
            uncorroborated += 1
            errors.append(f'{site["file"]}:{site["line"]}: ELF call citation does not identify every mapped call')
    return errors, tied, uncorroborated, uncited, tied_keys


def fact_errors(inventory, facts):
    """Check saved call identity and function membership without original images."""
    rows = {(r["image"], int(r["call_address"], 16)): r for r in inventory}
    seen, errors = set(), []
    for fact in facts:
        key = fact["image"], int(fact["call_address"], 16)
        original = rows.get(key)
        if original is None or original["library_function"] != fact["library_function"]:
            errors.append(f"image fact has no matching library call: {key}")
            continue
        seen.add(key)
        start, end = int(fact["function_address"], 16), int(fact["function_end"], 16)
        expected = int(original["enclosing_function_address"] or original["caller_address"], 16)
        if start != expected or not start <= key[1] < end or not start <= int(fact["first_address"], 16) < end:
            errors.append(f"image fact function membership differs: {key}")
    errors.extend(f"library call has no image fact: {key}" for key in sorted(rows.keys() - seen))
    return errors


def order_check(inventory, mapping, tied_keys):
    """Within one image function, ordinal order follows call address order.

    An inversion is accepted when both sites are tied to their own cited ELF
    addresses or one map row's note starts with "order:" (block placement checked
    against the image); any other inversion is a probable ordinal swap."""
    rows = {(r["image"], r["call_address"].lower()): r for r in inventory}
    groups = defaultdict(dict)
    notes = {}
    for entry in mapping:
        if not entry["call_address"]:
            continue
        original = rows.get((entry["image"], entry["call_address"].lower()))
        if original is None:
            continue
        function = original["enclosing_function_address"] or original["caller_address"]
        key = (entry["file"], entry["library_function"], entry["ordinal"])
        group = groups[(entry["file"], entry["library_function"], entry["image"], function)]
        group[key] = min(group.get(key, 1 << 40), int(entry["call_address"], 16))
        notes[key] = notes.get(key, False) or entry["note"].startswith("order:")
    errors, inversions = [], 0
    for group in groups.values():
        keys = sorted(group, key=lambda key: int(key[2]))
        for index, first in enumerate(keys):
            for second in keys[index + 1:]:
                if group[first] < group[second]:
                    continue
                inversions += 1
                if (first in tied_keys and second in tied_keys) or notes[first] or notes[second]:
                    continue
                errors.append(f"{first[0]} {first[1]}: ordinal {first[2]} ({group[first]:08X}) follows "
                              f"ordinal {second[2]} ({group[second]:08X}) in the image")
    return errors, inversions


def host_calls(path, root=ROOT):
    """Host library calls left in a file's native dedicated view."""
    text = path.read_text()
    # This shared header also implements the distinct PE value policy for
    # degree_constants.cpp. UAVVehicleManager's native dedicated branch calls
    # turnRateELF, never turnRatePE.
    pe_only = exempt_lines(path, root)
    found = []
    for line, code in enumerate(native_view(text), 1):
        for match in HOST.finditer(code):
            if line not in pe_only:
                if host_reference(code, match):
                    found.append(f'{path.relative_to(root).as_posix()}:{line}: host library call {match[1]}')
    return found


def source_files(root=ROOT):
    for path in sorted((root / "Code/BF2").rglob("*")):
        if path.suffix in (".cpp", ".h", ".inl", ".inc") and "External" not in path.parts:
            yield path


def collect(root=ROOT):
    """Helper sites and early host-reference warnings; see text-view exemptions."""
    sources = []
    host_errors = []
    for path in source_files(root):
        if "Platform" not in path.parts:  # helper definitions are not call sites
            sources.extend(sites(path, root))
        if path.name == "X87Compat.h":
            continue  # definitions for distinct client/Windows policies; binary check covers use
        if not HOST.search(blank(path.read_text(errors="replace"))):
            continue
        if allowed_host_file(path.relative_to(root).as_posix()):
            continue
        host_errors.extend(host_calls(path, root))
    return sources, host_errors


def read_table(path):
    with path.open(newline="") as stream:
        return list(csv.DictReader(stream))


def imported_library_functions(binary):
    """Host transcendental functions a built image imports (nm undefined symbols)."""
    for args in (["nm", "-u", str(binary)], ["nm", "-D", "-u", str(binary)]):
        result = subprocess.run(args, capture_output=True, text=True)
        if result.returncode == 0:
            break
    else:
        raise ValueError(f"nm cannot read {binary}: {result.stderr.strip()}")
    return library_imports(result.stdout)


def library_imports(nm_output):
    """Imported math functions that are not on the allowed list."""
    names = []
    for line in nm_output.splitlines():
        fields = line.split()
        base = import_base(fields[-1]) if fields else None
        if base and base not in ALLOWED_IMPORTS:
            names.append(fields[-1])
    return names


def dedicated_commands(build):
    """Compile each dedicated source in both image contexts where applicable."""
    import json
    seen = set()
    for entry in json.loads((Path(build) / "compile_commands.json").read_text()):
        command = entry["command"]
        output = entry.get("output") or command.split(" -o ")[1].split()[0]
        target = output.split(".dir/")[0].split("CMakeFiles/")[-1]
        identity = entry["file"], target
        if "-DDEDICATED=1" in command and target in ("bf2_engine_objects", "bf2_aidll") and identity not in seen:
            seen.add(identity)
            yield entry


def _run(entry, extra):
    import shlex
    args, skip = [], False
    for token in shlex.split(entry["command"]):
        if skip:
            skip = False
        elif token == "-o":
            skip = True
        elif token != "-c":
            args.append(token)
    result = subprocess.run(args + extra, cwd=entry["directory"], capture_output=True, text=True)
    if result.returncode:
        raise ValueError(f'{entry["file"]}: compiler exited {result.returncode}:\n{result.stderr[-4000:]}')
    return result


def _map(function, entries, jobs=2):
    from concurrent.futures import ThreadPoolExecutor
    with ThreadPoolExecutor(jobs) as pool:
        return list(pool.map(function, entries))


# A declaration of an unrelated function named like a library function.
DEFINITION = re.compile(r"\b(?:void|bool|int|float|double|auto)\s+$")
_exempt = {}
HOST_POLICY_FUNCTIONS = {
    "Code/BF2/Game/Objects/Game/UAVVehicleMath.h": {
        "turnRatePE": "PE arithmetic policy; native dedicated callers use turnRateELF",
    },
    "Code/BF2/Platform/X87Compat.h": {
        "sinValue": "instruction stand-in for named presentation/PE policies; other dedicated references are prohibited",
        "cosValue": "instruction stand-in for named presentation/PE policies; other dedicated references are prohibited",
        "atanValue": "instruction stand-in for named presentation/PE policies; other dedicated references are prohibited",
    },
    "Code/BF2/Math/PortableX87.h": {
        "sine": "legacy PE/presentation instruction policy; dedicated binary imports remain prohibited",
        "cosine": "legacy PE/presentation instruction policy; dedicated binary imports remain prohibited",
        "heading": "legacy PE/presentation instruction policy; dedicated binary imports remain prohibited",
    },
}


def exempt_lines(path, root=ROOT):
    """Only individually named policy definitions may contain host calls."""
    if path not in _exempt:
        relative = path.relative_to(root).as_posix()
        _exempt[path] = set().union(*(function_lines(path.read_text(), name)
                                     for name in HOST_POLICY_FUNCTIONS.get(relative, {})))
    return _exempt[path]


def scalar_reference_lines(entry, path, function):
    """Prove bare, semicolon-terminated names refer to scalar variables.

    Bessel names y0/y1 and gamma are also ordinary coordinates and parameters.
    Function references and function-pointer variables remain prohibited. Unknown
    locations, including macro expansions without an exact source token, fail closed.
    """
    ast = _run(entry, ["-fsyntax-only", "-Xclang", "-ast-dump=json",
                       "-Xclang", "-ast-dump-filter", "-Xclang", function]).stdout
    decoder = json.JSONDecoder()
    source = path.read_bytes()
    found = set()
    def visit(node):
        declaration = node.get("referencedDecl", {})
        kind = declaration.get("kind")
        scalar = node.get("type", {})
        typename = scalar.get("desugaredQualType", scalar.get("qualType", ""))
        if (node.get("kind") == "DeclRefExpr" and kind in {"VarDecl", "ParmVarDecl"}
                and typename.removeprefix("const ") in {"float", "double", "long double", "int", "unsigned int"}):
            location = node.get("range", {}).get("begin", {})
            offset = location.get("offset")
            name = declaration.get("name", "")
            if (location.get("file", str(path)) == str(path) and isinstance(offset, int)
                    and name and source[offset:offset + len(name)] == name.encode()):
                found.add((source.count(b"\n", 0, offset) + 1,
                           offset - source.rfind(b"\n", 0, offset), name))
        for child in node.get("inner", []):
            visit(child)
    position = 0
    while position < len(ast):
        if ast[position].isspace():
            position += 1
            continue
        node, position = decoder.raw_decode(ast, position)
        if node.get("loc", {}).get("file") == str(path):
            visit(node)
    return found


def preprocessed_host_calls(build, root=ROOT):
    """Host library calls in the preprocessed dedicated translation units, by source line."""
    marker = re.compile(r'^# (\d+) "([^"]+)"')
    found = set()
    paths = {}
    def project_path(current):
        if current not in paths:
            relative = None
            if "/Code/BF2/" in current:
                try:
                    relative = Path(current).resolve().relative_to(root).as_posix()
                except ValueError:
                    pass
            paths[current] = relative if relative and relative.startswith("Code/BF2/") and "/External/" not in relative else None
        return paths[current]
    def scan(entry):
        hits, relative, line = [], None, 0
        functions, scalar_references, source_texts = {}, {}, {}
        for text in _run(entry, ["-E"]).stdout.splitlines():
            match = marker.match(text)
            if match:
                line, relative = int(match[1]), project_path(match[2])
                continue
            if relative:
                code = blank(text)
                if HOST.search(code) and line not in exempt_lines(root / relative, root):
                    for match in HOST.finditer(code):
                        if host_reference(code, match):
                            # A bare name also detects function pointers. Only
                            # typed variable evidence can disambiguate it.
                            if "::" not in match[0] and code[match.end():].lstrip().startswith(";"):
                                path = root / relative
                                if path not in functions:
                                    source_texts[path] = blank(path.read_text())
                                    functions[path] = source_functions(source_texts[path])
                                function = next((name for start, end, name in reversed(functions[path])
                                                 if start <= line <= end), None)
                                # This is only a work-saving hint. Without a
                                # possible scalar binding the reference stays
                                # prohibited; only the AST can exempt it.
                                binding = re.search(r"\b(?:float|double|int|Real|R)\b[^;{}]*\b" +
                                                    re.escape(match[1]) + r"\b", source_texts[path])
                                if function and binding:
                                    key = path, function
                                    if key not in scalar_references:
                                        scalar_references[key] = scalar_reference_lines(entry, path, function)
                                    if (line, match.start() + 1, match[1]) in scalar_references[key]:
                                        continue
                            hits.append(f"{relative}:{line}: host library call {match[1]}")
            line += 1
        return hits
    entries = list(dedicated_commands(build))
    if not entries:
        raise ValueError("no dedicated compile commands: refusing an empty preprocessor check")
    for hits in _map(scan, entries):
        found.update(hits)
    return sorted(found)


def narrowing_sites(build, root=ROOT):
    """Every explicit and implicit extended narrowing outside the helper header."""
    import shlex
    entries = list(dedicated_commands(build))
    if not entries:
        raise ValueError("no dedicated compile commands: refusing an empty narrowing check")
    cache = Path(build) / ".library-narrowing-cache"
    cache.mkdir(exist_ok=True)
    version = subprocess.check_output([shlex.split(entries[0]["command"])[0], "--version"], text=True)
    # Changes to the AST parser must also invalidate old summaries.
    parser_version = hashlib.sha256(Path(__file__).with_name("extended_narrowing.py").read_bytes()).hexdigest()
    def scan(entry):
        # Reuse only identical compiler flags and fully preprocessed inputs.
        # This also covers transitive headers, macros, SDK and generated files.
        preprocessed = _run(entry, ["-E"]).stdout
        if re.search(r"\busing Real\s*=\s*ExtendedFloat\s*;", preprocessed):
            raise ValueError(entry["file"] + ": software extended type: refusing an unsupported narrowing audit")
        digest = hashlib.sha256((parser_version + version + entry["command"] + str(root) + preprocessed).encode()).hexdigest()
        saved = cache / (digest + ".json")
        cached = json.loads(saved.read_text()) if saved.exists() else None
        if isinstance(cached, dict) and cached.get("implicit_checked"):
            return cached["rows"]
        if cached is not None:
            rows = cached
            stderr = _run(entry, ["-fsyntax-only", "-Wimplicit-float-conversion", "-Wsystem-headers", "-fno-color-diagnostics"]).stderr
        else:
            ast = _run(entry, ["-fsyntax-only", "-Xclang", "-ast-dump", "-fno-color-diagnostics", "-Wimplicit-float-conversion", "-Wsystem-headers"])
            rows = list(conversions(ast.stdout.splitlines(), root, entry["file"]))
            stderr = ast.stderr
        instantiations = template_instantiation_sites(stderr, root)
        for row in rows:
            origin = instantiations.get((row.get("definition_file"), row.get("definition_line")))
            if origin:
                row.update(origin)
        for row in conversion_warnings(stderr, root):
            # The AST range begins at the receiver of a multiline member call;
            # Clang's diagnostic points at its member name. They are one cast.
            if not any(r["file"] == row["file"] and r["kind"] == row["kind"]
                       and r["target_type"].removeprefix("const ") == row["target_type"].removeprefix("const ")
                       and r["line"] <= row["line"] <= r.get("end_line", r["line"])
                       for r in rows):
                rows.append(row)
        saved.write_text(json.dumps(dict(implicit_checked=True, rows=rows)) + "\n")
        return rows
    found = {}
    for rows in _map(scan, entries):
        for row in rows:
            found[(row["file"], row["line"], row["kind"], row["target_type"].removeprefix("const "),
                   row.get("definition_file"), row.get("definition_line"))] = row
    return sorted(found.values(), key=lambda r: (r["file"], r["line"], r["kind"], r["target_type"]))


def narrowing_warnings(build, root=ROOT):
    rows = narrowing_sites(build, root)
    return [f'{r["file"]}:{r["line"]}: {r["kind"]} {r["source_type"]} to {r["target_type"]}' +
            (f' in template {r["definition_file"]}:{r["definition_line"]}' if r.get("definition_file") else "")
            for r in rows], len(rows)


def check(root=ROOT, inventory=None, mapping=None, binaries=(), notices=None, images=None):
    inventory = read_table(inventory or root / "docs/tracks/bf2/library-returns.csv")
    mapping = read_table(mapping or root / "docs/tracks/bf2/library-source-sites.csv")
    sources, host_errors = collect(root)
    facts = read_table(root / "docs/tracks/bf2/library-first-consumers.csv")
    errors, covered = audit(inventory, mapping, sources, notices, facts)
    errors.extend(fact_errors(inventory, facts))
    errors.extend(source_function_errors(inventory, mapping, sources, facts))
    for name, path in (images or {}).items():
        expected = {r["image_sha256"] for r in inventory if r["image"] == name}
        if expected != {hashlib.sha256(Path(path).read_bytes()).hexdigest()}:
            errors.append(f"{name}: original image hash differs from inventory")
            continue
        actual = derive(name, path, inventory)
        saved = [r for r in facts if r["image"] == name]
        if actual != saved:
            errors.append(f"{name}: image-derived first consumers differ from committed table")
    if notices is not None:
        notices.extend("SOURCE-WARNING " + item for item in host_errors)
    cited_errors, tied, uncorroborated, uncited, tied_keys = citation_check(mapping, sources, root)
    errors.extend(cited_errors)
    order_errors, inversions = order_check(inventory, mapping, tied_keys)
    errors.extend(order_errors)
    if notices is not None:
        notices.append(f"CITATIONS tied {tied}, uncorroborated {uncorroborated}, uncited {uncited}; "
                       f"ordinal inversions {inversions}")
    for binary in binaries:
        errors.extend(f"{binary}: imports host library function {name}" for name in imported_library_functions(binary))
    return errors, covered, sources, mapping


def failure_status(errors, engine_shared=False):
    """0 is clean, 1 is a failure, 2 means only AI source findings remain.

    Unattributed failures (including imports and image facts) always fail the
    engine/shared check. Every finding still appears in the normal output.
    """
    ai = []
    engine = []
    for error in errors:
        paths = re.findall(r"Code/BF2/[A-Za-z0-9_./-]+", error)
        target = ai if paths and all(p.startswith(("Code/BF2/AI/AIDLL/", "Code/BF2/AI/AIInterface/"))
                                    for p in paths) else engine
        target.append(error)
    status = 1 if engine or (ai and not engine_shared) else 2 if ai else 0
    return status, len(engine), len(ai)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--inventory", type=Path, default=ROOT / "docs/tracks/bf2/library-returns.csv")
    parser.add_argument("--mapping", type=Path, default=ROOT / "docs/tracks/bf2/library-source-sites.csv")
    parser.add_argument("--binary", type=Path, action="append", default=[],
                        help="built dedicated image (bf2, libaidll) whose host library imports must be empty")
    parser.add_argument("--image", action="append", default=[], metavar="NAME=PATH",
                        help="rederive first consumers from an original image and compare the committed table")
    parser.add_argument("--write-image-facts", action="store_true",
                        help="generate the address/operation table from both --image arguments")
    parser.add_argument("--compile-commands", type=Path, metavar="BUILD",
                        help="build tree whose preprocessed dedicated translation units must call no host library")
    parser.add_argument("--host-report", type=Path, help="write preprocessed host-reference findings as JSON")
    parser.add_argument("--narrowing", type=Path, metavar="BUILD",
                        help="build tree whose dedicated translation units must narrow no extended value outside store helpers")
    parser.add_argument("--narrowing-report", type=Path, help="write all typed narrowing sites as JSON")
    parser.add_argument("--engine-shared", action="store_true",
                        help="retain all AI findings but return 2 if only AI source findings remain (0 clean, 1 failure)")
    args = parser.parse_args()
    notices = []
    images = dict(item.split("=", 1) for item in args.image)
    if args.write_image_facts:
        if set(images) != {"bf2", "libaidll.so"}:
            parser.error("--write-image-facts requires both original images")
        inventory = read_table(args.inventory)
        for name, path in images.items():
            expected = {r["image_sha256"] for r in inventory if r["image"] == name}
            if expected != {hashlib.sha256(Path(path).read_bytes()).hexdigest()}:
                parser.error(f"{name}: original image hash differs from inventory")
        rows = [row for name, path in sorted(images.items()) for row in derive(name, path, inventory)]
        with (ROOT / "docs/tracks/bf2/library-first-consumers.csv").open("w", newline="") as stream:
            writer = csv.DictWriter(stream, FACT_FIELDS, lineterminator="\n")
            writer.writeheader()
            writer.writerows(rows)
    errors, covered, sources, mapping = check(ROOT, args.inventory, args.mapping, args.binary, notices, images)
    if args.compile_commands:
        preprocessed = preprocessed_host_calls(args.compile_commands)
        errors.extend("preprocessed " + item for item in preprocessed)
        print(f"preprocessed dedicated host calls: {len(preprocessed)}")
        if args.host_report:
            args.host_report.write_text(json.dumps(preprocessed, indent=2) + "\n")
    if args.narrowing:
        narrowed = narrowing_sites(args.narrowing)
        if args.narrowing_report:
            args.narrowing_report.write_text(json.dumps(narrowed, indent=2) + "\n")
        errors.extend(f'narrowing {r["file"]}:{r["line"]}: {r["kind"]} {r["source_type"]} to {r["target_type"]}' for r in narrowed)
        print(f'extended narrowings: {len(narrowed)}; explicit: {sum(r["kind"] == "explicit" for r in narrowed)}')
    unmapped = [entry for entry in mapping if not entry["image"] and not entry["call_address"]]
    for entry in unmapped:
        print(f'UNMAPPED {entry["file"]} {entry["library_function"]} ordinal={entry["ordinal"]}: {entry["note"]}')
    for notice in notices:
        print(notice)
    for error in errors:
        print("FAIL " + error)
    print(f'library source join: {sum(s["active"] for s in sources)} active helper expressions, '
          f'{len(covered)} inventory sites, {len(unmapped)} unmapped, {sum(n.startswith("STORED-FIRST") for n in notices)} stored first, '
          f'{len(args.binary)} built images, {len(images)} original images, {len(errors)} failures')
    status, engine, ai = failure_status(errors, args.engine_shared)
    if args.engine_shared:
        print(f'engine/shared {"clean" if not engine else str(engine) + " failures"}; AI pending: {ai}')
    return status


if __name__ == "__main__":
    raise SystemExit(main())
