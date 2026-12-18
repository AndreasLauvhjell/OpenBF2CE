#!/usr/bin/env python3
"""Tie BF2.exe functions to source, then fall back to identical server twins.

    python3 tools/tracks/client_bodies.py [--root PATH] [--verify-server-twins] [--check]

Standard library only. Console attribution reconstructs its primary PE exports.
BF2_RETAIL_GAME_DIR must name the original Windows 1.50 image folder when binary
exports are present. Source-only fixtures need no game installation.
--verify-server-twins rechecks every fallback candidate against both original
images and their exact range exports; failures remain untied. Without this flag,
the imported ledger comparison is trusted. `via` records the dedicated entry;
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

FIELDS = "image,address,size,body,evidence,file,symbol,near,library,via".split(",")
BODIES = ("done", "chosen", "stop", "generated", "library", "")
EVIDENCE = (*effects.GENERATED, *effects.LIBRARY, "pe-citation", "server-symbol", "name-map",
            "console-source", "ded-citation", "kind-lib", "review", "server-twin")
DED_TAG = re.compile(r"\b(?:bf2_w32ded(?:\.exe)?|w32ded)\b", re.I)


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


def source_claims(root, rows):
    """Reuse rend_ledger's own-address and stop rules over production source files."""
    renderer, _ = client.read_table(root / "docs/tracks/rend/ledger.csv", ("image", "address"))
    rend_addresses = {int(r["address"], 16) for r in renderer if r["image"] == "RendDX9.dll"}
    with source_root(root):
        paths = [p for p in rend.mc.files_under(["Code"])
                 if not {"Tests", "Archive", "Build"} & set(Path(p).parts)]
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

    def add(comment, d, kind):
        for evidence, addresses in pools.items():
            text = dedicated_comment(comment) if evidence == "ded-citation" else comment
            mine, _ = rend.claimed(text, {"BF2.exe": addresses, "RendDX9.dll": rend_addresses},
                                  d["file"] if evidence == "pe-citation" else "")
            if kind == "decl":
                # An unimplemented declaration does not establish a source body.
                continue
            if (kind == "macro" or d.get("stops") or id(d) in result["stopping"] or
                    rend.mc.TAG in d.get("body", "")):
                body = "stop"
            elif rend.CHOSEN in d.get("comment", ""):
                body = "chosen"
            else:
                body = "done"
            for order, (image, address) in enumerate(mine):
                if image != "BF2.exe":
                    continue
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
        classification = classifications.get(r["address"])
        groups = (
            *(((classification["evidence"], [(classification["body"], "", "")]),)
              if classification else ()),
            ("pe-citation", claims["pe-citation"].get(int(r["address"], 16), [])),
            ("server-symbol", symbols.get(r["symbol"], []) if r["status"] != "skipped" else []),
            ("name-map", symbols.get(mapped.get(r["address"], ""), [])
             if int(r["address"], 16) not in mixed_addresses else []),
            ("console-source", console_claims.get(int(r["address"], 16), [])),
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
    twins = [r for r, b in zip(rows, out) if not b["body"] and r["kind"] == "same" and r["server"]]
    failures = server_twins.verify(root, twins) if verify_twins else {}
    available["server-twin"] = len(twins) - len(failures)
    for r, b in zip(rows, out):
        if not b["body"] and r["kind"] == "same" and r["server"] and r["address"] not in failures:
            b.update(body="done", evidence="server-twin", via=r["server"])
    add_near(out)
    return out, summary(rows, out, conflicts, available, files, bindings, mixed,
                        failures if verify_twins else None)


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


def summary(client_rows, bodies, conflicts, available, files, bindings=(), mixed=(), twin_failures=None):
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
             "One row per function in [the BF2.exe ledger](ledger.csv). The separate review verdicts "
             "are unchanged. `done` means a source definition is tied to the original function "
             "or the owner accepts recovery through its dedicated-server twin; "
             "`chosen` is a deliberate replacement; `stop` is a body with a frontier or stopping call; "
             "`generated` is compiler-emitted code; `library` is library code. A blank body is untied. "
             "These ties do not establish comparison, testing, equivalence or gameplay coverage.", "",
             "Exact compiler-helper and identified-library classifications precede source ties. "
             "The remaining evidence is selected in this order: `pe-citation`, `server-symbol`, `name-map`, `console-source`, `ded-citation`, "
             "`kind-lib`, `review`. Only a row still without a body can use `server-twin`. "
             "All candidates with differing body classifications are listed below. "
             "Within one class, a comment's first address precedes extra address-list claims, "
             "then source path and symbol break ties deterministically.", "",
             f"The scan searches {files[0]:,} production source/header files under `Code/` and parses "
             f"{files[1]:,}: all project sources plus upstream files with candidate citations or "
             "BF2/RD9 macro definitions. Test, archive and build directories are excluded. "
             "PE citations reuse `rend_ledger.claimed`: "
             "the first function-entry address in the attached comment and its explicit address lists. "
             "Header claims resolve by the same last-two-name-components and parameter-count rule. "
             "Declarations without definitions and callee-only citations do not tie a body. Stop and "
             "chosen classification reuse the renderer rules; conditional paths are not evaluated.", "",
             "`server-symbol` is an exact Linux symbol join to the server ledger's final status, read "
             "by column name. Unverified sampled `skipped` client names, `todo` and jump-stub `skip` server rows supply no body tie. Unknown final statuses "
             "pass through unchanged. `name-map` joins the accepted symbol in [names.csv](names.csv) "
             "to that same server status table; quarantined candidates are never read. "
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
             "`ded-citation` uses the same claim grammar, accepting only "
             "explicit `bf2_w32ded[.exe]` or `w32ded` image tags; an unqualified PE address is not "
             "assumed to be dedicated. `kind-lib` is classification from the client table, not a "
             "source-file match. `review` is the ledger's recorded per-function source review: "
             "`present` with a file supplies `done`, and `deliberate` supplies `chosen`. "
             "It is not a mechanical binary tie; its selected counts are reported separately below.", "",
             f"Tied or classified: {len(bodies) - len(untied):,} functions. Untied: {len(untied):,} "
             f"functions / {client.totals(untied)[1]:,} retail bytes. Bytes sum function sizes, "
             "not disjoint image coverage.", "",
             f"Recorded reviews supply {reviews[0]:,} of those classifications / {reviews[1]:,} retail bytes; "
             "they are counted separately from mechanical evidence in the Evidence table.", "",
             "## Server twins", "",
             "`server-twin` means the same code as the paired `bf2_w32ded.exe` function, "
             "counted as recovered through the dedicated server by owner decision 2026-11-29. "
             "The tie to a particular Linux function is not established per row. Only ledger "
             "`kind=same` with a nonempty `server` entry qualifies, after every other status. "
             "`via` carries that dedicated entry; it supplies neither a source file nor a Linux name. "
             "`minor`, `diff`, `unmatched`, `ded-extra`, `layout`, `stub` and `lib` do not qualify.", "",
             "The ledger imports `kind` verbatim from the private quoted review TSV "
             "(`client_ledger.import_table`); its `same` means only the recorded judgment "
             "'same as the paired dedicated-server function'. The public ledger has no comparison "
             "algorithm, masked-byte hash or server function extent. The import drops private "
             "`match`/`basis` fields and does not recheck the images. It cannot establish that "
             "the original judgment meant byte-identical after relocation masking.", "",
             "`--verify-server-twins` independently checks every fallback candidate using "
             "`BF2_RETAIL_GAME_DIR` and both images' `out/name-map/exports/*/effects-ranges.tsv` "
             "and SHA-256 identities in `effects-image.tsv`. Both complete bodies must have equal "
             "relative range boundaries and lengths; the client range sum must equal its ledger size. "
             "Fresh `objdump -d -M intel` instruction bytes must cover every range. PE HIGHLOW "
             "relocation words and external relative CALL/JMP/Jcc operands are masked; internal "
             "branch displacements, opcodes, other constants and field offsets remain. Both masks "
             "and all remaining bytes must match. No prefix-only or next-entry comparison is used. "
             "Missing ranges, incomplete decoding and mismatches refuse the fallback. Masking "
             "does not establish the identity or equivalence of referenced data or callees.", ""]
    twins = [r for r in bodies if r["evidence"] == "server-twin"]
    lines += client.table(["Evidence", "Functions", "Retail bytes"], [("server-twin", *client.totals(twins))])
    if twin_failures is None:
        lines += ["Image recheck: not requested; these rows trust the imported ledger comparison.", ""]
    else:
        lines += [f"Image recheck: all {len(twins) + len(twin_failures):,} fallback candidates checked; "
                  f"{len(twins):,} passed, {len(twin_failures):,} refused and left untied.", ""]
        lines += client.table(["Refusal reason", "Functions"], sorted(collections.Counter(twin_failures.values()).items()))
    lines += ["Regenerate with `BF2_RETAIL_GAME_DIR` and `BF2_LINUX_SERVER_DIR` configured. "
              "Use `--verify-server-twins` for both generation and `--check` to reproduce image-checked "
              "output; omitting it trusts the imported comparisons and can admit refused rows.", "", "```sh",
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
