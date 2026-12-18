# Server utility functions

The reference is the Battlefield 2 1.50 Linux ia-32 server `bf2`, MD5
`aa73d3e4d5fc1d7bfb470b0cbab213b2`. Instructions, ELF symbols and references were
inspected directly, alongside the corrected Ghidra export. The corrected Ghidra
project was copied into `out/ghidra/ghidra-project-bf2-ia32` and opened headlessly
with `-process bf2 -noanalysis -readOnly`; its loaded language was
`x86:LE:32:default` and its recorded executable MD5 matched the reference.

The source contains nineteen additional C++ definitions covering twenty-two ELF
entries. Three AI constructor overloads each represent both the C1 and C2 entry.
An existing path helper also has its by-value signature restored. Helicopter
engine lookup remains absent because its required interface is incomplete.

## Translation units and behavior

* `ConsoleUtils.cpp`: its expression evaluator already lives in
  `IO/Console/Console.cpp`. The five arithmetic helpers join that file, with
  declarations in `ConsoleUtils.h`. Scalars accept `+`/`add`, `-`/`sub`,
  `*`/`mul`, `/`/`div`; vectors accept addition and subtraction only. Unknown
  operations return zero. Division is unguarded. Vector addition uses rhs + lhs.
  The full original directory is inferred; the ELF FILE basename is attested.
* `PlayerControlObjectUtils.cpp`: the existing split is
  `Game/Objects/Game/PlayerControlObjectHelpers.cpp`. Entry lookup queues child
  chains and scans siblings, excluding descendants of nested PCOs. Validation
  requires a free PCO and a present, undestroyed armor component, checks the entry
  template class and compares the candidate object's squared distance against
  the requested or template radius. The broader PCO search copies both grid
  results, permits absent armor, prefers empty seats and falls back to the
  nearest bot occupant. AI queries use radius 15 and still call the courier even
  though the result is discarded. Equal-distance empty seats can replace the
  previous selection. No team or line-of-sight gate is added to this function.
* `FileManager.cpp`: the anonymous helper's mangled name explicitly contains
  `IO_File_FileManager.cpp`, resolving the ledger's ambiguous attribution to
  `FileChangeManager.cpp|FileManager.cpp`. Its body already existed in
  `IO/File/FileManager.cpp`, but took `std::string&` instead of `std::string`.
  It now works on a value copy; substitution strings initialize only after the
  absolute-path early return. Existing macro expansion and native-client policy
  remain. The unusual duplicated prefix for `pre/@MOD@/file` is retained.
  No listener or watch-manager implementation is changed.
* `ModuleGameLogic.cpp`: module registration is consolidated in
  `Core/ModuleRegistry.cpp`, while its console code lives in
  `Game/GameLogic/GameLogicConsole.cpp`. The four stream operators join the
  console file. Medals have 25 case-sensitive prefixed or bare names, no numeric
  aliases, and sentinel 25 for unknown or failed extraction. The original
  `CommanderAssasin` spelling is preserved. Unnamed values print nothing.
  The `hfe::KitType` operators are distinct from both the `world::` operators at
  ELF `0x0857E120/0x0857E1A0` and the AI operators: the game-logic formatter
  includes `KTNoKit` for 13. Its parser accepts numeric 7 for NoKit and maps every
  unknown token to 13. These were missing bodies, not renamed copies of the world
  operators. The existing setKit converter now calls the hfe parser directly.
* `Utils.cpp`: the existing file is `Scene/Object/ObjectTemplateUtil.cpp`.
  The ELF FILE basename and static initializer keyed to `getActiveTemplate`
  establish the grouping; the full original directory remains inferred. Existing
  template/component lookups and object proxies remain in place. Added player
  streams print the player's name or `NoPlayer`, and resolve an extracted name
  even after failed extraction. Entry search excludes the current entry, uses a
  strict squared-distance improvement and starts with threshold 100000. Toggling
  the current entry searches from its root position. Selecting a different entry
  changes vehicle, then copies the previous entry object's absolute transform to
  the newly selected vehicle. Original unchecked interface preconditions and
  signed input-ID extension are retained.
