#!/usr/bin/env python3
"""Inventory every defined function address in the original Linux ia-32 server.

[CHOSEN, not recovered] bookkeeping. Reuses srv_ledger's symbol loading, FILE-order
attribution and source matching, and build_ledger's source parser. No fidelity claim
is made. Run with --binary PATH; --ledger/--summary select alternate output files.
Only Python's standard library, objdump, c++filt and git are required.

Library attribution uses exact original FILE basenames (paths retain their identity),
or an outer library namespace for inline instantiations. A game's template remains
game code when its arguments contain std types. Mixed library/game TU candidates are
left open. Compiler thunks are skipped after library classification. The remaining
status rules and commit retention are those of srv_ledger. The srv candidate pool is
also evaluated separately so expanding the overload pool cannot change its results.
Both pools parse local body macros and explicit defaulted members identically.
Memory-library renames use bf2_memory's pinned cross-image identities; anonymous
members use an exact GCC embedded TU path plus typed class/member suffix. Console
split-file ownership and receiver rules are described in bf2_evidence.
"""

import argparse
import collections
import csv
import functools
import hashlib
import json
import os
import re
import subprocess

import srv_ledger as srv
import bf2_evidence as evidence
import bf2_open
import bf2_memory
import bf2_statics
import bf2_omissions
import anonymous_tu

bl = srv.bl
REPO = srv.REPO
FIELDS = "image,address,size,symbol,file,status,commit,tu,owner,library,file_inferred,evidence".split(",")
STATUSES = ("library", "skip", "generated", "stop", "chosen", "done", "todo")
LEDGER = os.path.join(REPO, "docs/tracks/bf2/ledger.csv")
SUMMARY = os.path.join(REPO, "docs/tracks/bf2/ledger-summary.md")
BINDINGS = os.path.join(REPO, "docs/tracks/bf2/console-bindings.csv")
OPEN_FUNCTIONS = os.path.join(REPO, "docs/tracks/bf2/open-functions.csv")
STATIC_NAMES = os.path.join(REPO, "docs/tracks/bf2/static-names.csv")

# Exact FILE symbols from the linked SDKs, not function-name prefixes. Other SDKs
# dynamically loaded by bf2 are not part of this executable's function inventory.
GAMESPY_TUS = """
chatCallbacks.c chatChannel.c chatCrypt.c chatHandlers.c chatMain.c chatSocket.c
gcdkeys.c gcdkeyc.c ghttpBuffer.c ghttpCallbacks.c ghttpCommon.c ghttpConnection.c
ghttpMain.c ghttpPost.c ghttpProcess.c pingerMain.c ptMain.c natneg.c gbucket.c
gstats.c qr2.c qr2regkeys.c sb_crypt.c sb_queryengine.c sb_server.c
sb_serverbrowsing.c sb_serverlist.c gp.c gpi.c gpiBuddy.c gpiBuffer.c gpiCallback.c
gpiConnect.c gpiInfo.c gpiOperation.c gpiPeer.c gpiProfile.c gpiSearch.c
gpiTransfer.c gpiUnique.c gpiUtility.c darray.c hashtable.c md5c.c gsAssert.c
gsAvailable.c gsCore.c gsCrypt.c gsDebug.c gsLargeInt.c gsMemory.c gsPlatform.c
gsPlatformSocket.c gsPlatformThread.c gsPlatformUtil.c gsRandom.c gsRC4.c
gsSHA1.c gsSSL.c gsStringUtil.c
""".split()
LIBRARY_TUS = {name: "gamespy" for name in GAMESPY_TUS}
LIBRARY_TUS.update({name: "tinyxml" for name in
                    ("tinystr.cpp", "tinyxml.cpp", "tinyxmlerror.cpp", "tinyxmlparser.cpp")})
LIBRARY_TUS.update({name: "zlib/minizip" for name in ("zip.c", "unzip.c", "ioapi.c")})
LIBRARY_TUS.update({name: "crt" for name in srv.CRT_FILES})
# Owner classification: the compiled Even Balance SDK is an outside library.
# Original FILE symbols, not a Pb*/PunkBuster name-prefix rule.
LIBRARY_TUS.update({name: "punkbuster" for name in ("pbsv.cpp", "pbmd5.cpp")})
# The embedded Maya two-bone IK sample, identified in the Ik2bSolver source headers.
LIBRARY_TUS.update({name: "maya-ik" for name in
                    ("AwMatrix.cpp", "AwPoint.cpp", "AwQuaternion.cpp", "AwVector.cpp", "ik2Bsolver.cpp")})
CRT_SYMBOLS = bl.CRT_NAMES | {"_start", "__libc_csu_init", "__libc_csu_fini",
                             "__i686.get_pc_thunk.bx"}
LIBRARY_ROOTS = {"gamespy": "Code/BF2/External/GameSpy/",
                 "tinyxml": "Code/BF2/External/TinyXML/",
                 "zlib/minizip": "Code/BF2/External/zlib-1.2.3/contrib/minizip/"}

# Exact ia-32 SDK identities whose inline/global linkage loses FILE attribution.
# pbsv.cpp's PbServerInitialize 0x084F6170 installs the SDK callbacks below in
# stPbSv; initializer 0x084F67C0 sets signature 0x357AFE20 and "PunkBuster Server".
# LoadServerDll/makefn use
# "pbsvnew.so", "pbsv.so" and "PB Error: Server DLL Load Failure"; its copy
# calls reach PbCopyFile. These are the SDK object and callback implementations,
# distinct from DICE's BF2Engine.cpp HandleCommandHookPB (0x0812E690).
PUNKBUSTER_SDK = {
    0x084f5e20: "_Z7MD5InitP7MD5_CTXm",
    0x084f5e80: "_Z9MD5UpdateP7MD5_CTXPhj",
    0x084f5f40: "_Z8MD5FinalP7MD5_CTX",
    0x084f6430: "_Z15PbSvGameCommandPcS_",
    0x084f6580: "_Z13PbSvGameQueryiPc",
    0x084f6670: "_Z11PbSvGameMsgPci",
    0x084f6760: "_Z16PbSvSendToClientiPci",
    0x084f6790: "_Z18PbSvSendToAddrPortPctiS_",
    0x084f6a10: "_ZN6stPbSv10AddPbEventEiiiPci",
    0x084f6b20: "_ZN6stPbSv15ProcessPbEventsEi",
    0x084f6bd0: "_ZN6stPbSv13LoadServerDllEv",
    0x084f6e10: "_ZN6stPbSv6makefnEPcS0_",
    0x084f7200: "_Z10PbCopyFilePcS_l",
}


