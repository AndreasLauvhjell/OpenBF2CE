# Work tracks after the AI subproject: shared rules

Owner decision (2026-11-03): the AI subproject is closed. The remaining work against retail 1.50 is split into
tracks. Each track runs as its own session in its own worktree, organised like the AI subproject. A main
coordinating session merges green track states into `mac-metal` and runs the owner's hand-play sessions on request.

| Track | Session name | Branch / worktree | Owns (edits only here) | Start |
|---|---|---|---|---|
| rend: renderer + Apple silicon | `rend-track` | `rend-track` | `Code/BF2/RendDX9`, `RendMisc`, `Geom`, `GeomMisc` (after the PR #60 sync; decided 2026-11-03), `Scene`, `Platform/Gfx`, Metal bridge, `tools/macos/nativefx`, `Code/Tests/macos_c_arm64`, `Code/StaticPlugins` (the `__APPLE__` exit-time deinit, 2026-11-04) | now (priority) |
| srv: server, network, stability | `srv-track` | `srv-track` | `Game/GameServer`, `IO`, `Platform` net/thread/process code, `Core/Thread*`, `Core/Mutex`, `Core/SystemInfo`, `Core/Timer`, `Core/PluginDll`, `Core/Module`, `Core/ModuleRegistry` (decided 2026-11-03) | second |
| game: gameplay and UI frontiers | `game-track` | `game-track` | `Game` (except GameServer, DemoRecorder, MatchMaking, Persistence), `Menu` (except HudVoip), `Physics`, `Sound`, `Animation`, `Core` (except the srv files), `External/BFMeme`, `External/gameswf` (except VoIP natives) | third |
| feat: demo, VoIP, PunkBuster | `feat-track` | `feat-track` | `Game/DemoRecorder`, `VoipServer`, `Menu/HudVoip`, Swiff VoIP natives, PunkBuster interface | after the owner's decisions (see its START) |
| online: ranked, stats, GameSpy | `online-track` | `online-track` | `Game/MatchMaking`, `Game/Persistence`, GameSpy SDK glue | last |
| swf: SwiffPlayer gameswf full recovery | `swf-track` | `swf-track` | `External/gameswf` (except the `SwiffPlayer/` natives and VoIP natives), `External/base` (taken from game while it runs, owner 2026-11-05) | after rend reports 100% |

Not a goal for now: the matching (byte-identical) builds. The owner dropped that goal on 2026-11-05 and may take
it up later; the AI subproject's matching-build plan (kept outside the repository) stays as the model. Exact behaviour (rule 3) still applies.

## Rules for every track

The server, client and auxiliary image inventories can be regenerated from this worktree with
`tools/tracks/regenerate.py`. It requires the original images and pinned read-only
exports, as the individual generators do. Keep client/class exports at
`out/name-map/exports`; the client name-map guide describes their extraction.
Keep the original ia-32 `libaidll.so` beside the server binary. The command also
regenerates its AI inventory and refreshes source markers before checking progress.
For example, with `BF2_RETAIL_GAME_DIR` set to the original Windows installation:

```sh
python3 tools/tracks/regenerate.py \
  --binary "$BF2_LINUX_SERVER_DIR/bin/ia-32/bf2" \
  --pe-export /path/to/pe-exports \
  --pe-evidence /path/to/pe-evidence \
  --renderer-export /path/to/renderer-exports
```

`out/name-map/console-pairs.csv` is disposable output from `name_map.py`: it lists
the PE/ELF console slot and bound-target relations derived from the current
console tables, ELF vtables and PE exports. The command regenerates it after
`console_bindings.py` and before client body attribution. It does not depend on a
copy left by a helper script or another checkout. Logs go under `out/tracks` by
default. No image or export is modified.

Client body verification records current extents, refusal reasons, ordered switch
destinations and stack-slot witnesses in [client/twin-routes.csv](client/twin-routes.csv).
The `server-twin` route first preserves the original exported-range comparison,
then permits conservative flow reconstruction with an exact imported-size check.
The separate `compiler-variant-twin` route permits only dedicated stack protection,
proved frame/stack-slot changes and fixed alignment instructions, with complete
same-route callee proofs (including ledger `same` pairs), and equal import modules
and names. Seeded instruction samples and negative
controls gate both routes; see [the body contract](client/bodies-summary.md#server-twins).
Writable identities require complete reference-set correspondence through proved
function pairs. Two independent user pairs suffice; a single user or circular
proof needs a nonzero initializer and size, or two proved positional neighbours.
A pointer initializer supplies that anchor only when its target is proved outside
the mapping's circular group; a self-pointer cannot prove its own identity.
Writable objects exceeding the 4 KiB proof budget remain missing proof.
The older `same-twin-account.csv`, `minor-twin-account.csv` and `diff-twin-account.csv`
retain historical export diagnostics, not the current tied/untied state.

After image-checked body generation, `python3 tools/tracks/twin_proof_report.py`
regenerates [the proof accounting](client/twin-proof-summary.md), with cause counts
against fixed route populations and separate complete lists of observed differences
and missing proofs. `--check` verifies those reports. The callee/object dependency
graph preserves local refusal witnesses; the dependency hold-out remains unjudged.

The renderer export directory must contain the current `BF2exe/functions.tsv`
alongside `RendDX9/functions.tsv`. An older client list can silently omit folded
entries even when the renderer list itself is unchanged. A local directory view
of read-only exports can combine the matching inventories without modifying them.

`python3 tools/tracks/server_frequency.py --binary <original-ia32-ELF>` records
an inspection order for open group-10 arithmetic rows. `server_order` preserves completed
ordinals; `server_frequency` infers frequency from direct calls, tail calls to other function
entries, and up to four caller
generations; `elf_callers` names the immediate ELF callers. Indirect dispatch remains pending
inspection. These columns prioritize instruction comparison and do not claim measured frequency
or prove that a function never runs on a dedicated server.

1. **Branches.** Work on your track branch; agents use sub-worktrees `<track>-<tag>` on
   branches `<track>/<tag>`, merged into the track branch by the track session. Never commit to `main`,
   `mac-metal` or `mac/c-asan-heap`. **Never push anything** (owner, 2026-11-02: no pushes to origin until the
   owner says so).
2. **Stay current.** After the main session reports a new `mac-metal` head, merge `mac-metal` into your track
   branch before the next agent starts (agent worktrees branched from an old head showed already-fixed bugs
   to the owner).
3. **Fidelity.** As close to retail as possible; change only for processor-architecture or platform reasons.
   Keep the original TU/function structure where it costs nothing (a matching build may come back later). Platform
   code goes behind `#if` with a `[CHOSEN, not recovered]` label. AGENTS.md evidence rules apply. Never copy
   from other reconstructions (inspiration only). Never commit game-derived content.
4. **Ownership.** Edit only the paths your track owns (table above). Need a change elsewhere: message the
   owning track session (and copy the main session), and record it in your `HANDOFF.md`. Shared headers that
   several tracks touch: the main session decides. `Game/Common/GhostManager.cpp` stays game-owned; srv changes to
   its weak `io::NetworkManager` members go through game-track (decided 2026-11-03).
5. **Ledger and progress (recoverability).** Each track keeps `docs/tracks/<track>/ledger.csv` (one row per
   binary function it owns: `image,address,size,symbol,file,status,commit`, status
   `todo|done|stop|skip|chosen`), generated with a script under `tools/tracks/` (model:
   `tools/ai-reconstruct/build_ledger.py`), and a progress log (a dated line per merge, running agents, next
   items) with the track's other notes outside the repository (rule 11). On resume: read this README and the
   track's start brief, progress log and hand-off notes; check `git worktree list` for unmerged
   `<track>-*` worktrees; continue. The [client review ledger](client/ledger.csv) records client-behaviour
   verdicts, and the generated [progress page](../progress.md) combines all five function ledgers.
6. **Gates before you report a state green:**
   - Build in your worktree: `cmake --build out/build/<track> --target bf2_client bf2 bf2_aidll bf2_vtable_audit`
     (configure like the integration build, incl. `-DBF2_FX_NATIVE_DEPS=<nativefx build>` (see
     `docs/building.md`) and `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON`). **Required:** `-DCMAKE_OSX_ARCHITECTURES=x86_64`;
     without the renderer the client crashes at login in `HudInformationAdapter::setMapStatic` (this=0), seen 2026-11-04. The vtable audit stays at 0 failures.
     Optional for new build dirs: ccache (`-DCMAKE_C_COMPILER_LAUNCHER=ccache
     -DCMAKE_CXX_COMPILER_LAUNCHER=ccache`). Adding it to an existing dir rebuilds it once. Cached
     objects can carry another worktree's path in debug info and `__FILE__`, so don't use a path in a log as evidence
     of which worktree built it. Don't install or upgrade anything through brew (it broke cmake once, 2026-11-03).
   - Smoke: `python3 tools/macos/loopback/loopback.py --build <track> --ai --bots 16 --ai-spawn-only
     --input-script play-combat --client-seconds 200`: client runs to its timeout, no new `[FRONTIER]`.
   - Demo: `python3 tools/macos/loopback/demo_cycle.py --build-dir out/build/<track>`: records 60 s with 8 bots
     on the server, plays the file back on the client; must print `demo_cycle: PASS`.
   - Your track's own test (in its START).
7. **Runs.** Only through `tools/macos/loopback/` (sandboxed, offline, port 16890/29911, never 16567; the
   machine-wide lock serialises runs, queueing is normal). The game installation is read-only.
   Judge scripted runs from logs. **Non-trivial mechanics are tested by the owner by hand** (vehicles,
   flying, revive, capture, chat, menus): prepare the session and a short numbered checklist; ask the main
   session to start it, or ask the owner directly in your session.
8. **Shared tools are serialised (owner, 2026-11-03).** The rea MCP/Ghidra session and `tools/tracks/` are shared
   by all tracks: only one track works on shared tooling or runs Ghidra analysis at a time. A track that needs another
   track's tool or export waits until that track has committed it to mac-metal, then imports the committed version.
9. **Budget.** Shared account limits. At most 2 track sessions active at the same time besides the main
   session, and each track runs at most 1 agent at a time. Filter logs, never dump them.

10. **Cleanup after merge (owner, 2026-11-04).** The disk filled at 06:06 on 2026-11-04 (ENOSPC for every session)
   from ~20 finished agent worktrees with ~1.5 GB build dirs each. Right after a track merges an agent branch into
   its track branch: (1) check the branch is merged (`git merge-base --is-ancestor <branch> HEAD`) and the worktree
   has nothing uncommitted outside `out/`; (2) copy what the notes cite (run directories they name:
   client.log, client.result, client.command.txt, a few key present PNGs, any bundle artifact) into the track
   worktree's `out/evidence-runs/`; (3) `git worktree remove --force <track>-<tag>` (the
   branch stays). Check `df -h ~` before starting a batch of agents and keep at least ~20 GB free; never let
   finished agent worktrees accumulate. Build dirs and worktrees fill the disk; loopback run folders are mostly
   APFS clones and free little. Remove only your own track's merged, clean worktrees.
11. **Keep slice notes out of the repository (owner, 2026-11-14).** Slice reports, progress logs, hand-off
   notes, agent task prompts and progress files, audit tables and run logs are working material: keep them
   outside the repository, never under `docs/`. `docs/` holds only the guides listed in `docs/README.md` and the
   data tables that committed tools and tests read or write. Anything a developer needs later goes into a
   source comment beside the code (with its retail evidence) or into one of those guides; never cite a note
   from code. Before you report, check that `git status` shows no new files under `docs/`.

## Communication (same as the AI subproject)

- **Live:** a message to the session name (main session, or the track names in the table).
- **Durable:** the track's hand-off note, two sections: "Requests from main / other tracks" (R1, R2, ...,
  appended by the sender) and "Reports to main" (the track's merge-ready states and findings). It lives with
  the track's notes outside the repository (rule 11) and is never committed.
- **Merge request to main:** message the main session: track branch, commit hash, what changed, gate results
  (build, audit, smoke, track test, run directories). The main session merges via `mac/c-asan-heap`, reruns
  build + audit + smoke, fast-forwards `mac-metal` (local only), and replies with the new head.
- **Hold:** if you find a regression in something you reported green, message the main session at once
  ("hold <hash>"), as the AI session did with e2.

## Constructor defaults

`python3 tools/tracks/constructor_stores.py --binary "$BF2_ELF" 0x082a3ce0`
lists the original x86 constructor's own stores and calls as JSON. It reads the
ELF section/symbol tables and local `objdump` instructions without running the
image. Object-pointer provenance is intersected at control-flow joins; unrelated
register bases are never assumed to be the receiver. Immediate and read-only
constant stores retain their exact widths and bit patterns. Vtable and data
symbols are identified where available. Computed values, conditional stores,
indexed loops and callee boundaries remain explicit. One level of call-free,
branch-free member constructors containing only constant stores is expanded with
its subobject offset. An unattributed store means destination provenance was not
established; it is not claimed as an object member.

`python3 tools/tracks/constructor_defaults.py --binary "$BF2_ELF"` generates
[`bf2/template-defaults.csv`](bf2/template-defaults.csv); add `--check` to reject a
stale table. The generator pins the original ELF identity. It inventories
out-of-line constructors of classes ending in `Template` and the particle template
bases. It also examines vtable-only classes through their single-allocation factories;
a missing constructor or ambiguous factory remains an open boundary. RTTI-only template
interface names are included with that boundary instead of inventing constructors for them.
Optional `--cache DIR`
writes extracted analysis into an existing scratch directory; generation and
checking still read the original image. Run the tools tests with
`python3 -m unittest discover -s tools/tracks -p 'test_*.py'`.

`--opaque-ranges` generates [`bf2/constructor-opaque-ranges.csv`](bf2/constructor-opaque-ranges.csv)
for both template and instance inventories; add `--check` to verify it. This lists original
stores intersecting padding, unnamed scalar/array declarations and character arrays, including
partial overlaps. Unbounded writes and declarations without an established offset or extent
remain explicit. The inventory does not assign semantic names, identify readers, establish a
final default or prove the absence of writes through callees or other receiver aliases.

Add `--instances` to generate [`bf2/instance-defaults.csv`](bf2/instance-defaults.csv)
from non-template constructors under `dice::hfe::world`. This mode retains distinct
constructor overloads while merging C1/C2 variants; use `--instances --check` to
check its table. Soldiers, projectiles, weapons and vehicle bases are inspected
before specialized effects and service classes. That ordering is an audit priority,
not an allocation-frequency measurement.

`--factory` on the store extractor traces a factory with exactly one
symbol-proven scalar `operator new` call. Its returned pointer becomes the
object root; factory arguments never become object pointers. Store conditionality
then refers to paths after allocation, so refusing to create an object is distinct
from conditionally initializing an existing object. The table uses this mode for
inlined template constructors and labels their writes `factory store`.

Each CSV row is a store, a call boundary, or an unmapped source member. An
`equal` or `differs` result compares a source initializer with an original store
at a documented header offset or a validated original i386 declaration layout.
`constructor_layouts.py` derives selected member blocks using original type widths,
base extents, documented offsets and recorded ELF accessor anchors. A conflicting
offset, unsupported type or wrong extent rejects the augmentation. Client-only
offset comments never establish server offsets. The table records unresolved layout
conflicts separately; native `sizeof` never supplies an original offset.

The source reader handles scalar literals, unambiguous enumerators, selected
binary32 expressions and aggregate components. It preserves constructor overload
ambiguity. Vector and string emptiness are compared semantically, without comparing
native STL representations. Selected call-free setters can forward a proven
constant argument to a store; the current source setter and its actual argument
must both be identified. These rows are labeled `setter store`. A few manually
inspected untouched members are recorded as `untouched`, never a numeric default or an
`equal` result. An absent constructor store does not establish the allocation's contents.
Follow the allocator and all writes before the first read separately. Keep deterministic
source initialization when a later writer makes it unobservable; a deliberate correction
of an original indeterminate read belongs in [Retail fixes](../retail-fixes.md).
For words left unwritten and with no reader found in the inspected class family,
keep deterministic zero storage without calling it a recovered default. Camera
`+0x2F0`, OverheadCamera `+0x160` and PlayerControlObject `+0x210` use this convention;
the consumer search scope does not prove image-wide absence of access.
TurnableRemoteControlledObject's three axis indices also retain deterministic zeros
without a reachable retail-fix claim. Its constructors leave them unwritten (ELF
`0x081CAD70` / `0x081CAE10`, client `0x600E40`, dedicated PE `0x59FAC0`).
The inspected server artillery path selects only helpers of type 4 or 5
(`findHelperObjects`: ELF `0x0816CEB1..0x0816CEDD`, client `0x5C56B8..0x5C56D0`,
dedicated `0x563FE8`); their `initMission` writes all three indices before use.
The calls are ELF `0x0816D2F3` / `0x0816D30B`, client `0x5C4F60` / `0x5C4F6F`,
dedicated `0x5639E0` / `0x5639EF`. The unwritten read would require changing a
selected helper's template type before its first mission. No such shipped-content
path was found; image-wide indirect-call classification remains incomplete.
For a source member without an own-body store, a readable constructor initializer
remains visible in `source_value` without establishing the original value.
When body helpers prevent proving the final source value, a visible member initializer
still appears with that uncertainty stated; it cannot establish an `equal` result.
Pinned no-write proofs distinguish explicit source initialization from an image value
left to allocation bytes, without inventing an original numeric default.

Earlier stores overwritten in the same body
are identified separately, including partial byte-range overlaps. A later conditional
write, unbounded object-range write or unexpanded call that may reach the member
prevents an equality verdict. Call-free callees can provide bounded write ranges;
other calls remain boundaries. `constructor_ranges.py` records hand-inspected fixed
fill bounds for the pinned ELF, including each lane's stride. These bounds can rule
out an unrelated overwrite without expanding the loop into guessed element values.
The same pinned metadata restores selected Camera stores after local output-buffer
alias invalidation, using their inspected receiver offsets and literal operands.
It also bounds SingleFireComp's three-byte enabled-action loop (`0x0826B7E2`),
preserving the adjacent flag outside that fill.
Soldier's three empty weapon vectors and three cleared active-weapon slots are
bounded independently in both constructor variants (`0x081A642F..0x081A644A`,
`0x081A67BC..0x081A67C7`; `0x081A69A2..0x081A69BD`,
`0x081A6D2C..0x081A6D37`). These fills stop before the previous-weapon pointer;
they establish no write to team or ability.
Unexpanded source helpers also prevent assuming that
a visible initializer survives. A definite original store into untouched source
padding or a scalar is reported as `differs` with an uninitialized source value.
A proven missing source scalar write is `differs` even when later image calls,
conditional stores, fills or overlaps leave the final image value open. The row
retains that uncertainty separately: an image store of a value and source storage
that is never written are different facts. Unexpanded source helpers still require
inspection before declaring the source member unwritten. Store widths that differ
from the source scalar or array-element width are stated explicitly in the reason;
equal low bytes do not establish the whole member's default.
The source comparison selects the Linux dedicated
arm of supported image predicates. `not established` records missing offsets,
computed or conditional values, calls, array loops, unsupported source expressions
and missing constructor symbols. These outcomes establish neither callee behavior
nor runtime gameplay. In particular, an `equal` row does not certify a whole class.
Differences require direct confirmation in both Windows images before changing
production defaults; the CSV's ELF comparison alone is insufficient.

`python3 tools/tracks/constructor_reads.py --binary "$BF2_ELF"` generates
[`bf2/constructor-read-candidates.csv`](bf2/constructor-read-candidates.csv), with
`--check` for freshness. It scans direct class-method consumers of the member
offsets in both comparison tables, including comparisons, memory arithmetic and
block-copy source bases. Destructors are consumers too. It lists reads without an attributed, unconditional,
fully covering constructor write, other methods that write the same offset, and
whether local writes cover every read byte on every resolved control-flow path.
It also scans entire opaque ranges from the opaque inventory, retaining interior
consumers even when a constructor write covers them. Ranges with no mapped consumer
remain explicit; that result does not establish that their bytes are unobservable.
Constructor consumers of a typed template argument are included: for example,
the projectile constructor reads its template's material cache. These reads use
the template's constructor chain, never a later write into the consuming instance.
Own-field reads during construction are not proved by a constructor's final stores;
those still require instruction-order inspection separately.
These are candidates for lifecycle inspection, not proven indeterminate reads:
base constructors, indirect helpers, callers and initialization methods can supply
the value. Symbol-attested base/member constructor chains with proven adjusted
receivers are followed until an unresolved call or cycle; ordinary direct helper
calls are followed through four levels. This discovery pass retains saved receivers across local
output buffers and recognizes freshly stored outgoing arguments even when a
callee-popped aggregate result makes the frame displacement unknown. For example,
Soldier's unconditional `initAnimation` (`0x081A67B3`) and `resetInstance`
(`0x081A67CC`) supply constructor writes; unresolved calls remain boundaries. Declared
template-pointer fields and primary-base fields supply additional consumer roots;
the constructor's concrete template type refines a declared base-template pointer.
Derived methods, including leaves with no own fields, are also scanned for their
nonvirtual primary bases' members. Each such read is checked against every constructor
variant of the method's concrete receiver class, rather than the declaring interface's
constructor. Calls in the constructor chain retain their instruction order and adjusted
receiver offsets, including secondary-base calls, before the derived body's own stores.
A missing constructor or any variant without a covering write retains the candidate.
The `constructor` column names those concrete entries (semicolon separated for multiple
variants); a consumer of a pointed-to template keeps the template's entries. Discovery
also uses a symbol-proven single-allocation factory when the concrete leaf has no
out-of-line constructor. Its returned allocation, base-constructor calls and own
stores supply the chain; factory arguments never stand in for that allocation.
Nested class/struct forward declarations do not allocate member storage. Exact
duplicate complete-receiver rows are emitted once; their full constructor set,
member, offset, reader and source evidence must all agree. Deduplication proves
no new initialization. The named SGI C-string constructor
`_ZNSsC1EPKcRKSaIcE@plt` (or C2) establishes only its proven receiver's four-byte
string representation on return. Conditional calls remain conditional, and neither
unknown calls nor `assign` receive that summary. No literal pointer or empty-string
value is inferred from it.

The same string-construction attribution is corroborated in both Windows images
by calls to the imported `std::basic_string<char>` C-string constructor. The
following constructor calls precede the affected method/destructor reads; offsets
in the member column are ELF offsets, not Windows STL layouts.

| Members | ELF constructor calls | BF2.exe calls | Dedicated PE calls |
| --- | --- | --- | --- |
| FreeCamera vehicle icon `+0x160`, sound filter `+0x20C` | `0x081E1899` / `0x081E1A36`, `0x081E1D2E` / `0x081E1ED6` | `0x0063EF6C` / `0x0063F0AB` | `0x005F58AC` / `0x005F59EB` |
| OverheadCamera strings `+0x158`, `+0x208` | `0x081E7DB1` / `0x081E7F1D`, `0x081E8097` / `0x081E81FB` | `0x00626A14` / `0x00626B4B` | `0x005F69D4` / `0x005F6B0B` |
| DestroyableWindowsBundleTemplate effect name `+0x198` | `0x08175AE8`, `0x08175C48` | `0x005F1EAD` | `0x0058FBAD` |
| RemoteControlledObjectTemplate UAV name `+0x188` | `0x081A415D`, `0x081A41FD` | `0x0060086A` | `0x0059F5DA` |
| TriggerableTarget name `+0x148` | `0x081C6575`, `0x081C6911` | `0x00546A23` | `0x005442C3` |

`CollisionMesh` uses its template-taking constructor on the inspected allocation
paths: ELF `0x0839976F`, BF2.exe `0x006FC22D` / `0x0061D008`, dedicated PE
`0x006B02DD`. Its six logical fields are written at ELF `0x0839DEA4..0x0839DEBD`
and `0x0839DEF4..0x0839DF0D`, client `0x006E9E09..0x006E9E1D`, and dedicated
`0x006C06D9..0x006C06ED`. The unused ELF default constructors have no incoming
code transfers and their address words occur only in `.symtab`; the dedicated
default also has no incoming transfer or address word, and the client emits no
default constructor for this table. Neither PE has an export directory, and the
ELF defaults are not dynamic symbols. Only this pinned image and exact four-entry
ELF constructor inventory use the narrower allocation receiver set. A different
image, missing/extra constructor or absent required store retains the candidate.
The padding ranges remain open; this allocation proof supplies no bytes there.

For standalone `VehicleHudInfo`, declaration order is checked against the enclosing
template's accessors with the explicitly attested record adjustment of `+0x18`.
An incorrect adjustment rejects the layout just like an incorrect direct offset.
The three remaining interface-owned `IObject` reads use their inspected primary
vtable receivers: `internal_assignNewObjectID`, `hasCollisionLod`, and `getNetworkable`.
The pinned ELF has no direct calls to `0x08307150`, `0x08307210` or `0x08116560`;
their incoming references are vtable words only.
Every concrete receiver's constructor variants must cover the read; a missing
constructor keeps the candidate. The abstract interface's own table supplies no
allocation receiver. This rule does not infer receivers for other interface methods.
Discovery of fields through secondary and virtual-base methods remains open; no declaration-based
offset is guessed for them.
The discovery scan retains the formal C++ `this` argument and saved copies across
unknown local-buffer writes so later reloads remain searchable; strict default-value extraction keeps
its conservative stack invalidation. Every candidate still needs instruction and
lifecycle verification. Missing member offsets remain explicit. An absent row does
not prove absence of readers through unresolved aliases, virtual-returned template
pointers or unbounded block-copy ranges.

The hidden-result argument is distinct from `this` in the inspected ELF entries
`SupplyObject::getArmorInfo` (`0x081BEE70`), `CollisionMesh::getPathAndName`
(`0x0839E5D0`) and `ControlPoint::getName` (`0x0816F740`). Each loads `this` from
`EBP+0xC`, takes the result buffer at `EBP+8`, and returns with `ret 4`.
Discovery and must-write analysis use that convention only for these exact symbols,
instruction anchors and image hash. Changed anchors or identities refuse the
summary. Hidden-result conventions for other entries remain uninspected; a name
or an unmangled return-type guess cannot supply one. This correction adds three
SupplyObject quantity reads; it removes no prior query or proof obligation.

`python3 tools/tracks/constructor_lifecycle.py --binary "$BF2_ELF"` assesses the
raw read inventory without changing it. `--check` checks all four generated files:

- [`bf2/constructor-lifecycle-proofs.csv`](bf2/constructor-lifecycle-proofs.csv)
  retains the original row and its proof rather than silently deleting evidence.
- [`bf2/constructor-lifecycle-candidates.csv`](bf2/constructor-lifecycle-candidates.csv)
  contains everything the pass cannot prove, including missing offsets and opaque ranges.
- [`bf2/constructor-lifecycle-summary.csv`](bf2/constructor-lifecycle-summary.csv)
  reports candidates, tool proofs, remaining reads and missing offsets for each class.
- [`bf2/constructor-lifecycle-entrypoints.csv`](bf2/constructor-lifecycle-entrypoints.csv)
  records per-class constructor, factory, initialization, launch, entry, update and
  message entry points, with receiver-call instruction addresses and conditionality.
  Discovery uses the original symbol extent and the same receiver policy for every
  entry, independently of which proof queries populated the instruction/body caches.
  These are local CFG positions, not a total engine invocation order. An entry
  without established incoming ordering explicitly says so. Factory, attachment,
  virtual initialization and message ordering across these bodies remains open;
  a method name never supplies an ordering edge.

The separate range-consumer audit runs on every open (`decision=c`) question in
`constructor-lifecycle-inspections.csv`:

```sh
python3 tools/tracks/constructor_consumers.py --binary "$BF2_ELF" \
  --client-image "$BF2_RETAIL_GAME_DIR/BF2.exe" \
  --dedicated-image "$BF2_RETAIL_GAME_DIR/bf2_w32ded.exe"
```

Add `--check` to check its three generated tables. `constructor-consumers.csv`
retains each original question's identity and one verdict per image.
`constructor-consumer-evidence.csv` stores identical observations once; its
semicolon-separated `queries` column links every affected question. It records
direct reads (including intersecting wider loads), local write coverage and store
addresses, member-address formation, pointer arguments with callees, string copies,
named `memcpy`/`memmove` calls with constant bounds, and adjacent memberwise copy
lanes. Reads through a passed member pointer are followed into one direct callee.
Copied destination bytes are inspected in the same entry; destination escapes,
readers and deeper copy/call chains remain obligations. A copied lane is also
retained as a direct source read; this conservative result does not establish that
its destination has a semantic consumer. Array indexing without a proven bound,
unknown call/receiver identities, unsupported instructions, callee-popped argument
words and unresolved tails likewise produce obligations. No unknown store is
credited as initialization. Distinct template-pointer roots do not share writes.

The ELF scan uses the existing primary-base and template-pointer receiver
attribution, including primary-base entries on possible derived receivers,
and adds pointer/reference-argument discovery while preceding argument
widths are known. Discovery does not prove static-member or hidden-result calling
conventions. Strict extractor states are observed only after their fixed point;
the observer cannot change extraction. Per-class entry states are reused across
all queried ranges. Synthetic controls check direct and derived reads, a different
class at the same displacement, member-pointer callees, bounded and unbounded
copies, destination escapes, conditional writes and first-iteration reads.

This pass has **not established whole-image receiver closure**. Erased or returned
pointers, secondary/virtual-base adjustments, array element identities and incoming
allocation-to-entry ordering remain explicit obligations for every mapped ELF
range. Its local before-write observations are candidates, not genuine retail
defects. A class verdict of `no reader` requires all those obligations to be closed;
absence from the direct receiver inventory never supplies that verdict. Existing
lifecycle candidates and inspection decisions are unchanged.

`constructor-consumer-images.csv` records Windows image hashes and the available
class-entry maps. Accepted client names establish function identities; the legacy
ledger's server pairs supply dedicated candidates only. Those maps establish
neither Windows member byte ranges nor image-bound complete function extents.
Windows queries therefore remain obligations, with blank offsets; no ELF offset
is applied to a Windows object and no Windows instruction coverage is claimed.
The current application retains all 173 open questions across 38 classes as
obligations in each image. It supplies no new constructor default or never-read
proof. Windows range/extent validation and complete receiver/copy propagation are
still required before any of these questions can be settled.

The must-write pass intersects byte coverage at control-flow joins and follows
direct callees with proven adjusted receivers through six levels. Unknown calls,
recursion/depth limits, unresolved dispatch and unknown non-stack read aliases
count as possible reads of the member. A store after one of those reads is not a
proof. Unknown or indexed write aliases supply no initialized bytes. Read/modify/write
instructions read before their own store, and loop entry starts unwritten. Calls
after full initialization do not require expansion. A call-free function proved
to read only stack/static memory can supply an independent-call summary; a
literal return into image data can identify a static input alias. A global pointer
load alone cannot establish that alias. Independent-call summaries also refuse
writes through argument/unknown pointers or into a caller's stack. Proof extraction
keeps strict stack invalidation; it does not inherit discovery's immutable saved
receiver assumption. The exact reading instruction must still have a proven receiver.
Unmodelled implicit register clobbers, memory widths and unbounded block-copy
reads refuse a proof.

The pass checks every C1/C2 address and overload of a reader's concrete source
class, rather than using an interface constructor to initialize derived storage.
It still refuses a constructor proof if an earlier unresolved call might read the
member. Source defaults, native object widths and unproved `init`/activation order
never clear a candidate. Constructor-time virtual dispatch, secondary receivers,
and aliases outside the raw inventory remain limitations; an absent candidate
is not a whole-program lifetime proof. Negative fixtures cover one-branch stores,
callee reads before stores, foreign write bases and first-iteration loop reads.

`BinTreeCuller::m_queryAllVisible` is mapped at ELF `+0x23C`, retaining the two
reads at `0x08305340` and `0x08305430` in the candidate tables. Instruction
inspection settles their ordering: the frustum-query entry stores the output
pointer at `0x083054F5` before either walker tail dispatch (`0x08305517` /
`0x08305531`). The walkers' other direct callers are recursive calls within
those same walkers. These two reads are resolved by that entry ordering, not by
automatic constructor coverage. The duplicate traversal word at `+0x240` is
represented once by `m_traversalChild`; it is unrelated to this pointer.

Culler scratch offsets describe the original images, independently of the compact
native declarations. QuadTreeCuller constructors (`0x0831D0E0` / `0x0831D1C0`,
client `0x0072A480`, dedicated `0x006E8F20`) clear the six plane normals but leave
each fourth coefficient untouched. The bounded fill covers three lanes at stride
16, never the holes. Both the complete plane array and BinTreeCuller's embedded
Frustum remain explicit interior/callee-consumer obligations. Their original extents
are `0x60` and `0x1E8` (Frustum's last word is `+0x1E4`, stored at
`0x082B1C9E`); no native `sizeof` is used. The native horizontal Vec3
helpers model original Vec2 X/Z lanes and have no declaration-order mapping.
BinTreeCuller's line output pointer shares original `+0x240` with traversal scratch;
the native fields hold separate storage. These aliases do not establish constructor
defaults. Frustum-query stores precede dispatch in all three images: ELF
`0x083054EC` / `0x083054F5`, client `0x0072CC21` / `0x0072CC16`, dedicated
`0x006EB5D1` / `0x006EB5C6`.
Each currently mapped culler offset comment is checked against its exact ELF
instruction and receiver in `constructor_layouts.py`. A wrong offset, access
width, instruction address, receiver or direct-call target removes that mapping;
an additional comment without an anchor also remains unmapped. These checks do
not infer native declaration order or prove aggregate interiors.

Some previously inspected scalar questions deliberately remain in the generated
opaque inventories:

| Class | Questions | Prior writes established | Remaining obligation |
|---|---:|---|---|
| EffectBundleTemplate | 18 | ELF C2 `0x081FBA20`: stores `0x081FBA72`, `0x081FBA78`, `0x081FBAC3`, `0x081FBADA`, `0x081FBB27`, `0x081FBB2F`, `0x081FBB3D`; C1 `0x081FBBD2..0x081FBCA2`; client constructor `0x00643640`, dedicated `0x005FAF10` | Aggregate aliases and block copies |
| SimpleObjectTemplate / EmitterTemplate | 5 | ELF `0x081F054A` writes `+0x160`; EmitterTemplate `0x081FF41A` / `0x081FF421` write `+0x161` / `+0x162`; client `0x00626080`, `0x006497A6` / `0x006497AC`; dedicated `0x005C55C0`, `0x00600CA6` / `0x00600CAC` | Aggregate consumers and derived-constructor coverage |
| PlayerControlObjectTemplate | 1 | ELF `0x0819EA10` / `0x0819EA15` write `-1` to `+0x260`; client `0x005FBFA6`, dedicated `0x00598066` write Windows `+0x328` | Opaque-range consumers |

These counts describe scalar prior-write findings, not removed inventory rows.

ControlPoint's `+0x159..+0x15B` and `+0x172..+0x173` ranges remain unresolved.
Its constructors skip them (ELF `0x0816E5E0` / `0x0816E6F0`, client `0x005EAA10`,
dedicated `0x0058BD90`; Windows ranges `+0x171..+0x173` / `+0x18A..+0x18B`).
The direct consumer inventory finds no reads; adjusted receivers and block-copy
coverage are still needed before declaring those bytes unobservable.

[`bf2/constructor-lifecycle-inspections.csv`](bf2/constructor-lifecycle-inspections.csv)
is a manually inspected evidence table, separate from the generated inventories.
Its 352 questions cover fifty classes: 173 have prior writes or unreachable
server-accessor reads established in the images containing the class (`a`),
six describe original unwritten reads already corrected by the area-radius and
UAV-team retail fixes (`b`), and 173 remain open (`c`). The six `b` rows introduce
no additional source initialization. No padding range is classified as never read.
Each row names the original ELF query and the three image findings or the
specific missing evidence. The table is not an input to candidate elimination.
An initialized scalar read does not discharge an opaque aggregate's other alias
or block-copy obligations. A constructor store also does not validate subsequent
container indices.

The independent i386 layout metadata maps HelpHudInfo, WeaponHudIcons,
AirDraftEffectBundle, WheelEffectBundle, SupplyDepot, ArtilleryHandler,
PortalEvent and PortalPassing by name.
Constructor extents and direct instruction anchors reject disagreements; similarly
named classes receive no mapping. HelpHudInfo's two three-string constructor loops
are bounded separately (`0x08227468`, `0x08227488`), so neither covers the following
string. Only AirDraftEffectBundle's attested sound-node owner maps the source
`std::unique_ptr<ObjectSoundNodeFixed>` to the original single pointer. Other
unique_ptr types and deleters remain unsupported. These metadata changes establish
original offsets and initialization coverage, not new engine defaults.

PortalEvent copies its four arguments before callback publication: ELF
`0x08325C9F..0x08325CB1`, client `0x0073538B..0x007353A0`, dedicated
`0x006F49BB..0x006F49D0`. PortalPassing constructs its coordinate, sector and
callback vector before registration returns (ELF `0x08328680` / `0x08328810`,
client `0x007354D0`, dedicated `0x006F4B80`). Its vector receives two callback-set
pointers, each naming an empty set after successful allocation; the Windows
allocation-refusal arms append null instead (`0x006F4BD0..0x006F4BFE` in the
dedicated image). The original ELF vector occupies twelve bytes;
the MSVC representation has an extra allocator word. The layout proof uses
the ELF getters `0x08325D30`, `0x08325D60`, `0x08328CA0`, `0x08328B10` and
the allocation sizes: PortalPassing's `0x24` at `0x083265CE` and PortalEvent's
`0x14` at `0x08326F6B` / `0x083270D7`. Wrong offsets, widths, receiver
arguments, incomplete declarations and similarly named foreign classes refuse
the mapping. Dedicated PortalManager's primary table `0x00803030` identifies
registration at `+0x14` (`0x006EC3E0`) and update at `+0x3C` (`0x006EC630`);
their calls `0x006EC401`, `0x006EC913` and `0x006EC956` establish the two
constructor identities without borrowing client addresses.

The HUD string questions have constructor evidence in ELF and the client; the
dedicated PE excludes their registered production classes. That exclusion uses
registration, class-ID return and name searches together. HelpHud's ID `50427`
occurs only at `0x00784C78` and `0x00784D9C`, with neither address referenced and
no immediate return in code. WeaponHud's ID `50415` occurs at `0x00784C44` and
`0x00784D6C`; the first copy is used by unrelated weapon-fire interface queries,
and the second has no reference. Neither has a HUD class-ID return or registration.
The complete dedicated image contains none of the HelpHud, WeaponHud, HelpHudInfo,
WeaponHudIcons or ModuleHudComp names. In the client, HelpHud's registration at
`0x0058C889` and ID return at `0x0065D380`, and WeaponHud's registration at
`0x0058C7CC` and ID return at `0x0065C380`, provide positive controls. String
absence alone supplies no exclusion proof. This disposition concerns those
registered owner/record construction paths; it is not a blanket rule for HUD types.

The generated ELF inventory omits HelpHudInfo's fourteen string placeholders,
WeaponHudIcons' ten, and HelpHudCompTemplate's six script reads on ELF constructor
evidence alone (`0x08227410` with loops `0x08227468`/`0x08227488`, and
`0x08230740`). That is independent of the manual three-image dispositions and
does not use the dedicated-class exclusion to remove an ELF query.

PlayerScoreData's Windows constructor identities follow the player's `new(0x60)`
sites: client `0x00505824` calls the allocator and `0x00505832` calls
`0x005CD060`, publishing at `0x00505855`; dedicated `0x0047A6B4` allocates,
`0x0047A6C2` calls `0x0056C120`, and `0x0047A6E5` publishes. The nine selected
scalar words have unconditional zero stores in both constructors, matching ELF
`0x080F9FF0`. QuadTreeCuller's two original horizontal Vec2s likewise have all
four words cleared by each constructor; their native Vec3 helper Y lanes have
no corresponding original storage. These findings supply no aggregate-copy proof.

SupplyDepot's ammo flag is cleared by `update` before either reader helper:
ELF `0x081BA726`, client `0x005D2EAF`, dedicated `0x0057331F`. The two helpers
have only their respective update-entry calls and no function-address references
outside ELF `.symtab` or anywhere in the PEs. The early destroyed-armor return
does not call them. The client timer ordering remains open. Other open questions
include SupplyObject's client quantity ordering, culler
aggregate interiors and skipped padding/unused ranges. The padding dispositions
name the missing adjusted-receiver and copy-source/destination proofs explicitly;
a zero-hit class-owned scan does not close them. BspBuilder's mode arms both write its four
selected split parameters before build dispatch; the automatic unknown-call
refusal remains conservative around its external math calls.

GenericFireArmTemplate's weapon-class cache has a client-specific producer:
`templateInitialize` (`0x005E26E0`) stores the haptic name lookup at `0x005E2751`.
Its primary vtable `0x008ED130` holds that body at `+0x18`; manager creation
(`0x00730280`) calls that slot at `0x00730370` before publishing into indexes
(`0x00730407`/`0x00730428`) or the active-template cursor (`0x00730465`). The
client getter is called directly at `0x005AE455`, `0x0060935E` and `0x0060A0EA`,
with a separate inline haptic read at `0x005E2AD7`. The ELF getter
`0x08253C80` has no incoming transfer or vtable word; its sole address word is
in `.symtab`, not a callable dispatch table. The dedicated getter `0x00582500`
likewise has no incoming transfer; the raw match at `0x007E0503` straddles data
words `0x005D6CE0` / `0x00005825`, not a dispatch entry. Stores to ELF displacement
`+0x1D0` at `0x0862497E`, `0x0864737E` and
`0x0868B0CC` select KitTemplate, GrapplingHookRopeTemplate and
RotationalBundleTemplate respectively, as proved by their symbol-named selector
constants. They supply no firearm write.

The getter belongs to the firearm instance and is nonvirtual in these images:
neither the ELF entry nor either Windows entry has a vtable reference. Ghidra's
ELF xref/caller queries also return no references. The ELF `templateInitialize`
at `0x08254FA0` is empty; the dedicated primary table `0x007D0B68` has the empty
`0x00582AC0` at `+0x18`. Thus there is no required server writer for this cache:
the two dedicated images contain an unused accessor, not a reachable unwritten
read. The constructor omission does not establish a numeric default.

The ELF factory `0x085B5450` allocates `0x208` bytes at `0x085B5477`, calls C1
at `0x085B5481`, then only queries the interface (`0x085B5492`) or releases it.
It does not clear the payload or write this cache. C1 has no other incoming code
transfer; no other ELF type-info object names the firearm-template type-info
`0x088B4BE0` as a base. The whole-text fixed-displacement scan has 37 stores
to `+0x1D0` (three additional `fmul` operands are reads). Their receivers are:

| Receiver | Store instructions |
| --- | --- |
| GameLogic | `0x080C8BA7`, `0x080C9CF7`, `0x080CCDD9` |
| GrapplingHookRope | `0x0817748D`, `0x081776E0`, `0x0817A21F` |
| PlayerControlObjectTemplate | `0x08181AC9` |
| KitTemplate | `0x081859B9`, `0x08185AE9` |
| PlayerControlObject | `0x0819654C`, `0x08196A00` |
| SoldierTemplate | `0x081B86A7`, `0x081B88C7` |
| Camera | `0x081DA8AD`, `0x081DADFD`, `0x081DB149`, `0x081DCE74`, `0x081DCFAF` |
| RotationalBundleTemplate | `0x081ECB4F`, `0x081ECCBF` |
| GenericFireArm instance, storing its template pointer | `0x0824ED30`, `0x0824EFD0` |
| GenericProjectileTemplate | `0x08285F43` |
| CarEngine / Engine / EngineBase | `0x0829FA26`, `0x082A0F42`, `0x082A167E`, `0x082A2AB0`, `0x082A2BA0`, `0x082A2EDB` |
| PhysicsNode | `0x0835D19A`, `0x0835D4AA`, `0x0835DB91` |
| Frustum | `0x083B0CC1`, `0x083B0E03` |
| Console-selected KitTemplate / GrapplingHookRopeTemplate / RotationalBundleTemplate | `0x0862497E`, `0x0864737E`, `0x0868B0CC`; selectors `0x0896AC90`, `0x0896AE0C`, `0x0896AC4C` |

None is a write to the firearm template's cache. In the client the sole call to
its template constructor is `0x00506E23`, in factory callback `0x00506E06`;
the callback's sole address word is its registration at `0x005374F2`. The factory
allocates `0x300` bytes, constructs and queries the interface, without creating a
weapon or invoking a cache reader. Content creation then names and numbers the
template and invokes `templateInitialize` before publication. The duplicate-name
arm returns a previously published template. These paths do not require a content
property: the initialization lookup uses the name already assigned by the manager.
The weapon-producing template slot calls `0x005E52E0`; its sole constructor call
at `0x005E52F7` builds the firearm with that template. The three getter callers
above use weapon instances, as does the inline local-player haptic arm at
`0x005E2AD1..0x005E2AD7`. None is a call from template construction or the manager's
prepublication setup. A same-displacement address at `0x005E2108` is different:
`makeScript` takes the console interface at object `+8` (secondary table
`0x008ED118`, `+0x10` = `0x005E20C0`), so its relative `+0x280` is the projectile
name at complete-object `+0x288`, not the cache.

The disposition for content-created firearms is **written before use in the
client, unreachable accessor in both dedicated images**. Omitting a property does
not expose allocation bytes on those paths. No new default or retail fix is added,
and archived haptic functionality is not restored. The raw ELF query remains in
the generated inventory; its manual disposition does not remove an inventory row.
The scanned BF2 1.50 `Objects_server.zip` contains 3,962 `.con`/`.tweak` files,
and the Special Forces archive contains 1,042; neither contains an
`ObjectTemplate.weaponClass` statement. A second Special Forces server archive
has the same script count and zero such statements. This property search supplies
no ordering proof and does not replace the observed client cache producer.

The fixed-fill metadata also covers ParticleTemplate C1's four authored masks
(`0x08209B1E`, `0x08209B4E`, `0x08209B7E`, `0x08209BAE`, four words each),
EmitterTemplate's mask and five-pointer cache in both constructor variants
(`0x081FF4B6`/`0x081FF7F6`, `0x081FF6F6`/`0x081FFA36`), and the spawner's
three pointer/string slots (`0x08190F20`/`0x08190F2E`,
`0x08191060`/`0x0819106E`). The exact constructor addresses and pinned image
limit each bound. Tests retain sample gaps, intervening emitter fields and the
spawner's following delay; conditional fills, another constructor, an unverified
image and a changed store width cannot discharge those reads. These are original
constructor writes, not chosen defaults or lifecycle assumptions.

`python3 tools/tracks/constructor_network.py --binary "$BF2_ELF"` generates
[`bf2/constructor-network-state.csv`](bf2/constructor-network-state.csv), with
`--check` for freshness. It inventories the sixteen object replication components'
initialization, reset, baseline, change-mask and send entries. The inspected `+0x44`
object binding and selected typed aliases supply direct live-object reads and call
receivers; each mapped load is compared with all constructor variants. Coverage
means those bytes are stored, not that every earlier possible read is dominated.
Record pointers supply separate payload-read roots; their numeric fields are
listed without treating object-constructor stores as record initialization.
Unexpanded calls, virtual returns and component/physics aliases remain visible
boundaries. The table neither retires lifecycle candidates
nor claims a complete packet or whole-program initialization proof. The seat's
comparison fields, target's player-id byte, simple-object optional record fields,
player/spawn-group/score histories and
the player's six live commander-tool fields are defined as documented
in [First replication comparisons use defined records](../retail-fixes.md#first-replication-comparisons-use-defined-records).
The same table includes `Player`, `SpawnGroup`, and `ScoreManager`, which replicate
their own state. Their receiver is the complete object, with no `+0x44` object
binding; fields of their adjusted `NetworkableBase` subobjects must retain that
adjustment. Source member labels supplement the numeric reads without supplying
constructor values or proving record-array initialization.

The direct live-object loads without automatic coverage have these additional
instruction-level dispositions. This supplements the inventory; it does not prove
the unexpanded call and record boundaries or retire their candidates.

| Receiver / members | Original writer or missing write |
|---|---|
| Player: five three-element ghost-fire arrays, `+0x20C/+0x218/+0x224/+0x228/+0x234` | `init` clears them at `0x080ECD58..0x080ECD97`, called during construction; the snapshot loop indexes only 0..2. |
| ScoreManager: team counters at `+0xA4/+0x138` | The constructors' two-iteration member-constructor loops (`0x08107626..0x08107638` / `0x08107756..0x08107768`) call `TeamScore` on `+0xA0/+0x134`; `TeamScore` stores its first counter at `0x08105CA2`. |
| SimpleObjectNetworkable: supply latch at object `+0x150` | The class-ID branch selects `SupplyObject`; its constructors write false at `0x081BDDDB` / `0x081BDE8B`. The base `SimpleObject` binding alone cannot establish this write. |
| SimpleObjectNetworkable: parachute trigger at object `+0x3C4` | The class-ID branch selects `Parachute`; both constructors call `reset` (`0x081949B8` / `0x08194A28`), which stores zero at `0x08194AE5`. |
| ControlPoint: capture state `+0x16C`; Player: six commander-tool fields `+0xF8..+0x104` | Original constructor writes are absent. The corresponding retail-fixes entries define the source values; these are not original constructor-store proofs. |