* `AITemplateCover.cpp`: the existing class had the default constructor,
  destructor, initialization, accessors and plug-in creation, but lacked three
  overloads. They initialize the existing offset-labelled fields: polygon +4,
  cover value +8, height +0xC, initialized +0x10, transparency +0x14, portals
  +0x18, plane count +0x1C and corners +0x20. The supplied polygon is owned; the
  bounding-box overload allocates a `PlanePolygon` through `checkPointer` after
  initializing storage. The ia-32 class-size assertion is 0x24; native x64
  compilation is not evidence of retail offsets.

## References and remaining boundary

Ghidra found these direct call sites:

* `getEntryPoint`: `validateBFEntryPoint`, ELF `0x081A2F90`, now connected.
* `findEntryPoint`: `togglePlayerEntryPoint`, ELF `0x0831FCCA`, now connected.
* hfe KitType extraction: `ConsoleClass179::setArgFromString`, ELF `0x0853CD96`,
  now connected in `GameLogicConsole.cpp`.
* Player formatting: ELF `0x087F63AA/0x087F6BBA`; player extraction:
  `0x087F6E97`. These callers live outside Utils.cpp in the object-manager console
  unit. `Player.active` already performs the same lookup and name/NoPlayer
  formatting inline. `Player.create` uses its existing return-conversion macro.
  Those callers were inspected but not changed.
* `expandPath`: ELF `0x08484624`, `0x084847F2` (open), `0x08484CC2`
  (openwin32), `0x084850C8` (fileExistsEx), `0x08485538` (fileExistsEx2),
  `0x08485ADB` (readFile), `0x08486101` (findFiles), `0x084866E2` (getFileInfo).
  Each corresponding source method already invokes the helper.

The math helpers, medal operators, three AI overloads, validateBFEntryPoint,
BFfindPlayerControlObject and togglePlayerEntryPoint have no direct nonrecursive
callers in the inspected original image beyond the internal references listed
above. The new hierarchy functions have no current external source callers;
their compiled presence does not establish vehicle-entry gameplay coverage.

`findHelicopterMainEngineObject` (`0x081A3B90`) remains declaration/body-absent.
The instructions first test EngineTemplate CID 0x9476, query interface 0x8C230,
then call its +0x14 getter and compare against engine type 0x21. Traversal visits
the raw sibling chain before the virtual child chain. `EngineTemplate.h` still
marks `IEngineTemplate` as `[FRONTIER]`, and its implementation currently lacks
that secondary base and queryInterface arm. Completing this boundary requires
recovering the interface and updating EngineTemplate atomically outside these
utility units. No raw vtable call, guessed interface, fallback primary getter or
new callable stub was substituted. There are no current source callers, and
Ghidra found only its recursive call at `0x081A3BC3` in the original image.

Windows cross-checks inspected dedicated PE `0x006DB5A0/0x006DB5D0` for the player
stream operators and client PE `0x0043755C` for KitType extraction. The observed
behavior agrees, including lookup after failed extraction and NoKit's sentinel.
The player name getter is PE slot +0x20 versus ELF +0x24 because of destructor
slot differences. Typed virtual dispatch preserves that difference. The other
functions were recovered from the Linux reference without asserting PE parity.

## Ledger measurement

Measurements use the production ledger code with only `check_srv` replaced by a
no-op in the scratch Python process. No tracking source or committed table is
modified. `out/ledger-before` contains the baseline and `out/ledger-check` the
result. Raw matcher status is shown below; it is not a fidelity verdict.

