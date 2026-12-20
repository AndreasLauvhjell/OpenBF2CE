#!/usr/bin/env python3
"""Tie BF2.exe functions to source, then verify explicit server-twin routes.

    python3 tools/tracks/client_bodies.py [--root PATH] [--verify-server-twins] [--check]

Standard library only. Console attribution reconstructs its primary PE exports.
BF2_RETAIL_GAME_DIR must name the original Windows 1.50 image folder when binary
exports are present. Source-only fixtures need no game installation.
--verify-server-twins rechecks every fallback candidate against both original
images, their exact range exports and conservative flow; failures remain untied.
Without this flag, only unchanged saved operand proofs are reused. `via` records the dedicated entry;
`near` remains an untied source-file hint, never evidence.
"""

import argparse
import collections
import contextlib
import csv
import io
from pathlib import Path
import re
import subprocess
import sys

import client_ledger as client
import rend_ledger as rend
import console_bindings as console
import client_classify as effects
import server_twins
import console_registration

FIELDS = "image,address,size,body,evidence,file,symbol,near,library,via".split(",")
BODIES = ("done", "chosen", "stop", "generated", "library", "artifact", "")
EVIDENCE = (effects.OWNER_DECISION, effects.ARTIFACT, *effects.GENERATED, *effects.LIBRARY, "pe-citation", "server-symbol", "name-map",
            "console-source", "console-registration", "ded-citation", "kind-lib", "review", "server-twin", "compiler-variant-twin")
DED_TAG = re.compile(r"\b(?:bf2_w32ded(?:\.exe)?|w32ded)\b", re.I)
IMAGE_PREFIX_BODIES = "tools/tracks/fixtures/image-prefix-bodies.csv"
DESCRIPTOR_INSTANCE = re.compile(
    r'(?P<comment>(?:^[ \t]*//[^\n]*\n)*)^[ \t]*(?:static\s+|(?P<descriptor>\w+)\(\)\s*:\s*)'
    r'ClassTypeDescriptor\s*<\s*(?P<type>[\w:]+)\s*,\s*(?P<base>[\w:]+)\s*>'
    r'(?:\s+\w+)?\s*\(\s*"[^"\n]+"\s*\)\s*(?:;|\{)', re.M)
DESCRIPTOR_MEMBER = re.compile(
    r'\b(?:BF2\.exe|PE|client)\s+(0x[0-9A-Fa-f]{6,8})\s+'
    r'(addInstance|removeInstance|getInstanceCount|getBaseType|create)\b')
DESCRIPTOR_BASE = re.compile(
    r'(?P<comment>(?:^[ \t]*//[^\n]*\n)*)^[ \t]*class\s+(?P<descriptor>\w+)\s*:\s*public\s+'
    r'ClassTypeDescriptor\s*<\s*(?P<type>[\w:]+)\s*,\s*(?P<base>[\w:]+)\s*>', re.M)


def descriptor_counters(pe, citations):
    """Require complete +/-1/load leaves on the same original static word."""
    if pe is None:
        return False
    words = []
    for member in ("addInstance", "removeInstance", "getInstanceCount"):
        addresses = [int(a, 16) for a, m in citations if m == member]
        if len(addresses) != 1:
            return False
        offset = pe.off(addresses[0])
        if offset is None:
            return False
        code = pe.data[offset:offset + 8]
        if member == "getInstanceCount":
            if not code.startswith(b"\xa1") or code[5:6] != b"\xc3":
                return False
            word = code[1:5]
        else:
            increment = member == "addInstance"
            unary = b"\xff\x05" if increment else b"\xff\x0d"
            arithmetic = b"\x83\x05" if increment else b"\x83\x2d"
            if not ((code.startswith(unary) and code[6:7] == b"\xc3") or
                    (code.startswith(arithmetic) and code[6:8] == b"\x01\xc3")):
                return False
            word = code[2:6]
        words.append(int.from_bytes(word, "little"))
    return len(set(words)) == 1 and pe.section(words[0]) == ".data"


def descriptor_image(root):
    if not (root / "out/name-map/exports/BF2exe/effects-ranges.tsv").exists():
        return None
    return effects.Image(effects.input_path(None, "BF2_RETAIL_GAME_DIR", "BF2.exe"))

# Issue #17 deliberately removed these device bodies from every image. Keep the
# archived definitions as evidence of that replacement, never as recovered live
# code. Other archive files and neighbouring functions remain excluded.
ARCHIVED_REPLACEMENTS = {
    "Code/Archive/NovintFalcon/IO/Input/FalconDevice.cpp": {
        0x006A52A0: "FalconDevice::updateCurrentState",
        0x006A4CE0: "FalconDevice::getNextInput",
        0x006A5C90: "FalconDevice::update",
        0x006A4EF0: "FalconDevice::init",
        0x006A51D0: "FalconDevice::FalconDevice",
        0x006A50D0: "FalconDevice::~FalconDevice",
        0x006A4CC0: "FalconDevice::readAxis",
        0x006A5270: "FalconDevice::release",
        0x006A4B70: "FalconDevice::activate",
        0x006A4B90: "FalconDevice::deActivate",
        0x006A5130: "FalconDevice::isActive",
        0x006A4C40: "FalconDevice::setInvertAxis",
        0x006A4C60: "FalconDevice::getInvertAxis",
        0x006A4C80: "FalconDevice::setAxisScale",
        0x006A4CA0: "FalconDevice::getAxisScale",
        0x006A4BA0: "FalconDevice::buttonDown",
        0x006A4BC0: "FalconDevice::buttonPressed",
        0x006A4C20: "FalconDevice::buttonReleased",
        0x006A4BE0: "FalconDevice::buttonPressedSampleLatency",
        0x005A2790: "hapticSign",
    },
}


def dedicated_comment(text):
    """Apply the renderer claim grammar only to explicitly named dedicated addresses."""
    text = rend.TAG_RE.sub(lambda m: "DEDIMAGE" if DED_TAG.fullmatch(m[0]) else "ELF", text)
    return text.replace("DEDIMAGE", "PE")