def tu_library(name):
    """Respect an explicit FILE path before using an exact basename identity."""
    if name in LIBRARY_TUS:
        return LIBRARY_TUS[name]
    path = name.replace("\\", "/")
    lib = LIBRARY_TUS.get(path.rsplit("/", 1)[-1])
    root = LIBRARY_ROOTS.get(lib)
    if root and root.removeprefix("Code/BF2/") in path:
        return lib
    if lib == "maya-ik" and "/Ik2bSolver/" in path:
        return lib
    return None


def path_owner(path):
    """Apply the source ownership table, with its more specific exceptions first."""
    if not path:
        return "shared"
    if path.startswith(("Code/BF2/VoipServer/", "Code/BF2/Menu/HudVoip",
                        "Code/BF2/Game/DemoRecorder/", "Code/BF2/Game/PunkBuster/",
                        "Code/BF2/Game/GameServer/VoipServer",
                        "Code/BF2/IO/Network/PunkBuster")):
        return "feat"
    if path.startswith(("Code/BF2/Game/MatchMaking/", "Code/BF2/Game/Persistence/")):
        return "online"
    if path.startswith(("Code/BF2/External/gameswf/", "Code/BF2/External/base/")):
        return "swf"
    if path.startswith(("Code/BF2/RendDX9/", "Code/BF2/RendMisc/", "Code/BF2/Geom/",
                        "Code/BF2/GeomMisc/", "Code/BF2/Scene/", "Code/BF2/Platform/Gfx/")):
        return "rend"
    if srv.owned_path(path):
        return "srv"
    if path.startswith("Code/BF2/AI/"):
        return "ai"
    if path.startswith(("Code/BF2/Game/", "Code/BF2/Menu/", "Code/BF2/Physics/",
                        "Code/BF2/Sound/", "Code/BF2/Animation/", "Code/BF2/Core/",
                        "Code/BF2/External/BFMeme/")):
        return "game"
    return "shared"


def source_files():
    paths = []
    for root, dirs, names in os.walk(os.path.join(REPO, "Code/BF2")):
        rel = os.path.relpath(root, REPO)
        if rel.startswith("Code/BF2/External/") and not rel.startswith(
                ("Code/BF2/External/BFMeme", "Code/BF2/External/TinyXML")):
            dirs[:] = []
            continue
        for name in names:
            if not name.endswith((".cpp", ".h", ".inl", ".mm")):
                continue
            if rel.startswith("Code/BF2/External/TinyXML") and name not in (
                    "tinyxml.h", "tinystr.h", "tinystr.cpp", "tinyxml.cpp", "tinyxmlerror.cpp", "tinyxmlparser.cpp"):
                continue
            paths.append(os.path.join(rel, name))
    return sorted(paths)


def expand_local_macros(text):
    """Expand simple local function macros that spell source bodies.

    This is deliberately not a preprocessor: only complete invocation lines, fixed
    arguments and identifier token pasting are supported. Includes, conditionals,
    stringification and variadics are not interpreted. Generated ConsoleClass numbers
    are not reconstructed from macro invocation order.
    """
    if not re.search(r"(?m)^\s*#\s*define\b", text):
        return text
    macros, objects = {}, {}
    output = []
    expanded = False
    lines = iter(text.splitlines(keepends=True))
    for line in lines:
        obj = re.match(r"\s*#\s*define\s+(\w+)[ \t]+(.*)", line)
        if obj:
            name, body = obj.groups()
            original = line
            while body.rstrip().endswith("\\"):
                continuation = next(lines, "")
                original += continuation
                body = body.rstrip()[:-1] + " " + continuation.rstrip("\n")
            if re.search(r"\b(class|struct)\s+\w+", body) and "{" in body and "#" not in body:
                objects[name] = body
                output.append("\n" * original.count("\n"))
            else:
                output.append(original)
            continue
        m = re.match(r"\s*#\s*define\s+(\w+)\(([^()]*)\)\s*(.*)", line)
        if m:
            name, params, body = m.groups()
            while body.rstrip().endswith("\\"):
                body = body.rstrip()[:-1] + " " + next(lines, "").rstrip("\n")
            # Restrict substitutions to ordinary named parameters and real bodies.
            params = [p.strip() for p in params.split(",")]
            if all(re.fullmatch(r"[A-Za-z_]\w*", p) for p in params) and "{" in body and not re.search(r"(?<!#)#(?!#)", body):
                macros[name] = (params, body)
            output.append(line.split("\\", 1)[0].rstrip() + "\n" if "\\" not in line else "\n")
            continue
        undef = re.match(r"\s*#\s*undef\s+(\w+)", line)
        if undef:
            macros.pop(undef.group(1), None)
            objects.pop(undef.group(1), None)
        if objects:
            code, _ = bl.blank_code(line)
            for token in reversed(list(re.finditer(r"\b[A-Za-z_]\w*\b", code))):
                if token.group() in objects:
                    line = line[:token.start()] + objects[token.group()] + line[token.end():]
                    expanded = True
        call = re.fullmatch(r"(\s*)(\w+)[ \t]*\((.*?)\)\s*;?\s*(//[^\n]*)?\n?", line)
        if call and call.group(2) in macros:
            params, body = macros[call.group(2)]
            args = [a.strip() for a in bl.split_top(call.group(3), ",")]
            if len(args) == len(params):
                values = dict(zip(params, args))
                code, _ = bl.blank_code(body)
                for token in reversed(list(re.finditer(r"\b[A-Za-z_]\w*\b", code))):
                    if token.group() in values:
                        body = body[:token.start()] + values[token.group()] + body[token.end():]
                body = re.sub(r"\s*##\s*", "", body)
                line = call.group(1) + body + " " + (call.group(4) or "") + "\n"
                expanded = True
        output.append(line)
    return "".join(output) if expanded else text