| ELF address | Function | Before | After |
| --- | --- | --- | --- |
| 0x08452420 | console_mathExprF | todo | done |
| 0x08452510 | console_mathExprI | todo | done |
| 0x08452600 | console_mathExprV2 | todo | done |
| 0x084526D0 | console_mathExprV3 | todo | done |
| 0x084527C0 | console_mathExprV4 | todo | done |
| 0x081A2CE0 | getEntryPoint | todo | done |
| 0x081A2EE0 | validateBFEntryPoint | todo | done |
| 0x081A3610 | BFfindPlayerControlObject | todo | done |
| 0x081A3B90 | findHelicopterMainEngineObject | todo | todo |
| 0x084831C0 | expandPath | todo | done |
| 0x08525DA0 | Medal insertion | done | done |
| 0x08525EC0 | Medal extraction | todo | done |
| 0x08526470 | hfe KitType insertion | done | done |
| 0x085264F0 | hfe KitType extraction | todo | done |
| 0x0831F920 | IPlayer insertion | done | done |
| 0x0831F970 | IPlayer extraction | todo | done |
| 0x0831F9F0 | findEntryPoint | todo | done |
| 0x0831FB90 | togglePlayerEntryPoint | todo | done |
| 0x08415FB0 | cover(float), C2 | todo | done |
| 0x08415FF0 | cover(float), C1 | todo | done |
| 0x08416030 | cover(float, polygon), C2 | todo | done |
| 0x08416070 | cover(float, polygon), C1 | todo | done |
| 0x084160B0 | cover(float, box, matrix), C2 | todo | done |
| 0x08416220 | cover(float, box, matrix), C1 | todo | done |

The baseline's three insertion-operator `done` results incorrectly point to
`HealthMonitor.cpp`'s unrelated running-average stream templates. The new bodies
are genuine distinct definitions. The IPlayer formatter still receives that
incorrect file attribution after measurement; the actual body is in
`ObjectTemplateUtil.cpp` and its symbol is present in the linked server. Outside
the listed entries, the matcher changes AI's compiler-generated initializer
`0x08416B10` from generated to done after finding the constructor name. That is
not another recovered body. Global raw totals change from 16290 to 16311 done
and 22007 to 21987 todo; the twenty todo-to-done changes are all in the table.

## Validation

The request-helper build of `bf2 bf2_aidll bf2_server_utils_check` passes with
strict Linux x86-64 links. The content-free check reports **238 checks, zero
failures**. It exercises scalar/vector operations, every medal name and bare
alias, unknown and failed token extraction, the separate hfe kit vocabulary,
physical-open path expansion using an observing filesystem, player-name lookup
using an observing manager, null-player formatting, cover field initialization
and supplied-polygon deletion.

The check uses the neighbouring production-global wrapper with an unused renamed
entry point; it never calls BF2::init, starts a server, opens a socket or reads
game content. Its first link attempt exposed missing entry-point isolation and
voice implementation inputs; adding those existing fixture inputs resolved the
link. A run request using only the executable name was rejected by the helper;
the successful request uses the required path below.

The bounding-box cover overload compiles but is not run: the existing
PlanePolygon bounding-box constructor retains uninitialized-height reads from
retail. The player hierarchy/selection/toggle paths, non-null player formatting,
allocation failure, archive-backed file paths and gameplay were not exercised.
MSVC x86 syntax/all-TU gates, MSVC x64 strict link and client builds remain
unverified on this Linux-only build service.

The build/check requests were:

```text
out/requests/server-utils-b1.req: build bf2 bf2_aidll
out/requests/server-utils-b2.req: build bf2 bf2_aidll bf2_server_utils_check
out/requests/server-utils-b3.req: build bf2 bf2_aidll bf2_server_utils_check
out/requests/server-utils-b4.req: build bf2 bf2_aidll bf2_server_utils_check
out/requests/server-utils-r1.req: run bf2_server_utils_check
out/requests/server-utils-r2.req: run out/build/linux-x64/bf2_server_utils_check
```

Exit codes were respectively 0, 1, 0, 0, 64 (request rejected), 0. Other checks:
`git diff --check` passes; `nm -C out/build/linux-x64/bin_linux/bf2` confirms the
new native symbols. Ledger reproduction is
`python3 out/server-utils/measure-ledger.py`; that scratch wrapper supplies
`--binary $BF2_ANALYSIS_DIR/retail-linux/ia-32/bf2`, the four report paths under
`out/ledger-check`, and `--cache out/ledger-check/cache` to `bf2_ledger.main`.
Evidence extraction used `$BF2_ANALYSIS_DIR/bin/fn.sh <address>` for all table entries,
`objdump -t -C` and `objdump -d -C` on that ELF, and `objdump -d -Mintel` on the
two explicitly named PE program files. The copied-project post-script was
`out/server-utils/ServerUtilsEvidence.java`, with all table addresses as arguments.