@contextlib.contextmanager
def source_root(root):
    # The reused parsers resolve repository-relative paths through their module root.
    old_mc, old_bl = rend.mc.REPO, rend.bl.REPO
    rend.mc.REPO = rend.bl.REPO = str(root)
    try:
        yield
    finally:
        rend.mc.REPO, rend.bl.REPO = old_mc, old_bl


def compared_image_prefix_bodies(root):
    """Addresses whose newly visible source definitions have a whole-body comparison."""
    path = root / IMAGE_PREFIX_BODIES
    if not path.is_file():
        return set()
    with path.open(newline="") as stream:
        return {(int(r[key], 16), r["file"], r["symbol"])
                for r in csv.DictReader(stream) for key in ("address", "server") if r.get(key)}


def source_claims(root, rows):
    """Reuse rend_ledger's own-address and stop rules over production source files."""
    renderer, _ = client.read_table(root / "docs/tracks/rend/ledger.csv", ("image", "address"))
    rend_addresses = {int(r["address"], 16) for r in renderer if r["image"] == "RendDX9.dll"}
    with source_root(root):
        paths = [p for p in rend.mc.files_under(["Code"])
                 if not {"Tests", "Archive", "Build"} & set(Path(p).parts)]
        paths.extend(p for p in ARCHIVED_REPLACEMENTS if (root / p).is_file())
        # Search the whole tree and parse every project file, so a header citation can
        # reach a definition with no citation of its own. As in rend_ledger.source_files,
        # upstream files without relevant citations need no function parsing.
        pools = {"BF2.exe": {int(r["address"], 16) for r in rows}, "RendDX9.dll": rend_addresses}
        ded_pool = {"BF2.exe": {int(r["server"], 16) for r in rows if r["server"]}, "RendDX9.dll": rend_addresses}
        selected = []
        for path in paths:
            text = rend.mc.read(path)
            project_source = ("/External/" not in path or "/External/BFMeme/" in path or
                              "/External/gameswf/SwiffPlayer/" in path)
            if (project_source or rend.addresses(text, pools) or rend.addresses(dedicated_comment(text), ded_pool) or
                    re.search(r"^\s*#\s*define\s+(?:BF2_|RD9_)", text, re.M)):
                selected.append(path)
        result = rend.mc.analyse_ex(selected)
    defs = result["defs"]
    index = collections.defaultdict(list)
    for d in defs:
        index[tuple(d["comps"][-2:]), d["nparams"]].append(d)
    pools = {
        "pe-citation": {int(r["address"], 16) for r in rows},
        "ded-citation": {int(r["server"], 16) for r in rows if r["server"]},
    }
    claims = {key: collections.defaultdict(list) for key in pools}
    # Restoring definitions after a conditional prefix also exposes old citations.
    # Require an explicit whole-body comparison before those gain a new client tie.
    compared = compared_image_prefix_bodies(root)

    def add(comment, d, kind):
        for evidence, addresses in pools.items():
            text = dedicated_comment(comment) if evidence == "ded-citation" else comment
            mine, _ = rend.claimed(text, {"BF2.exe": addresses, "RendDX9.dll": rend_addresses},
                                  d["file"] if evidence == "pe-citation" else "")
            if kind == "decl":
                # An unimplemented declaration does not establish a source body.
                continue
            if (kind == "macro" or d.get("stops") or id(d) in result["frontier_stopping"] or
                    rend.mc.TAG in d.get("body", "")):
                body = "stop"
            elif rend.CHOSEN in d.get("comment", ""):
                body = "chosen"
            else:
                body = "done"
            for order, (image, address) in enumerate(mine):
                if image != "BF2.exe":
                    continue
                if d.get("image_supplement") and (
                        address, d["file"], "::".join(d["comps"])) not in compared:
                    continue
                if d["file"] in ARCHIVED_REPLACEMENTS:
                    # Only an exact definition/address pair can establish a
                    # deliberate removal. Header and macro claims cannot do so.
                    expected = ARCHIVED_REPLACEMENTS[d["file"]].get(address)
                    if kind != "def" or "::".join(d["comps"][-2:]) != expected:
                        continue
                    body = "chosen"
                candidate = (order != 0, body, d["file"], "::".join(d["comps"]))
                if candidate not in claims[evidence][address]:
                    claims[evidence][address].append(candidate)

    for d in defs:
        add(d["comment"], d, "def")
    for decl in result["decls"]:
        for d in index.get((tuple(decl["comps"][-2:]), decl["nparams"]), []):
            add(decl["comment"], d, "def")
    for rel, line, text, name in result["invocations"]:
        add(text, {"file": rel, "comps": [name]}, "macro")
    for c in result["citations"]:
        add(c["comment"], {**c, "body": c["text"], "comps": [c["label"] or c["name"]]}, "citation")
    # Explicit member citations on concrete template instantiations name written
    # source bodies. Other addresses in the comment (factories, parents, callees)
    # must not be credited to a counter member.
    members = {d["comps"][-1] for d in defs
               if d["comps"][-2:-1] == ["ClassTypeDescriptor"]}
    pe = descriptor_image(root)
    for path in selected:
        text = (root / path).read_text(encoding="utf-8", errors="replace")
        instances = [*DESCRIPTOR_INSTANCE.finditer(text), *DESCRIPTOR_BASE.finditer(text)]
        for instance in instances:
            citations = DESCRIPTOR_MEMBER.findall(instance["comment"])
            counters = descriptor_counters(pe, citations)
            descriptor = instance.groupdict().get("descriptor")
            overrides = {d["comps"][-1] for d in [*defs, *result["decls"]]
                         if descriptor and d["comps"][-2:-1] == [descriptor]}
            for address, member in citations:
                a = int(address, 16)
                # A descriptor-member annotation is not a constructor citation,
                # even when the bytes or override checks refuse a template tie.
                claims["pe-citation"][a] = [c for c in claims["pe-citation"].get(a, [])
                                             if c[3].endswith("::" + member)]
                if (member in members and member not in overrides and
                        (member not in ("addInstance", "removeInstance", "getInstanceCount") or counters)):
                    label = (f'ClassTypeDescriptor<{instance["type"]}, '
                             f'{instance["base"]}>::{member}')
                    # The member rule identifies this citation more precisely than
                    # the generic constructor comment rule. Keep it first.
                    claims["pe-citation"][a] = [(-1, "done", path, label)]
    ordered = {e: {a: list(dict.fromkeys(c[1:] for c in sorted(candidates, key=lambda c: (c[0], c[2], c[3], c[1]))))
                   for a, candidates in book.items()} for e, book in claims.items()}
    return ordered, (len(paths), len(selected))