def tu_owners(files, paths):
    """Use original component blocks to distinguish repeated FILE basenames.

    Blocks constrain repo path lookup; they do not assign a source file. An original
    TU with no mapped component stays shared. srv's attested spans take priority.
    """
    by_name = collections.defaultdict(set)
    for path in paths:
        by_name[os.path.basename(path)].add(path_owner(path))
    owners = {}
    blocks = (("AnimationManager.cpp", "ik2Bsolver.cpp", "Animation/"),
              ("ICollisionManager.cpp", "GeomUtil.cpp", "Physics/"),
              ("BinTreeCuller.cpp", "TempExternals.cpp", "Scene/"),
              ("TrueRandom.cpp", "Vec3.cpp", "Math/"),
              ("ClassManager.cpp", "WorldPref.cpp", "Core/"),
              ("Module.cpp", "ModuleInput.cpp", "IO/"))
    for i, name in enumerate(files):
        choices = by_name.get(os.path.basename(name), set())
        owners[i] = next(iter(choices)) if len(choices) == 1 else "shared"
    for first, last, directory in blocks:
        # Module.cpp is repeated; the first is IO's module assembly block.
        if first not in files or last not in files:
            continue
        start = files.index(first)
        end = files.index(last, start)
        for i in range(start, end + 1):
            owners[i] = path_owner("Code/BF2/" + directory)
    for i in srv.span_owner(files):
        owners[i] = "srv"
    for first, last, owner in (("ModuleGameLogic.cpp", "ModuleWorldObjTemplVehicle.cpp", "game"),
                                ("ModuleWorld.cpp", "ModuleToolObject.cpp", "rend"),
                                ("ModuleBoneAnimation.cpp", "ModulePhysicsIDs.cpp", "game"),
                                ("AIInterfaceModule.cpp", "IBFModuleCourier.cpp", "ai"),
                                ("BF2VoipServer.cpp", "PunkBuster.cpp", "feat")):
        if first in files and last in files:
            start, end = files.index(first), files.index(last, files.index(first))
            if files[max(0, start - 2):start] == ["Module.cpp", "ModuleIDs.cpp"]:
                start -= 2
            elif start and files[start - 1] == "Module.cpp":
                start -= 1
            for i in range(start, end + 1):
                owners[i] = owner
    for i, name in enumerate(files):
        if name == "PunkBusterFilterAgent.cpp":
            owners[i] = "feat"
    return owners


def library_of(row, files):
    """Return an SDK for unanimous TU evidence, or an outer runtime namespace."""
    if row.get("library"):
        return row["library"]
    for lib, root in LIBRARY_ROOTS.items():
        if row["file"].startswith(root):
            return lib
    tus = [row["tu"]] if row["tu"] is not None else row.get("cands") or []
    libs = {tu_library(files[i]) for i in tus}
    if len(libs) == 1 and None not in libs:
        return next(iter(libs))
    # A function belongs to its outer namespace, never to a template argument's.
    comps = row["info"]["comps"]
    if comps and comps[0] in srv.LIB_NAMESPACES:
        return "libstdc++"
    if comps and comps[0] == "maya":
        return "maya-ik"
    qual = row["info"]["qual"]
    if qual in CRT_SYMBOLS:
        return "crt"
    if qual in ("operator new", "operator new[]", "operator delete", "operator delete[]"):
        return "libstdc++"
    return ""


def library_sources(files):
    """Index upstream definitions by exact qualified name, including K&R C heads."""
    names = set(os.path.basename(name) for name in files)
    index = collections.defaultdict(set)
    for lib, directory in LIBRARY_ROOTS.items():
        for root, _, paths in os.walk(os.path.join(REPO, directory)):
            for name in sorted(paths):
                if name not in names or LIBRARY_TUS.get(name) != lib:
                    continue
                rel = os.path.relpath(os.path.join(root, name), REPO)
                with open(os.path.join(REPO, rel), encoding="utf-8", errors="replace") as f:
                    text = f.read()
                text = re.sub(r'\bextern\s+"C"\s*(?=\{)', 'extern ', text)
                # Old minizip lists parameter types between ')' and '{'. Removing
                # those declarations lets the existing brace-aware parser index names.
                text = re.sub(r"(?m)^(\w[\w \t*]*?\b\w+\s*\([\w\s,]*\))\s*\n"
                              r"(?:[ \t]+[^{}()\n]+;[ \t]*\n)+(?=\{)", r"\1\n", text)
                defs, _, _ = bl.parse_file(rel, text=text)
                for d in defs:
                    qual = "::".join(d["namespaces"] + d["comps"])
                    index[qual].add((rel, lib, name))
    return index


def refine_libraries(rows, files, index):
    """Resolve library bodies using unique upstream definitions and original FILEs."""
    for row in rows:
        if (row["addr"] in PUNKBUSTER_SDK and
                PUNKBUSTER_SDK[row["addr"]] == row.get("mangled") and
                ("pbmd5.cpp" if row["addr"] < 0x084f6000 else "pbsv.cpp") in files):
            name = "pbmd5.cpp" if row["addr"] < 0x084f6000 else "pbsv.cpp"
            row["library"] = "punkbuster"
            if name == "pbmd5.cpp":
                row.update(file="", tu=files.index(name), cands=[files.index(name)], tuname=name, inferred=0)
                row["evidence"] = "SDK pbmd5.cpp C++ MD5_CTX overloads 0x084f5e20/80/5f40; distinct from GameSpy C MD5Init 0x084e6bc0"
            else:
                row["evidence"] = "SDK pbsv.cpp callbacks 0x084f6170; initializer 0x084f67c0 signature 0x357afe20"
            continue
        info = row["info"]
        qual = "::".join(info["comps"])
        matches = index.get(qual, set())
        # A local FILE identity is stronger than an external function of the same name.
        if row["fileno"] is not None:
            matches = {m for m in matches if m[2] == os.path.basename(files[row["fileno"]])
                       and tu_library(files[row["fileno"]]) == m[1]}
        if len(matches) != 1:
            continue
        rel, lib, name = next(iter(matches))
        candidates = [i for i, f in enumerate(files) if os.path.basename(f) == name and tu_library(f) == lib]
        if not candidates:
            continue
        row["library"], row["file"], row["inferred"] = lib, rel, 0
        if not row["weak"] and len(candidates) == 1:
            row["tu"] = candidates[0]
            row["cands"] = candidates
            row["tuname"] = files[candidates[0]]


def status_of(row, library):
    # The PB integration is compiled from recovered engine-tree bodies. Only its
    # unmatched SDK code is excluded as library work; preserve each matched body.
    # Other third-party inventories keep their established library classification.
    if library == "punkbuster" and row["status"] == "done":
        return "done"
    if library:
        return "library"
    if row["info"]["thunk"]:
        return "skip"
    return row["status"] or "todo"


def read_ledger(path):
    if not os.path.exists(path):
        return {}
    with open(path, newline="", encoding="utf-8") as f:
        return {r["address"]: r for r in csv.DictReader(f)}


def check_srv(rows, srv_rows):
    """Fail on an absent address, changed status, or changed srv ownership."""
    by_addr = {r["address"]: r for r in rows}
    errors = []
    for old in srv_rows:
        new = by_addr.get(old["address"])
        allowed = new is not None and old["status"] == "todo" and (
            new["status"] == "generated" or
            (new["status"] == "done" and new.get("evidence") in ("console-binding", "console-name", "console-list", "console-order", "console-identical")))
        if new is None or new["owner"] != "srv" or (new["status"] != old["status"] and not allowed):
            errors.append(old["address"])
    if errors:
        raise ValueError("srv ledger disagreement at " + ", ".join(errors))


def make_ledger(rows, files, owners, previous, head):
    result = []
    for row in rows:
        lib = library_of(row, files)
        status = status_of(row, lib)
        tus = [row["tu"]] if row["tu"] is not None else row.get("cands") or []
        possible = {owners[i] for i in tus}
        owner = (next(iter(possible)) if len(possible) == 1 else "shared") if tus else path_owner(row["file"])
        if lib == "punkbuster" and status == "done":
            owner = path_owner(row["file"])
        if not tus:
            embedded = re.search(r"_GLOBAL__N_([A-Za-z0-9_]+\.cpp)", row.get("mangled", ""))
            if embedded:
                # GCC's anonymous-namespace key sometimes includes an original
                # source path. Only the directory prefix is needed for ownership;
                # no current repo file or original weak-function TU is asserted.
                owner = path_owner("Code/BF2/" + embedded.group(1).replace("_", "/"))
        addr = "0x%08x" % row["addr"]
        old = previous.get(addr, {})
        commit = (old.get("commit") if old.get("status") == "done" else "") or head
        result.append(dict(zip(FIELDS, ("bf2", addr, row["size"], row["symbol"], row["file"],
                           status, commit if status == "done" else "", row["tuname"],
                           "" if status == "library" else owner, lib, row["inferred"], row.get("evidence", "")))))
    return result


def parse_source(rel, parser=None):
    """Parse local body macros and explicit '= default' special-member bodies.

    Defaulting supplies a definition, not an empty recovery claim. The ordinary
    signature, namespace, frontier and chosen-policy checks still apply. Deleted
    and merely declared members are not definitions. Both ledger pools use this
    same view; implicit-member classification remains a separate rule.
    """
    with open(os.path.join(REPO, rel), encoding="utf-8", errors="replace") as f:
        raw = f.read()
    parser = bl.parse_file if parser is None else parser
    text = expand_local_macros(raw)
    # A defaulted special member is a source definition, though it has no braces.
    if re.search(r"=\s*default\s*;", text):
        code, _ = bl.blank_code(text)
        for m in reversed(list(re.finditer(r"=\s*default\s*;", code))):
            text = text[:m.start()] + "{}" + text[m.end():]
    result = parser(rel) if text == raw else parser(rel, text=text)
    if "default" in raw:
        starts = [0] + [m.end() for m in re.finditer("\n", raw)]
        for d in result[0]:
            start = starts[d["line"] - 1]
            end = raw.find(";", start)
            if d["body"] == "{}" and re.search(r"=\s*default\s*;", raw[start:end + 1]):
                d["defaulted"] = True
    return result


def cached_parser(cache):
    """Content-addressed source parses; source and parser edits invalidate entries."""
    fingerprint = hashlib.sha256()
    # Entries cache only bl.parse_file, before ledger-specific transformations.
    # Matcher edits do not invalidate the C++ syntax parser's results.
    for path in (bl.__file__,):
        with open(path, "rb") as f:
            fingerprint.update(f.read())
    directory = os.path.join(cache, "source-parses")
    os.makedirs(directory, exist_ok=True)

    @functools.lru_cache(maxsize=None)
    def parse(rel, text=None):
        if text is None:
            with open(os.path.join(REPO, rel), errors="replace", encoding="utf-8") as f:
                raw = f.read()
        else:
            raw = text
        key = hashlib.sha256(fingerprint.digest() + rel.encode() + b"\0" + raw.encode()).hexdigest()
        dest = os.path.join(directory, key + ".json")
        if os.path.exists(dest):
            with open(dest, encoding="utf-8") as f:
                result = json.load(f)
            for d in result[0] + result[1]:
                d["types"] = tuple(d["types"])
            result[2] = [tuple(c) for c in result[2]]
            return tuple(result)
        result = bl.parse_file(rel, text=raw)
        temporary = dest + ".%d.tmp" % os.getpid()
        with open(temporary, "w", encoding="utf-8") as f:
            json.dump(result, f, separators=(",", ":"))
        os.replace(temporary, dest)
        return result
    return parse


def table(headers, rows):
    return ["| " + " | ".join(headers) + " |", "|" + "---|" * len(headers)] + [
        "| " + " | ".join(str(x).replace("|", " / ") for x in row) + " |" for row in rows]