def generate(root, verify_twins=False):
    root = Path(root)
    rows = client.load_ledger(root / "docs/tracks/client/ledger.csv")
    server, _ = client.read_table(root / "docs/tracks/bf2/ledger.csv", ("symbol", "status", "file"))
    symbols = collections.defaultdict(list)
    for r in server:
        # todo is open; skip describes a jump stub, not an established source body.
        # Unknown final statuses are retained verbatim for downstream validation.
        if r["symbol"] and r["status"] not in ("", "todo", "skip"):
            candidate = (r["status"], r["file"], r["symbol"])
            if candidate not in symbols[r["symbol"]]:
                symbols[r["symbol"]].append(candidate)
    claims, files = source_claims(root, rows)
    classifications = {r["address"]: r for r in effects.classify(root)}
    console_claims, bindings, mixed = console.source_claims(root)
    mixed_addresses = set(mixed)
    name_path = root / "docs/tracks/client/names.csv"
    mapped = {}
    if name_path.exists():
        name_rows, _ = client.read_table(name_path, ("image", "address", "symbol"))
        for r in name_rows:
            if r["image"] != "BF2.exe":
                raise ValueError("name map contains a non-client image")
            if r["address"] in mapped:
                raise ValueError("name map contains a duplicate client address")
            mapped[r["address"]] = r["symbol"]
    out, conflicts = [], []
    available = collections.Counter()
    for r in rows:
        candidates = []
        address = int(r["address"], 16)
        console_matches = console_claims.get(address, [])
        console_files = {match[1] for match in console_matches}
        # Numbered anonymous ConsoleClass names repeat across original TUs.
        # A decoded console owner rules out a same-number name-map join to
        # another file, even when its public spelling now has a source tie.
        mapped_matches = [match for match in symbols.get(mapped.get(r["address"], ""), [])
                          if not console_files or match[1] in console_files]
        classification = classifications.get(r["address"])
        groups = (
            *(((classification["evidence"], [(classification["body"], "", "")]),)
              if classification else ()),
            ("pe-citation", claims["pe-citation"].get(int(r["address"], 16), [])),
            ("server-symbol", symbols.get(r["symbol"], []) if r["status"] != "skipped" else []),
            ("name-map", mapped_matches if address not in mixed_addresses else []),
            ("console-source", console_matches),
            ("ded-citation", claims["ded-citation"].get(int(r["server"], 16), []) if r["server"] else []),
            ("kind-lib", [("library", "", r["symbol"])] if r["kind"] == "lib" else []),
            ("review", [("done" if r["status"] == "present" else "chosen", r["file"], r["symbol"]) ]
             if r["status"] == "deliberate" or (r["status"] == "present" and r["file"]) else []),
        )
        for evidence, matches in groups:
            if matches:
                available[evidence] += 1
            candidates.extend((evidence, *match) for match in matches)
        # Evidence precedence is explicit; all differing classifications remain visible.
        if len({c[1] for c in candidates}) > 1:
            conflicts.append((r["address"], candidates))
        selected = candidates[0] if candidates else ("", "", "", r["symbol"])
        evidence, body, file, symbol = selected
        library = classification["library"] if classification else ""
        source_lib = effects.source_library(file)
        if source_lib:
            body, library = "library", source_lib
        out.append(dict(zip(FIELDS, (r["image"], r["address"], r["size"], body, evidence, file, symbol, "", library, ""))))
    # [CHOSEN, not recovered] Owner decision 2026-11-29: identical client code
    # counts through the recovered dedicated server, without asserting an ELF identity.
    twins = [r for r, b in zip(rows, out) if not b["body"] and r["server"] and
             r["kind"] in ("same", "minor", "diff")]
    routes = {}
    proof_context = {}
    failures = server_twins.verify(root, twins, routes=routes, ledger=rows,
                                  console_rows=bindings, source_bodies=out, proof_context=proof_context) if verify_twins else server_twins.saved(root, twins, rows, routes)
    available["compiler-variant-twin"] = sum(v == "compiler-variant-twin" for v in routes.values())
    available["server-twin"] = len(twins) - len(failures) - available["compiler-variant-twin"]
    candidates = {r['address'] for r in twins}
    for r, b in zip(rows, out):
        if r['address'] in candidates and r["address"] not in failures:
            b.update(body="done", evidence=routes.get(r['address'], "server-twin"), via=r["server"])
    registrations = {}
    if (root / 'tools/tracks/fixtures/console-registration-scope.csv').exists():
        registrations = (console_registration.verify(root, proof_context['operands'].correspondence)
                         if verify_twins else console_registration.saved(root))
    available['console-registration'] = len(registrations)
    apply_registrations(out, registrations)
    add_near(out)
    return out, summary(rows, out, conflicts, available, files, bindings, mixed,
                        failures, verify_twins)


def apply_registrations(bodies, registrations):
    for b in bodies:
        proof = registrations.get(b['address'])
        if proof and (not b['body'] or b['evidence'] in ('server-twin', 'compiler-variant-twin')):
            b.update(body='done', evidence='console-registration', file=proof['file'], symbol=proof['symbol'], via='')


def add_near(rows, limit=4096):
    """Both nearest tied entries must have files and be within the byte limit."""
    ordered = sorted(rows, key=lambda r: int(r["address"], 16))
    previous, following = {}, None
    for r in ordered:
        previous[r["address"]] = following
        if r["body"]:
            following = r
    following = None
    for r in reversed(ordered):
        r["near"] = ""
        if r["body"]:
            following = r
            continue
        before = previous[r["address"]]
        a = int(r["address"], 16)
        if (before and following and before["file"] and following["file"] and
                a - int(before["address"], 16) <= limit and
                int(following["address"], 16) - a <= limit):
            r["near"] = ";".join(sorted(set(before["file"].split(";") + following["file"].split(";"))))


def near_directory(row):
    dirs = set()
    for file in filter(None, row["near"].split(";")):
        parts = Path(file).parts
        dirs.add("/".join(parts[:3] if parts[:2] == ("Code", "BF2") else parts[:2]))
    return " + ".join(sorted(dirs)) or "no hint"


def untied_runs(rows):
    """Maximal consecutive untied ledger entries, bounded by tied entries."""
    runs, run = [], []
    for r in sorted(rows, key=lambda r: int(r["address"], 16)):
        if not r["body"]:
            run.append(r)
        elif run:
            runs.append(run)
            run = []
    if run:
        runs.append(run)
    return sorted(runs, key=lambda rs: (-client.totals(rs)[1], int(rs[0]["address"], 16)))


def twin_failure_summary(bodies, failures, verified=False):
    """Retain refusal accounting while distinguishing fresh and saved proofs."""
    if failures is None:
        return ["Image recheck: not requested; twin evidence requires unchanged saved operand proofs.", ""]
    passing = sum(r['evidence'] in ('server-twin','compiler-variant-twin') for r in bodies)
    count = passing + len(failures)
    prefix = (f'Image recheck: all {count:,} fallback candidates checked; ' if verified else
              f'Image recheck: not requested; saved operand decisions: {count:,} fallback candidates; ')
    return [prefix + f"{passing:,} passed, {len(failures):,} refused as twins. "
            "Other source routes may establish refused rows independently.", "", *client.table(
                ["Refusal reason", "Functions"], sorted(collections.Counter(failures.values()).items()))]