def summary(rows, files, syms, head, ambiguous, conflicts, original_rows=None, symbol_counts=None,
            console_report=None, open_functions=None, body_matches=(), static_names=None):
    undefined = (symbol_counts or {}).get("undefined", 0)
    lines = ["# bf2 server function ledger", "",
             "`done` means a source body was matched by address, qualified name or an explicit cross-image identity; "
             "it is not a fidelity review.",
             "`chosen` counts a deliberate replacement separately from recovered source bodies.", "",
             "Generated by `tools/tracks/bf2_ledger.py` at %s from the original Linux `bf2` (ELF ia-32)." % head,
             "Do not edit by hand; re-run with `--binary PATH`.", "",
             "%d defined FUNC symbols (`objdump -t`, all sections), %d distinct function addresses; "
             "%d aliases collapse into existing rows. %d FILE symbols." % (
                 len(syms), len(rows), len(syms) - len(rows), len(files)),
             "The raw symbol table has %d FUNC entries: %d defined functions and %d undefined imports. "
             "Imports have no function address in this image." % (len(syms) + undefined, len(syms), undefined),
             "Sizes use the largest alias size at each address. Bytes are symbol sizes, not a disjoint coverage map.",
             "Undefined imports and NOTYPE labels are not defined function symbols.", "",
             "Matched PunkBuster tree bodies stay done; unmatched SDK rows are library. "
             "Otherwise status precedence: library, skip (compiler thunk), generated, stop ([FRONTIER] body or declaration), "
             "chosen (attached [CHOSEN, not recovered]), done (body), todo.",
             "Matching, stop detection and FILE-order candidates reuse the srv tool. Its narrower candidate "
             "pool is evaluated independently for srv rows; the committed srv ledger is checked for agreement.",
             "`commit` retains the first recorded done commit across consecutive done runs.", "",
             "Anonymous functions with an encoded TU path can match only that source file (or a "
             "documented split in `anonymous_tu.py`). Generation checks for cross-TU ties and "
             "definitions reused for different TU keys.", "",
             "Local body macros and defaulted special members are parsed as source definitions. "
             "`generated` means the compiler emitted a function with no source function: per-file static "
             "initialization/teardown or an undeclared implicit special member of a defined source class. "
             "It makes no claim that the file's static objects or the class's members are complete. "
             "Generated rows are not open.", "",
             "`defaulted-member` identifies an explicit defaulted definition. Both the srv and whole-image "
             "pools expand the same written local body macros and defaulted members. `anonymous-tu` "
             "requires GCC's embedded source path to name exactly one current file, with identical "
             "class/member suffix, parameter types and constness; `implicit-member-tu` applies that "
             "same path identity to an undeclared compiler-generated member.", "",
             "`memory-image` uses [explicit cross-image identities](../../../tools/tracks/bf2_memory_ties.csv): "
             "ELF address, symbol and instruction-byte SHA-256, exact source file/signature and attached "
             "Memory.dll PE citation must all agree. Manager scopes and inferred internal names are mapped "
             "only by those enumerated identities, never by resemblance. These rows measure available source "
             "bodies; they do not assert that bf2 compiles or links Memory.dll sources. `memory-elf` "
             "uses the same symbol/byte/source checks with an attached ELF citation for an independently "
             "recovered ELF definition; it asserts no matching PE body. These pins override generic "
             "name matches, and a failed pin reopens its row. Unobservable C++ spellings are "
             "labelled [INFERRED] at their declarations.", "",
             "`typed-identity` requires a unique qualified body, parameter types and constness after "
             "normalizing only written standard STL defaults and string/stream aliases. A demangled "
             "template instance can match a concrete source overload only with that same unique typed "
             "identity. `typedef-scope` reads an actual unique qualified class typedef; "
             "`typedef-signature` verifies PyObject's _object typedef in the bundled Python object.h "
             "before normalizing Python marshalling signatures. `cited-identity` permits a renamed "
             "member only with its attached ELF/engine address, identical receiver scope, parameters "
             "and constness. `anonymous-identity` requires an exact GCC embedded path or a unique "
             "original FILE plus identical local suffix and types. Independent DEDICATED views can "
             "supply bodies hidden by mutually exclusive unbalanced prefixes. Every rule preserves "
             "already matched statuses; source/frontier/signature differences remain open.", "",
             "Original TU ownership takes priority over current file placement. Component blocks disambiguate "
             "repeated basenames. Weak functions retain a blank TU; an embedded original source directory in "
             "GCC's namespace key, or their matched/inferred file, can supply ownership.",
             "`shared` means the ownership table or available TU/file evidence supplies no unique owner. "
             "`file_inferred=1` means there is no matched source body behind the file attribution. "
             "TU candidates separated by `|` remain unresolved; no single TU is asserted. "
             "Console members are an exception to blank weak TUs: a constructing initializer proves their TU.", ""]
    lines += ["## Totals", ""] + table(["status", "rows", "bytes"], [
        (s, sum(r["status"] == s for r in rows), sum(int(r["size"]) for r in rows if r["status"] == s))
        for s in STATUSES])
    lines += ["", "Generated functions by kind:", ""] + table(["evidence", "rows"], [
        (kind, sum(r["status"] == "generated" and r["evidence"] == kind for r in rows))
        for kind in ("static-helper", "implicit-member", "implicit-member-tu")])
    if static_names is not None:
        lines += ["", "## Address-cited data names", "",
                  "[static-names.csv](static-names.csv) reports source declarations that cite an original "
                  "data symbol's address but use another name. This is a report, not a function status "
                  "or a storage/type equivalence claim. `nm -C -S` names are restricted to ELF .data/.bss "
                  "and dice::hfe namespaces; only ordinary single-line variable declarations with "
                  "trailing or attached address comments count.", "",
                  "%d original data symbols; %d have declaration citations; %d original names differ "
                  "across %d source declarations." % (static_names["symbols"], static_names["cited"],
                                                      static_names["renamed"], static_names["declarations"])]
    lines += ["", "Additional source identity evidence:", ""] + table(["evidence", "status", "rows"], [
        (kind, status, sum(r["evidence"] == kind and r["status"] == status for r in rows))
        for kind in ("memory-image", "memory-elf", "defaulted-member", "anonymous-tu", "typed-identity", "typedef-scope", "typedef-signature", "cited-identity", "anonymous-identity")
        for status in ("done", "chosen", "stop") if any(r["evidence"] == kind and r["status"] == status for r in rows)])
    kinds = collections.Counter()
    for r in rows:
        if r["status"] in ("todo", "stop"):
            kind = ("console binding members" if "::ConsoleClass" in r["symbol"] else
                    "written functions with a known TU" if r["tu"] and "|" not in r["tu"] else
                    "unresolved TU candidates" if r["tu"] else "weak functions without TU")
            kinds[kind] += 1
    lines += ["", "## Open rows by kind", "", "Open = todo + stop.", ""]
    lines += table(["kind", "rows"], sorted(kinds.items()))
    todos = [r for r in rows if r["status"] == "todo"]
    lines += ["", "## Other open patterns", "",
              "These overlapping name groups are counts, not additional status rules. A special member "
              "with an explicit declaration, ambiguous class definition or missing source class stays open. "
              "Object-like local class-body macros (including ClassFactory) are expanded mechanically; "
              "the srv matching pool is evaluated independently.", ""]
    lines += table(["pattern", "todo rows"], [
        ("ClassFactory instantiations", sum("ClassFactory<" in r["symbol"] for r in todos)),
        ("operators", sum("operator" in r["symbol"] for r in todos)),
        ("non-console destructors and assignments", sum(bool(re.search(r"::~|::operator=", r["symbol"])) and
                                              "ConsoleClass" not in r["symbol"] for r in todos)),
        ("NullNametagManager namespace differs between binary and source",
         sum("NullNametagManager::" in r["symbol"] for r in todos))])
    if open_functions is not None:
        grouped = collections.defaultdict(list)
        for r in open_functions:
            grouped[r["group"]].append(r)
        lines += ["", "## Non-console todo work list", "",
                  "[open-functions.csv](open-functions.csv) lists every non-console todo row, sorted by owner, "
                  "original TU and address. The groups are disjoint and do not change status. "
                  "A source body candidate still needs signature/scope disambiguation; a similarly named class "
                  "in another namespace is not a body match. Expected files are existing candidates; "
                  "`(absent)` names an original FILE symbol with no current source file. Blank means unknown.", ""]
        lines += ["%d additional typed-overload, TU-local or cross-image body matches (%d bytes) are covered; "
                  "%d non-console todo rows (%d bytes) remain." % (
                      len(body_matches), sum(r["size"] for r in body_matches), len(open_functions),
                      sum(int(r["size"]) for r in open_functions)), ""]
        lines += table(["group", "rows", "bytes"], [(g, len(rs), sum(int(r["size"]) for r in rs))
                                                     for g, rs in sorted(grouped.items())])
    srv_old = read_ledger(srv.LEDGER)
    differences = collections.Counter(r["status"] + ("/" + r["evidence"] if r["evidence"] else "")
                                     for r in rows if r["address"] in srv_old and
                                     r["status"] != srv_old[r["address"]]["status"])
    lines += ["", "## srv consistency", "", "All srv done/chosen/stop/skip statuses are preserved. "
              "Allowed differences from srv todo: " + (", ".join("%s: %d" % kv for kv in sorted(differences.items())) or "none") + "."]
    if console_report:
        cs = console_report["classes"]
        lines += ["", "## Console defaults", "",
                  "`--check-console-defaults` compares each binding's executed ELF access/category "
                  "stores with its source declaration (including handwritten overrides), and checks "
                  "the TU-final object name/access/category. The initializer control flow is followed "
                  "with initialize=1 and priority=65535; blocks are not assumed to execute in "
                  "ascending address order. Split files leave the original TU's final defaults.", ""]
        lines += table(["original TU", "ELF bindings", "dedicated declarations", "access/category mismatches", "unlocated"], [
            [tu, count["bindings"], count["dedicated"], count["mismatches"], count["unlocated"]]
            for tu, count in sorted(console_report.get("defaults_counts", {}).items())])
        lines += ["", "Dedicated declarations select literal DEDICATED branches; this is not execution "
                  "of static constructors. `--registered <manifest.tsv>` additionally compares the "
                  "compiled registry dump from `console_registered.py`, including object/member, access, "
                  "category, argument shape and list, with multiplicity per original TU. "
                  "`game.lockFps` and `game.allowToggleFullscreen` are excluded from that comparison "
                  "because they belong to `fix/retail-server-console`.", ""]
        lines += ["", "%d binding or TU-final defaults disagreements." %
                  len(console_report.get("defaults_errors", [])), ""]
        counts = collections.Counter(r["evidence"] or "open" for r in cs)
        missing = [r for r in cs if r["reason"] == "no invocation"]
        unresolved = [r for r in cs if r["reason"] and r["reason"] != "no invocation"]
        lines += ["", "## Console bindings", "",
                  "`console-list` requires the initializer's actual list::insert receiver and instance "
                  "reference, the module init's registerConsoleObjects argument, and the same module's "
                  "source accessor and literal list tag. Declaration blocks and attached citations "
                  "remain separate ownership evidence. This proves list ownership, not startup reachability: "
                  "the ELF's HUD list is dormant because dedicated initModules never constructs HudCompModule. "
                  "Mutually exclusive dedicated/client invocations "
                  "are distinguished using literal DEDICATED conditions. Unknown preprocessor expressions "
                  "are retained. `marked difference` records an explicit source policy marker's file/line "
                  "and keeps the class open.", "",
                  "`console-order` uses relative class-number position only within an original "
                  "SetConsoleClassDefaults declaration independently identified by tied bindings; "
                  "reordered or contradictory blocks abstain. `console-identical` counts equal "
                  "registration shapes and complete executor instructions against the same number of "
                  "token-identical source invocations. Local branch labels and symbol-named per-class "
                  "statics are normalized; unknown addresses are retained. Interchangeable source "
                  "locations and multiplicity appear in tu_evidence; no unique correspondence is claimed.", "",
                  "Original RTTI can have either a relocated vptr or a directly linked vtable address "
                  "point. Both are read explicitly. A runtime object's template CID is not its receiver "
                  "type: receivers without their own CID are compared only when RTTI proves "
                  "IObjectTemplate ancestry. Ranged properties use the same typed receiver rules. An "
                  "overloaded virtual name alone does not prove which operation slot the source calls; "
                  "it can still have unique name/shape/list ownership. An "
                  "attached ELF citation on a source receiver helper can identify the original getter "
                  "called by the executor; this selects a receiver, not an operation.", "",
                  "N in ConsoleClassN is the original macro invocation's source line (__LINE__), not a counter. "
                  "Original lines are not compared to current lines. The GCC anonymous-namespace key and "
                  "the constructing initializer's FILE ordinal locate the original TU. Absolute stores of "
                  "the class vtable and function-name string into the same instance identify the binding. "
                  "console-binding additionally requires an executor's direct call, receiver virtual slot, "
                  "or field displacement to agree with the invocation's bound target; "
                  "receiver/activity calls are excluded. Repeated method names require an agreeing receiver "
                  "type, with base relationships read from original RTTI. Original CID loads reject "
                  "incompatible known receiver candidates in both the target and name/shape passes; "
                  "a broader source receiver cannot stand in for the binary's more specific CID. "
                  "Literal CIDs also survive pure pointer-cast forwarding getters, including secondary "
                  "interfaces. A CID alone does not "
                  "prove an operation. A current file sharing the original TU's basename "
                  "does not override contradictory shape evidence. console-name ties one invocation by object/member "
                  "name, original TU, method/property kind, argument count, static/dynamic flag, return presence, "
                  "activity and range hooks, and emitted member set. Split files acquire an original TU from "
                  "matched strong source bodies with an original local FILE or singleton FILE segment, "
                  "independently target-proved bindings, or an attached exact "
                  "ELF executor citation with agreeing name/prefix/shape. Binding anchors apply to the actual "
                  "current BF2_CONSOLE_OBJECT declaration block, distinguishing repeated prefix spellings. "
                  "File-wide anchors require a unanimous original TU; several files may share one TU. "
                  "A citation proves ownership, not the operation target. Qualified getters and uniquely typed "
                  "extern pointers identify receivers, including declarations in another file. A pure interface "
                  "without a table uses only RTTI-proved descendants with unanimously agreeing operation slots. "
                  "Every shape-compatible invocation is considered before file ownership; remaining duplicate "
                  "receivers/locations and missing evidence are recorded per class. "
                  "Name comparison follows retail's case-insensitive map (ELF lower_bound 0x083bf8b0, "
                  "strcasecmp call 0x083bf8fd); distinct non-case spellings remain open. "
                  "Macro expansions are checked for each member "
                  "before its row is covered, including implicitly emitted destructor variants.", "",
                  "The per-class [evidence table](console-bindings.csv) records initializer, instance, "
                  "vtable, console name, executor, original calls/slots/field displacements, current invocation "
                  "binary/source shapes, TU evidence, target_proved and unresolved reason. List insertion "
                  "and module registration sites, the source list tag, original/current declaration blocks "
                  "and attached invocation/receiver citations are recorded separately. Raw indirect calls retain [UNRESOLVED]; they do not assert a "
                  "callee identity. Local macro families "
                  "using ConsoleObjectMacro.h hooks, explicit class parameters, zero-argument macros, and "
                  "handwritten classes are included. Name-only coverage measures source bodies, not target fidelity.", "",
                  "%d classes; %d decoded registrations; %d resolved object-name prefixes. Classes by evidence: %s." % (len(cs), console_report["registrations"],
                  sum(bool(r.get("prefix")) for r in cs),
                  ", ".join("%s %d" % kv for kv in sorted(counts.items()))),
                  "%d source invocations have no candidate binary registration with the same console name "
                  "(includes client-only bindings; not errors)." % (
                      len(console_report["sites"]) - len(console_report["named_sites"])),
                  "%d source invocations have no proven class pairing (includes client-only bindings and "
                  "unresolved shape/TU evidence). %d classes have unresolved registration/shape/TU evidence; "
                  "these are kept open, separately from the %d identified missing invocations." % (
                      len(console_report["sites"]) - len(console_report["matched_sites"]), len(unresolved), len(missing)),
                  "", "### Missing invocations by original TU", ""]
        position = lines.index("### Missing invocations by original TU")
        lines[position:position] = table(["evidence", "classes", "done member rows"], [
            (kind, sum(r["evidence"] == kind for r in cs),
             sum(r["status"] == "done" and r["evidence"] == kind for r in rows))
            for kind in ("console-binding", "console-name")]) + ["",
            "Independent binding targets: " + ", ".join("%s %d" % (kind, count) for kind, count in sorted(
                collections.Counter("virtual slot" if r.get("target", "").startswith("virtual ") else
                                    "field displacement" if r.get("target", "").startswith("field ") else
                                    "direct call" for r in cs if r["evidence"] == "console-binding").items())) + ".", ""]
        name_tus = collections.Counter(r["tu"] for r in cs if r["evidence"] == "console-name")
        lines[position:position] = ["### Name-tied classes awaiting target review", "",
                                   "These classes are covered source bodies. This is a behaviour-review list, not an open count.", ""] + table(
                                       ["original TU", "classes"], sorted(name_tus.items())) + [""]
        grouped_missing = collections.defaultdict(list)
        for r in missing:
            grouped_missing[r["tu"]].append((r.get("prefix", "") + "." if r.get("prefix") else "") +
                                            r["name"] + " (ConsoleClass%d)" % r["key"][1])
        lines += table(["original TU", "missing bindings", "console names"], [
            (tu, len(names), ", ".join(sorted(names))) for tu, names in sorted(grouped_missing.items())])
        lines += ["", "### Open binding work list", "",
                  "Direct symbols below are the executor's observed calls; receiver lookups alone do not prove "
                  "a bound target. Indirect targets remain raw in console-bindings.csv.", ""]
        lines += table(["original TU/key", "class", "console name", "binary shape", "observed calls", "reason"], [
            (r["tu"] or r["key"][0], r["key"][1],
             (r.get("prefix", "") + "." if r.get("prefix") else "") + r["name"],
             r["binary_shape"], r.get("binary_calls", ""), r["reason"]) for r in missing + unresolved])
    for title, key in (("By owner", lambda r: r["owner"] or "(library)"),
                       ("By top-level source directory", lambda r: "/".join(r["file"].split("/")[:3])
                        if r["file"] else "(no file)")):
        grouped = collections.defaultdict(list)
        for row in rows:
            grouped[key(row)].append(row)
        lines += ["", "## " + title, ""] + table(
            ["group", "rows", "bytes"] + list(STATUSES),
            [(group, len(rs), sum(int(r["size"]) for r in rs)) + tuple(
                sum(r["status"] == s for r in rs) for s in STATUSES) for group, rs in sorted(grouped.items())])
    opened = collections.defaultdict(list)
    original_at = {r["addr"]: r for r in original_rows or []}
    unresolved_open = []
    for row in rows:
        if row["status"] in ("todo", "stop"):
            original = original_at.get(int(row["address"], 16))
            if original is not None and original["tu"] is not None:
                opened[original["tu"]].append(row)
            elif row["tu"] and "|" not in row["tu"] and row["tu"] in files and files.count(row["tu"]) == 1:
                opened[files.index(row["tu"])].append(row)
            elif row["tu"]:
                unresolved_open.append(row)
    lines += ["", "## Largest open original TUs", "",
              "Open = todo + stop. Only resolved TUs are ranked. Repeated FILE names are distinguished by "
              "their zero-based FILE ordinal. %d open rows (%d bytes) have unresolved TU candidates and "
              "are excluded from this ranking." % (len(unresolved_open), sum(int(r["size"]) for r in unresolved_open)), ""]
    ranked = sorted(((i, len(rs), sum(int(r["size"]) for r in rs)) for i, rs in opened.items()),
                    key=lambda x: (-x[2], x[0]))[:40]
    lines += table(["original TU", "open rows", "open bytes"], [
        (files[i] + (" (FILE %d)" % i if files.count(files[i]) > 1 else ""), count, size)
        for i, count, size in ranked])
    unplaced = [r for r in rows if r["status"] == "todo" and not r["tu"] and not r["file"]]
    lines += ["", "## Unplaced functions", "",
              "%d todo rows, %d bytes have neither TU nor file (unplaced weak/inline functions)." % (
                  len(unplaced), sum(int(r["size"]) for r in unplaced)),
              "%d rows have unresolved TU candidates. %d non-library rows have shared ownership." % (
                  sum("|" in r["tu"] for r in rows), sum(r["owner"] == "shared" for r in rows)), "",
              "## Library translation units", "",
              "Exact FILE names classified as libraries follow. Namespace-only libstdc++ instantiations have "
              "no library TU. Unique upstream definitions resolve SDK functions whose C source layout "
              "does not follow the local-functions-at-end heuristic. Other mixed game/library candidate "
              "sets remain unresolved; names are never classified by a loose function-name prefix.", ""]
    lines += table(["original FILE symbol", "library"], [(name, tu_library(name))
                    for name in sorted(set(files)) if tu_library(name)])
    for title, items in (("Ambiguous name matches", ambiguous), ("Multiple source files", conflicts)):
        lines += ["", "## %s (%d)" % (title, len(items)), ""]
        lines += ["- " + item for item in items]
    return "\n".join(lines) + "\n"


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--binary", default=srv.DEFAULT_BINARY, required=srv.DEFAULT_BINARY is None)
    ap.add_argument("--ledger", default=LEDGER)
    ap.add_argument("--summary", default=SUMMARY)
    ap.add_argument("--bindings", default=BINDINGS)
    ap.add_argument("--open-functions", default=OPEN_FUNCTIONS)
    ap.add_argument("--static-names", default=STATIC_NAMES)
    ap.add_argument("--cache", default=os.path.join(REPO, "out/ledger-round2"))
    ap.add_argument("--check-console-defaults", action="store_true",
                    help="reject access/category and TU-final defaults differences from executed ELF initializers")
    ap.add_argument("--registered", help="compiled DEDICATED=1 metadata TSV from console_registered.py")
    args = ap.parse_args()
    head = subprocess.run(["git", "-C", REPO, "rev-parse", "--short", "HEAD"], check=True,
                          capture_output=True, text=True).stdout.strip()
    symbol_counts = {}
    files, syms = srv.load_symbols(args.binary, all_functions=True, counts=symbol_counts)
    paths = source_files()
    parser = cached_parser(args.cache)
    whole_parser = functools.lru_cache(maxsize=None)(lambda rel: parse_source(rel, parser))
    all_rows, _, ambiguous, conflicts, _, _ = srv.analyse(files, syms, paths=paths, whole=True,
                                                        parser=whole_parser)
    scoped, _, _, _, _, _ = srv.analyse(files, [s for s in syms if s["demangled"] not in ("_init", "_fini")],
                                       parser=whole_parser)
    scoped_at = {r["addr"]: r for r in scoped}
    all_rows = [scoped_at.get(r["addr"], r) for r in all_rows]
    refine_libraries(all_rows, files, library_sources(files))
    open_parser = functools.lru_cache(maxsize=None)(lambda rel: bf2_open.branch_parser(rel, whole_parser))
    body_matches = bf2_open.match_bodies(all_rows, paths, open_parser, scoped_at)
    console_report = evidence.match_consoles(all_rows, files, paths, args.binary, args.cache,
                                           parser=whole_parser)
    if args.check_console_defaults and console_report["defaults_errors"]:
        raise ValueError("console defaults disagreement:\n" + "\n".join(console_report["defaults_errors"]))
    body_matches += bf2_memory.match(all_rows, console_report["elf"], whole_parser)
    # Explicit pins can replace or reopen generic matches. Count each surviving body once.
    body_matches = list({r["addr"]: r for r in body_matches
                        if r["status"] in ("done", "chosen", "stop")}.values())
    bf2_omissions.apply(all_rows, console_report["elf"], whole_parser)
    bf2_omissions.annotate_open(all_rows, console_report["elf"])
    seen_bodies = {r["addr"] for r in body_matches}
    body_matches += [r for r in all_rows if r["addr"] not in seen_bodies and r.get("evidence") in (
        "typed-identity", "typedef-scope", "typedef-signature", "cited-identity", "anonymous-identity")]
    evidence.mark_generated(all_rows, paths, REPO)
    anonymous_tu.check(all_rows, paths)
    owners = tu_owners(files, paths)
    rows = make_ledger(all_rows, files, owners, read_ledger(args.ledger), head)
    for row in rows:
        if int(row["address"], 16) in scoped_at:
            row["owner"] = "srv"
    check_srv(rows, read_ledger(srv.LEDGER).values())
    open_functions = bf2_open.classify(rows, paths, open_parser)
    static_rows, static_counts = bf2_statics.report(bf2_statics.data_names(console_report["elf"]), paths, REPO)
    for path in (args.ledger, args.summary, args.bindings, args.open_functions, args.static_names):
        os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(args.ledger, "w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, FIELDS, lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    with open(args.summary, "w", encoding="utf-8") as f:
        f.write(summary(rows, files, syms, head, ambiguous, conflicts, original_rows=all_rows,
                        symbol_counts=symbol_counts, console_report=console_report, open_functions=open_functions,
                        body_matches=body_matches, static_names=static_counts))
    with open(args.static_names, "w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, bf2_statics.FIELDS, lineterminator="\n")
        writer.writeheader()
        writer.writerows(static_rows)
    with open(args.open_functions, "w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, bf2_open.FIELDS, lineterminator="\n")
        writer.writeheader()
        writer.writerows(open_functions)
    with open(args.bindings, "w", newline="", encoding="utf-8") as f:
        cols = "namespace,class,tu,initializer,instance,vtable,console_name,file,line,macro,evidence,target,open_reason,executor,binary_calls,receiver_slots,receiver_fields,receiver_cids,target_proved,binary_shape,source_shape,tu_evidence,list_evidence,source_list_tag,original_declaration,source_declaration,source_citations,receiver_citations,original_access,original_category,source_access,source_category".split(",")
        writer = csv.writer(f, lineterminator="\n")
        writer.writerow(cols)
        for r in console_report["classes"]:
            writer.writerow([r["key"][0], r["key"][1], r["tu"]] +
                            ["0x%08x" % r[k] if k in r else "" for k in ("init", "instance", "vtable")] +
                            [(r.get("prefix", "") + "." if r.get("prefix") else "") + r["name"],
                             r["file"] or r.get("candidate_file", ""), r.get("source_line", ""),
                             r.get("macro", ""), r["evidence"], r.get("target", ""), r["reason"],
                             "0x%08x" % r["executor"] if r.get("executor") is not None else "",
                             r.get("binary_calls", ""), r.get("receiver_slots", ""), r.get("receiver_fields", ""),
                             "/".join(sorted(r.get("cid_types", []))), int(r["target_proved"]),
                             r["binary_shape"], r.get("source_shape", ""), r.get("tu_evidence", ""),
                             r.get("list_link", ""), r.get("list_tag") or "",
                             "0x%08x" % r["declaration"] if r.get("declaration") is not None else "",
                             r.get("source_declaration") or "",
                             "/".join("0x%08x" % a for a in sorted(r.get("source_citations", set()))),
                             "/".join("0x%08x" % a for a in sorted(r.get("receiver_citations", set())))] +
                            list(r.get("defaults", (None, "", ""))[1:]) +
                            list(r.get("source_defaults", ("", ""))))
    if args.registered:
        import console_registered
        with open(args.bindings, newline="") as source, open(args.registered, newline="") as compiled:
            bindings = list(csv.DictReader(source))
            manifest = list(csv.DictReader(compiled, delimiter="\t"))
            counts, errors = console_registered.compare(bindings, manifest)
            orders, order_errors = console_registered.compare_order(bindings, manifest)
            errors += order_errors
        print("Original TU | ELF | compiled dedicated | missing | extra")
        for tu, count in counts.items():
            print(tu + " | " + " | ".join(map(str, count)))
        print("Original TU | list | ELF | compiled dedicated | order differences")
        for (tu, address), count in orders.items():
            print(tu + " | " + address + " | " + " | ".join(map(str, count)))
        if errors:
            raise ValueError("compiled console registration disagreement:\n" + "\n".join(errors))
    print("%d rows: %s" % (len(rows), ", ".join("%s %d" % kv for kv in sorted(
        collections.Counter(r["status"] for r in rows).items()))))


if __name__ == "__main__":
    main()