def summary(client_rows, bodies, conflicts, available, files, bindings=(), mixed=(), twin_failures=None,
            verified_twins=False):
    joined = [{**r, **b} for r, b in zip(client_rows, bodies)]
    columns = (*BODIES[:-1], "untied")
    for r in joined:
        r["body"] = r["body"] or "untied"
    unknown = sorted({r["body"] for r in joined} - set(columns))
    columns = (*columns, *unknown)
    untied = [r for r in bodies if not r["body"]]
    reviews = client.totals([r for r in bodies if r["evidence"] == "review"])
    lines = ["# Client source bodies", "",
             "Generated by `python3 tools/tracks/client_bodies.py`; do not edit by hand.", "",
             "One row per imported entry in [the BF2.exe ledger](ledger.csv). The separate review verdicts "
             "are unchanged. `done` means a source definition is tied to the original function "
             "or the owner accepts recovery through its dedicated-server twin; "
             "`chosen` is a deliberate replacement; `stop` is a body with a frontier or stopping call; "
             "`generated` is compiler-emitted code; `library` is library code; `artifact` is an "
             "individually verified non-function inventory entry. Artifacts retain the imported "
             "keys and sizes for bookkeeping and count as neither recovered nor generated code. "
             "`reviewed-non-entry` requires an explicit address/size list, the containing table or "
             "function, its complete byte hash and the original image hash. A blank body is untied. "
             "These ties do not establish comparison, testing, equivalence or gameplay coverage.", "",
             "Exact non-entry, compiler-helper and identified-library classifications precede source ties. "
             "The remaining evidence is selected in this order: `pe-citation`, `server-symbol`, `name-map`, `console-source`, `ded-citation`, "
             "`kind-lib`, `review`. Only a row still without a body can use `server-twin` or `compiler-variant-twin`. "
             "All candidates with differing body classifications are listed below. "
             "Within one class, a comment's first address precedes extra address-list claims, "
             "then source path and symbol break ties deterministically.", "",
             f"The scan searches {files[0]:,} production source/header files under `Code/` and parses "
             f"{files[1]:,}: all project sources plus upstream files with candidate citations or "
             "BF2/RD9 macro definitions. Test, archive and build directories are excluded except "
             f"the {sum(len(entries) for entries in ARCHIVED_REPLACEMENTS.values())} exact archived Novint "
             "definition/address pairs removed under issue #17; "
             "those archived definitions establish chosen replacements only. "
             "PE citations reuse `rend_ledger.claimed`: "
             "the first function-entry address in the attached comment and its explicit address lists. "
             "Header claims resolve by the same last-two-name-components and parameter-count rule. "
             "Declarations without definitions and callee-only citations do not tie a body. Stop and "
             "chosen classification reuse the renderer rules; conditional paths are not evaluated.", "",
             "Explicitly named counter, base-getter and factory citations attached to a concrete "
             "`ClassTypeDescriptor<T, Base>` instantiation also tie its written template members "
             "at that instantiation's file. The template member must have a definition. Unnamed "
             "addresses and cited parents or constructors are not claimed by this rule.", "",
             "`server-symbol` is an exact Linux symbol join to the server ledger's final status, read "
             "by column name. Unverified sampled `skipped` client names, `todo` and jump-stub `skip` server rows supply no body tie. Unknown final statuses "
             "pass through unchanged. `name-map` joins the accepted symbol in [names.csv](names.csv) "
             "to that same server status table; quarantined candidates are never read. "
             "A decoded console owner excludes name-map matches to another source file: "
             "anonymous numbered ConsoleClass names repeat across original TUs. "
             "`console-source` reads decoded client console constructors and virtual hooks, requiring "
             "one source macro invocation or explicit binding-class construction with exactly the same public console spelling and compatible "
             "type and argument limits. Local wrappers must expand to the console metadata helper. "
             "It labels the macro body done at its invocation file. Every class owning a folded hook "
             "must have such a source tie; inherited base-interface methods are excluded. Handwritten "
             "classes follow explicit constructor parameters, base initializers and inherited constructors; "
             "unsupported expressions and incompatible metadata abstain. Repeated spellings in either "
             "image or source require "
             "a constructor's exact list insertion, a module init registering that list, and a source "
             "invocation tag resolved by the same module's accessor; static/dynamic constructor "
             "metadata must also be decoded in source and agree. The client module is identified "
             "by an installed primary vtable and its getClassList's exact registry spelling set, not "
             "by a server registration. Receiver CIDs veto known disagreements; own PE target citations "
             "and receiver-relative field offsets can distinguish remaining candidates. Source field "
             "offsets require an explicit PE/BF2.exe annotation inside the named class; generic and "
             "ELF-only layout comments supply no client offset. Relative order "
             "requires two monotone anchors identifying the original defaults block and current "
             "declaration block. Reordered blocks abstain. Equal multiplicity of identical invocations "
             "and identical complete constructor/virtual-hook instructions permits interchangeable "
             "source lines within an independently identified block. No generated binding-class number or current source "
             "line equality supplies a tie. One source invocation cannot credit two image registrations; "
             "unresolved multiplicity disagreements remain open. "
             "The separate `console-registration` route checks the fixed 145-row constructor/hook population. "
             "It preserves registered capitalization, follows CRT/instance/vtable/list ownership, and checks "
             "exact access, category, kind, dynamic status, arity and argument/return type spellings. "
             "A complete instruction template must establish the particular inventoried constructor or hook. "
             "Proved families include scalar static properties on independently named fields, "
             "zero-argument string commands with an independently source-tied target, method constructors "
             "with complete result initialization/type literals/list insertion/conversion indices and an "
             "independently source-established vtable operation, and the optional integer-argument converter. "
             "Constructor proofs do not establish executor, formatter or converter hooks. Other shapes remain "
             "missing proof; a metadata match alone never admits them. "
             "[The remaining proof gaps](console-registration-gaps.md) name unsupported forms and source registrations. Every folded owner "
             "must pass. [The complete audit](console-registration.csv) and "
             "[unjudged accepted list](console-registration-holdout.csv) retain all decisions. "
             "`ded-citation` uses the same claim grammar, accepting only "
             "explicit `bf2_w32ded[.exe]` or `w32ded` image tags; an unqualified PE address is not "
             "assumed to be dedicated. Definitions newly exposed after conditional image prefixes "
             "need a whole-body comparison in `tools/tracks/fixtures/image-prefix-bodies.csv` "
             "before their old citations can establish a client tie. An unrelated citation stays open. "
             "`kind-lib` is classification from the client table, not a "
             "source-file match. `review` is the ledger's recorded per-function source review: "
             "`present` with a file supplies `done`, and `deliberate` supplies `chosen`. "
             "It is not a mechanical binary tie; its selected counts are reported separately below.", "",
             f"Tied or classified: {len(bodies) - len(untied):,} inventory rows. Untied: {len(untied):,} "
             f"functions / {client.totals(untied)[1]:,} retail bytes. Bytes sum function sizes, "
             "not disjoint image coverage.", "",
             f"Recorded reviews supply {reviews[0]:,} of those classifications / {reviews[1]:,} retail bytes; "
             "they are counted separately from mechanical evidence in the Evidence table.", "",
             "## Server twins", "",
             "`server-twin` means the same code as the paired `bf2_w32ded.exe` function, "
             "counted as recovered through the dedicated server by owner decision 2026-11-29. "
             "The tie to a particular Linux function is not established per row. Only ledger "
             "`kind=same` with a nonempty `server` entry qualifies through the original export check. "
             "With image verification, `same`, `minor` and `diff` can qualify through corrected flow extents. "
             "`via` carries that dedicated entry; it supplies neither a source file nor a Linux name. "
             "`unmatched`, `ded-extra`, `layout`, `stub` and `lib` do not qualify through these routes.", "",
             "The ledger imports `kind` verbatim from the private quoted review TSV "
             "(`client_ledger.import_table`); its `same` means only the recorded judgment "
             "'same as the paired dedicated-server function'. The public ledger has no comparison "
             "algorithm, masked-byte hash or server function extent. The import drops private "
             "`match`/`basis` fields and does not recheck the images. It cannot establish that "
             "the original judgment meant byte-identical after relocation masking.", "",
             "The fixed originally untied `diff` population is separately rechecked by "
             "`diff_pairs.py`; [diff-kinds-summary.md](diff-kinds-summary.md) records its results and hold-out. "
             "Its explicit `--apply-normalization` operation can correct `kind` to `same` after complete "
             "byte/mask agreement and thirty current instruction judgments. These corrections preserve "
             "the historical source verdict and commit; current kinds can therefore differ from the original import.", "",
             "`--verify-server-twins` independently checks every fallback candidate using "
             "`BF2_RETAIL_GAME_DIR` and both images' `out/name-map/exports/*/effects-ranges.tsv` "
             "and SHA-256 identities in `effects-image.tsv`. "
             "The individually inspected missing event-maker ranges in `server_twins.py` supplement "
             "the dedicated export only when both its original image hash and each complete body "
             "hash agree. Both complete bodies must have equal "
             "relative range boundaries and lengths; the client range sum must equal its ledger size. "
             "Fresh `objdump -d -M intel` instruction bytes must cover every range. PE HIGHLOW "
             "relocation words and external relative CALL/JMP/Jcc operands are masked; internal "
             "branch displacements, opcodes, other constants and field offsets remain. Both masks "
             "and all remaining bytes must match. No prefix-only or next-entry comparison is used. "
             "Every masked operand is separately compared by `twin_operands.py`. For refused candidates, `pe_flow.py` "
             "restarts objdump at the entry and every flow target, follows returning delete calls, stops "
             "at proved non-returning imports/wrappers, follows bounded switches and preserves established tail jumps. "
             "An unknown jump beyond the search budget refuses the pair. Ordered switch destinations must agree; "
             "Reachable bytes must equal the imported size; only jumped-over fixed EBX/ESP/ECX LEA, MOV EDI,EDI, "
             "NOP and INT3 alignment encodings may be holes. The twenty irregular extents are excluded. "
             "The resulting complete range shapes and masked bytes must agree. "
             "Missing ranges, incomplete decoding and mismatches refuse the fallback. Every callee requires "
             "a counterpart, independently of whether its own body row passes. Body equality is tried first, "
             "then an exact independent source-function identity, an established vtable slot or import, or "
             "a pair determined by two already completed caller proofs, including their operands. "
             "Imported server symbols cannot seed client identities. A single dual-PE citation cannot "
             "rescue a failed body proof. Caller positions must determine their target pair independently "
             "of imported ledger pairings; the current root never counts as its own witness. "
             "Import thunks must be complete terminal jumps, with only the documented optional frame. "
             "Unproven pairings are missing proof. "
             "Body proofs use decoded flow extents even for the exported-range route and "
             "entries absent from the export. Memoised dependency graphs have no call-depth bound. "
             "Strongly connected groups use coinduction: assume every pairing in a group while comparing "
             "each body, then accept only if every member and outgoing dependency passes (bisimulation). "
             "Cached proofs replay global-map requirements in the current root transaction. Imports compare module "
             "(case insensitive) and symbol name (case sensitive). Function-pointer immediates use the "
             "same target rule. Direct memory operands compare their instruction-proved widths. Address-taken "
             "read-only objects use a reference census computed once per image. A plain absolute scalar "
             "reference proves its accessed width. Scaled-index addressing, LEA and materialized/escaped "
             "base pointers need the next independently referenced object, skipping references only from "
             "the base's own users or from inside the object. An unavailable bound refuses. Objects need equal lengths, "
             "bytes and relocation positions, with each relocated word checked through the target rule. "
             "Nonempty printable narrow and UTF-16 strings must occupy their whole reference-bounded "
             "object, allowing only zero padding to the next four-byte alignment. A short printable prefix "
             "cannot hide a data tail. Genuine one-character strings end at their next referenced object "
             "after the terminator/padding, so different neighbours are excluded. Vtables ignore interior "
             "slot references and compare all leading relocated code slots, ending at the next table's "
             "proved RTTI locator or a non-code word in both images. Unknown ends and unequal slot counts "
             "are missing proof. Writable `.data` identity requires complete correspondence of reference-function "
             "sets unless independently typed exception metadata establishes its name and format bound. "
             "The exception route requires consumed ThrowInfo/CatchableType records in each image, a complete "
             "decorated name and a type_info vptr whose RTTI, slots and callees remain checked dependencies. "
             "RTTI table identities include the complete hierarchy and locator offset, including secondary bases. "
             "Zlib CRC subarrays use the complete checked-in 2048-word initializer and complete base getter in "
             "each image; partial constants or indexed accesses cannot establish those bounds. "
             "Other writable identities require complete correspondence of reference-function "
             "sets, through function pairs proved under this route. At least two already-established "
             "user pairs are required without an independent anchor. A single-user or circular identity "
             "requires equal nonzero initial value and size, or equal displacements between two established "
             "neighbour mappings (within 256 bytes). Neighbour anchors also need their own complete proofs. "
             "Every nonzero writable initializer compares all bytes/relocations using the target rule for "
             "function pointers. PE virtual zero-fill is explicit. A census before proof and a final conflict "
             "settlement refuse every consumer of a conflicting one-to-one mapping, regardless of processing order. "
             "[twin-operand-recheck.csv](twin-operand-recheck.csv) lists decisions including every fixed "
             "export/flow/variant row; [twin-operand-holdout.csv](twin-operand-holdout.csv) lists every "
             "accepted callee fallback, coinductive group, object and global-map dependency with judgment pending. "
             "Stack-cleanup dependencies remain pending there too. "
             "[twin-proof-summary.md](twin-proof-summary.md) separates observed differences from missing proofs "
             "and compares the fixed route populations against their prior results.", ""]
    lines += ["`compiler-variant-twin` is the owner-approved compiler-options route. It removes only "
              "the dedicated VC7.1 /GS cookie instrumentation (load-config cookie and byte-attested check), "
              "proved EBP frame setup/teardown and fixed alignment instructions. Stack operands are mapped "
              "to the same entry-relative cells, excluding only saved EBP and the cookie cell. Direct-call "
              "cleanup reads agreeing RET immediates in complete callee flow, following known direct tails; unknown cleanup or joins "
              "discard ESP knowledge, and an ambiguous stack reference refuses the pair. "
              "All remaining instruction order, registers, field offsets "
              "and scalar immediates must agree, with actual PE relocation operands retained as masks. "
              "Masked references use the same operand checks as the export and flow routes. "
              "No peephole equivalence, register renaming or block reorder is accepted. "
              "[twin-routes.csv](twin-routes.csv) records each checked candidate, extent, refusal and "
              "per-instruction stack-slot witness. Both new rules require their thirty-row seeded "
              "instruction hold-outs in `twin-route-holdout.csv`, bound to their fixed original populations. "
              "Tightening can refuse a previously judged row; new dependencies remain unjudged. "
              "The original export-pass scope and non-returning extent controls remain unchanged, "
              "and the call/layout negative controls must remain refused. The external Ghidra project is "
              "read-only: the documented exporter reads existing function bodies, so the delete-thunk "
              "extent correction is computed here rather than changing the project.", ""]
    twins = [r for r in bodies if r["evidence"] == "server-twin"]
    variants = [r for r in bodies if r['evidence'] == 'compiler-variant-twin']
    lines += client.table(["Evidence", "Functions", "Retail bytes"], [("server-twin", *client.totals(twins))])
    if variants:
        lines += client.table(["Evidence", "Functions", "Retail bytes"], [("compiler-variant-twin", *client.totals(variants))])
    lines += twin_failure_summary(bodies, twin_failures, verified_twins)
    lines += ["Regenerate with `BF2_RETAIL_GAME_DIR` and `BF2_LINUX_SERVER_DIR` configured. "
              "Use `--verify-server-twins` for both generation and `--check` to reproduce image-checked "
              "output; omitting it reuses saved operand proofs only for unchanged comparison inputs. "
              "Missing or stale proofs leave rows open.", "", "```sh",
              "python3 tools/tracks/class_registry.py",
              "python3 tools/tracks/client_classify.py",
              "python3 tools/tracks/console_bindings.py",
              "python3 tools/tracks/name_map.py --skip-growth-diagnostics",
              "python3 tools/tracks/client_bodies.py --verify-server-twins",
              "python3 tools/tracks/class_slots.py",
              "python3 tools/tracks/untied_report.py",
              "python3 tools/tracks/client_ledger.py",
              "python3 tools/tracks/progress.py",
              "python3 tools/tracks/progress.py --check", "```", ""]
    lines += ["## Kind by body", "", "Each cell is functions / retail bytes.", ""]
    lines += client.matrix(joined, "kind", client.KINDS, "body", columns)
    lines += ["## Untied address hints", "",
              "`near` lists the source files of the nearest tied entry before and after an untied "
              "function, only when both entries have source files and both start addresses are within "
              "4,096 bytes of its start. This is a linker object-order hint, never a tie. "
              "Different directories at the two ends form a combined group; no ownership is guessed. "
              "Cells are functions / retail bytes. Other kinds are reported in the full matrix above.", ""]
    groups = collections.defaultdict(list)
    for r in joined:
        if r["body"] == "untied":
            groups[near_directory(r)].append(r)
    lines += client.table(["Hint directory", "same", "diff / minor", "unmatched"], [
        (directory, *(" / ".join(f"{x:,}" for x in client.totals([r for r in rs if r["kind"] in ks]))
                      for ks in (("same",), ("diff", "minor"), ("unmatched",))))
        for directory, rs in sorted(groups.items())])
    runs = untied_runs(bodies)
    lines += ["## Runs without tied functions", "",
              "A run is a maximal sequence of consecutive untied ledger entries in address order; "
              "an intervening tied entry ends it. Addresses are entry points, not assumed contiguous "
              "function ranges. The end below is the last entry, not an exact coverage boundary.", "",
              f"{len(runs):,} runs contain {sum(map(len, runs)):,} untied functions / "
              f"{client.totals(untied)[1]:,} retail bytes; "
              f"{sum(not r['near'] for r in untied):,} untied functions have no two-sided hint. "
              "The ten largest runs by summed function bytes are:", ""]
    lines += client.table(["First entry", "Last entry", "Functions", "Retail bytes", "Entry span"], [
        (rs[0]["address"], rs[-1]["address"], *client.totals(rs),
         int(rs[-1]["address"], 16) - int(rs[0]["address"], 16)) for rs in runs[:10]])
    lines += ["## Client status by body", ""]
    lines += client.matrix(joined, "status", client.STATUSES, "body", columns)
    lines += ["## Evidence", "", "Available counts overlap; selected counts do not.", ""]
    lines += client.table(["Evidence", "Selected functions", "Selected retail bytes", "Available functions"], [
        (e, *client.totals([r for r in bodies if r["evidence"] == e]), available[e]) for e in EVIDENCE])
    lines += ["## Compiler and linked-library classifications", "",
              "[classified.csv](classified.csv) records addresses and primary evidence locators. `init-table` "
              "requires an actual `_initterm` table entry. `exit-registration` requires a constant callback "
              "registered by one of those initializers through the inspected onexit/atexit adapters. "
              "Outside the CRT table, it requires an immediate callback push followed within 64 bytes "
              "by a proved registrar call. The complete PE byte span permits only MOV reg32,imm32 "
              "(excluding ESP), MOV absolute-data,EAX or MOV absolute-data,reg32 between them. The complete callback must "
              "be MOV ECX,writable-static followed by a tail "
              "jump to a function/import, or a null-checked imported deallocation of a static pointer "
              "triple, ADD ESP,4 and three zero stores. Its exact 49-byte encoding is checked, including "
              "ADD ESP,4 omitted by the instruction export; tail cleanups require their exact 10/11 bytes. "
              "Registration alone does not classify an arbitrary "
              "callback; an address interval or external list supplies no evidence. "
              "`eh-unwind` requires a validated EH3 table action and exclusively exception-table references. "
              "The inspected client has no non-null unwind-map actions. Scalar deleting wrappers require "
              "the complete flag-test/destructor/deallocation/return pattern. `eh-catch-funclet` separately "
              "requires a validated EH3 HandlerType entry with exclusively exception-table references; "
              "it classifies the compiler's separate catch function, not the enclosing source function. "
              "Vector wrappers are not "
              "classified without an exact attested rule. `generated` makes no claim about the static "
              "object or class behind the helper. Source bodies may exist for those objects' constructors "
              "and destructors even though no source function exists for the helper itself.", "",
              "[function-kinds.csv](function-kinds.csv) separately audits the fixed untied `same` scope. "
              "Its generated/library decisions require independent instruction/referral rules in both "
              "original PEs and a current fixed-seed hold-out with every verdict right. "
              "`function-kind-generated` and `function-kind-library` are bound to both complete image "
              "hashes, the individual inspection spans, the classifier and the reviewed population. "
              "Those inspection spans never supplement server-twin ranges. The residual hand list "
              "includes unrecognized compiler/library candidates and does not certify written engine code.", "",
              "Library literals and numeric arrays are derived from the vendored sources, never copied "
              "into these tables. Individually listed compiler, STL and vendor bodies require the "
              "complete BF2.exe SHA-256, an exact function entry and matching exported size/range sum. "
              "Their details name the template shape or library evidence; they do not extend to neighbours. "
              "`classification_audit.py` checks proposed TSV entries against raw disassembly, primary exports, "
              "runtime patterns, console tables and upstream library evidence, and emits a private report "
              "with deterministic instruction samples. It never changes the classification tables. "
              "A literal must belong to one library only across the source corpus, "
              "contain at least 24 bytes and 12 letters, occur exactly once in the PE, and be referenced "
              "by the function's instructions. Numeric arrays require at least 64 exact bytes, eight "
              "distinct values and a unique PE occurrence. Only hashes and reference addresses are "
              "published. Explicit Ghidra runtime/STL names are accepted under the small-image ledger's "
              "same whitelist. No surrounding address block is classified from sparse anchors. "
              "Source ties into vendored libraries are `library`, even when that upstream definition "
              "is present. The `library` column names identified libraries; legacy `kind-lib` rows "
              "without individual identification keep it blank.", ""]
    lines += client.table(["Library", "Evidence", "Functions", "Retail bytes"], [
        (lib or "unidentified (legacy)", ev, *client.totals([r for r in bodies if r["body"] == "library" and
             r["library"] == lib and r["evidence"] == ev]))
        for lib, ev in sorted({(r["library"], r["evidence"]) for r in bodies if r["body"] == "library"})])
    client_bindings = [r for r in bindings if r["image"] == "BF2.exe"]
    lines += ["## Console bindings", "",
              f"Decoded: {len(client_bindings):,} client registrations. "
              f"Unique Linux class ties: {sum(bool(r['linux_class']) for r in client_bindings):,}. "
              f"Source-tied registrations: {sum(bool(r['file']) for r in client_bindings):,}. "
              f"Neither: {sum(not r['file'] and not r['linux_class'] for r in client_bindings):,}. "
              f"{len(mixed):,} distinct constructor/hook functions have at least one owner without "
              "a proved compatible source invocation and supply no console-source tie. "
              "These counts are registrations and distinct functions respectively; they are not summed.", "",
              "Reader-facing source locators and proved targets are in [console-bindings.csv](console-bindings.csv). "
              "`out/name-map/console-bindings-raw.csv` retains instance/vtable addresses, slots and raw operands. "
              "`out/name-map/console-pairs.csv` retains each Linux slot relation, including "
              "multiple classes folded into one PE function. No name/size similarity is used.", "",
              "Source matching includes macros and decoded handwritten constructors. Unsupported "
              "handwritten designs stay open; a missing source match alone does not prove the "
              "implementation is absent.", ""]
    by_address = {int(r["address"], 16): r for r in bodies}
    rules_at = collections.defaultdict(set)
    for r in client_bindings:
        if r["file"]:
            for address in [r["constructor"], *r["slots"].split(";")]:
                rules_at[int(address, 16)].add(r.get("source_rule") or "unique")
    selected_rules = collections.Counter(" + ".join(sorted(rules_at[int(r["address"], 16)]))
                                         for r in bodies if r["evidence"] == "console-source")
    registration_rules = collections.Counter(r.get("source_rule") or "unique" for r in client_bindings if r["file"])
    lines += ["Source matching rules count registrations. Selected function groups count each physical "
              "`console-source` row once, using the combined rules of its binding owners; a folded "
              "function can have owners tied by different rules.", ""]
    lines += client.table(["Rule", "Source-tied registrations"], [(rule, registration_rules[rule]) for rule in console.SOURCE_RULES])
    lines += [""] + client.table(["Owner rules", "Selected physical functions"], sorted(selected_rules.items()))
    lines += ["## Decoded console members", "",
              "Physical ledger functions may occur in several rows below when folding shares a body. "
              "Inherited base-interface members can use other evidence. A missing or incompatible "
              "source owner blocks a console-source tie for every class sharing that physical hook.", ""]
    member_rows = []
    for n, member in [(-1, "constructor"), *enumerate(console.SLOTS)]:
        addresses = {int(r["constructor"] if n < 0 else r["slots"].split(";")[n], 16) for r in client_bindings}
        rs = [by_address[a] for a in sorted(addresses) if a in by_address]
        open_rows = [r for r in rs if not r["body"]]
        member_rows.append((member, len(rs), len(rs) - len(open_rows), *client.totals(open_rows)))
    lines += client.table(["Member", "Physical ledger functions", "Tied or classified", "Untied", "Untied retail bytes"], member_rows)
    lines += ["### Client bindings without a source invocation", "",
              "Exact case-sensitive public spellings with no supported source construction in the scan.", ""]
    missing = collections.Counter(r["console_name"] for r in client_bindings if r["source_reason"] == "no invocation")
    lines += client.table(["Console name", "Registrations"], sorted(missing.items()))
    lines += ["### Ambiguous or incompatible invocations", ""]
    lines += client.table(["Console name", "Reason"], sorted({(r["console_name"], r["source_reason"])
                          for r in client_bindings if r["source_reason"] not in ("", "no invocation")}))
    directories = collections.Counter(str(Path(r["file"]).parent) for r in bodies if r["body"] and r["file"])
    lines += ["## Source directories with the most tied functions", "",
              "Rows classified without a source file are excluded.", ""]
    lines += client.table(["Source directory", "Functions"], sorted(directories.items(), key=lambda kv: (-kv[1], kv[0]))[:30])
    lines += ["## Conflicting body classifications", "", f"{len(conflicts):,} client functions have differing candidates. "
              "The CSV uses the stated evidence order; the candidates below retain the disagreement.", ""]
    lines += client.table(["Client address", "Candidates (evidence: body; file; symbol)"], [
        (address, "; ".join(f"{e}: {b}; {f or '(no file)'}; {s}" for e, b, f, s in candidates))
        for address, candidates in conflicts])
    return "\n".join(lines)


def csv_text(rows):
    out = io.StringIO(newline="")
    writer = csv.DictWriter(out, FIELDS, lineterminator="\n")
    writer.writeheader()
    writer.writerows(rows)
    return out.getvalue()


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=client.REPO)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--verify-server-twins", action="store_true",
                        help="recheck every fallback against original PE images and exact range exports")
    args = parser.parse_args(argv)
    try:
        rows, text = generate(args.root, verify_twins=args.verify_server_twins)
        outputs = (("bodies.csv", csv_text(rows)), ("bodies-summary.md", text))
        valid = True
        for name, expected in outputs:
            path = args.root / "docs/tracks/client" / name
            if args.check:
                valid = client.check_text(path, expected) and valid
            else:
                path.write_text(expected, encoding="utf-8")
        return 0 if valid else 1
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        print(f"client_bodies.py: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
