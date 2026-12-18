# Object and template administration

The reference is Battlefield 2 1.50's symbolized Linux ia-32 `bf2`, SHA-256
`375142257fd35ccef948701755ec133015251664eb8bdf8b5c1ef0b95379d675`.
The analyzed Ghidra project was opened read-only from a private copy. Its executable
hash and `x86:LE:32:default` language match the reference. Recovery also used the
corrected Ghidra export through `$BF2_ANALYSIS_DIR/bin/fn.sh`, raw exported functions, ELF
symbols and `objdump` instructions. Ghidra incoming references establish the caller
relationships. No REA import or game execution was needed.

The original `__FILE__` paths are `Scene/Object/ToolObject/ObjectTemplateAdm.cpp`
and `Scene/Object/ObjectManager.cpp`. Both already have corresponding source files.
The former contained a partial administrator, console-script wrappers and the
chosen `getAsString` retail fix; the latter already contained registry, lifecycle,
spatial-query and render-culling implementations. The original ObjectManager unit
also contains ObjectCache members and the free line-intersection helper. The
current source places ObjectCache in its own file. Their placement is unchanged.

The administrator contains object/template listings, persistence, script expansion,
layer bookkeeping and the six `isSpawnPoint`/`isControlPoint`/`isObjectSpawner`
object/template predicates. Its constructor at `0x08329E30` proves flags at
`+0x000/+0x001`, 128 eight-byte layers at `+0x004`, and the memory-stream pointer
at `+0x404`, for an original ELF size of `0x408`. The previous declaration's extra
integer and `+0x808` stream interpretation were incorrect. Native container widths
determine the rebuilt layout; this is not an overlay on a retail object. The
static initialization at `0x083330A0` sets active name `None`, index `-1`, object
path `level/Objects.con` and template path `object/ObjectTemplates.con`.
The destruction sequence at `0x083331F0` releases the memory stream before the layers.

## Observable behavior

Layer lookup is case-sensitive and includes empty names. Index selection refuses
empty slots, whereas name selection can select one. Removal protects slot zero,
leaves hidden flags intact and does not repair the active cursor. Rename searches
its second argument and writes its first; creation permits a duplicate of the name
at index zero. Clearing layers clears names only. Cycling includes hidden layers.

Listings and template-tree headers retain the original pointer formatting. Mesh
names lose their last four characters; texture names retain their extensions.
Script expansion ignores case when matching `rem` and `include` prefixes, restores
the parent's working path after recursive includes, and appends CRLF without
removing a pre-existing CR. Five successive empty/failed reads terminate expansion.
Short include directives retain the original substring range failure.

Hierarchy writers emit the parent before children, stop at the first empty child
name, and share a case-sensitive visited-name table whose hash ignores case.
Separate-file children are excluded. The vehicle variant resolves child names
without recursing. The category selector retains repeated virtual class-ID calls.
The save methods retain their ignored path arguments, original paths, return values
and ignored writer results. `saveAllObjects` retains duplicate-object destruction
before opening the output and its two serialization passes.

The dedicated ground-position methods return positions without moving objects or
sampling terrain. `saveAllEffects` is empty and `addArchiveFiles` returns zero in
the original; these are recovered bodies. Quick reload reports the original
`Tool removed` Error diagnostic. `makeDirectory` reports its original broken-tool
Error diagnostic and never creates directories, even when that diagnostic is filtered.
The camera-matrix method retains the original null-receiver arm at `0x08330BA0`;
it is not a repaired camera tool.

`getObjectIntensity` returns zero. `getSamplePoints` appends five points in order,
using Y rotations of -22.5, -13.5, -4.5, 4.5 and 13.5 degrees after scaling the
unnormalized direction by distance and 1.1. All points are computed before append.

The existing chosen `getAsString` implementation remains unchanged. No listed
function was replaced by an existing chosen implementation.

## Remaining boundaries and callers

| Boundary | Missing dependency and behavior retained | Current production reach |
| --- | --- | --- |
| `tool-template-name-index` | `deleteAllTemplates` needs typed access to ObjectTemplateManager's private `+0x34` name hash. The original releases the `+0x30` list, clears the list and clears only that hash. Public `deleteAll(false)` additionally clears registries/cursors and resets IDs, so it is not equivalent. A narrow friend declaration for `tool::ObjectTemplateAdm` or a typed access seam in ObjectTemplateManager's header would permit the exact sequence. That header is outside these translation units. | Newly recovered `loadAllTemplates` and `loadAllTemplatesAndObjects` reach this stop when called. Their original console callers remain unbound in ModuleToolObject, so no currently registered command reaches it. |
| `tool-used-template-renderer` | `saveAllUsedTemplates` retains open failure and used-template filename collection. The next original instruction loads a literal-null receiver at `0x0832BF4F`, then calls slot `+0x2C` at `0x0832BF5B`; the renderer-manager interface is unresolved. The networkable-info and `addFile` passes after that call are not enabled. | No current source caller. Original `Editor.saveAllUsedTemplates` executor is unbound. A direct native call with successful open reaches the stop. |
| `tool-entry-point-geometry` | `setShowEntryPoints` retains iteration, entry-radius lookup, `dummySphere` selection and scaling. It stops before the missing `world::getGeometry(IObject*, IObject**)` call at `0x08332010`. That helper belongs to Object.cpp (`0x0831B8F0`): cached geometry returns directly and optionally writes the owner; a cache miss queries IObject and returns that face's cached geometry. After it returns, the original administrator queries IObject again and calls `updateFlags(2, 0)`, regardless of the Boolean input. | No current source caller; original `Editor.ShowEntryPoints` is unbound. Direct native calls return their input when there are no entry markers and stop when an entry marker reaches the missing helper. |
| `tool-flat-archive` | `restoreFolderFromArchive` requires IFlatArchive's inherited interface and file enumeration/read contract. Before that, its `openArchive` caller at `0x083320F9` passes two explicit arguments. The symbol and instructions at `0x08488580` prove `FileManager::openArchive(string const&, bool)`; current FileManager.h/.cpp add an int argument. This pre-existing mismatch must be resolved in that subsystem before wiring the call. | No current source or original direct caller was found; a direct native call reaches the stop. |
| `tool-flat-archive-write` | `saveFolderToArchive` retains setup and the shipped zero-enumeration refusal. Its dormant IFlatArchive writer still needs compression and metadata method contracts and original buffer ownership. | No current source caller; original `Editor.saveFolderToArchive` is unbound. The recovered nonvirtual `addArchiveFiles` always returns zero, so the remaining write frontier cannot be reached by the current implementation. |

Internal calls among recovered functions are connected, including load/save ordering,
hierarchy recursion, spawn-file writers and layer selection. Original external callers
are recorded in `out/tool-objects/xrefs.txt`. ModuleToolObject's missing executors
were not added: they belong to another translation unit. The affected command families
are `Object.deleteAll/list/saveAll/loadAll/setObjectToGround/getGroundPos`,
`ObjectTemplate.list/update/updateAll/save/saveAll/loadAll`, and the corresponding
Editor listing, persistence, reload and layer commands. The ObjectManager render
callers already dispatch both `addChildrenRend` overloads; their bodies were retained.

The Windows client `listLayers` counterpart at `0x00731D60` was inspected directly.
Its 32-byte layer stride reflects the different STL layout; the checked name,
hidden/active text and 128-slot iteration agree with the ELF. Other Windows
counterparts were not established and remain unverified. Linux server instructions
are the behavioral reference for these bodies.

## Function accounting

Every row was `todo` in the baseline scratch measurement. `done` means the ledger
matches a body, not runtime acceptance. The two render overloads were already
implemented; address annotations resolve those matcher misses without duplicating them.

| ELF address | Function | Before | After | Assessment |
| --- | --- | --- | --- | --- |
| `0x083128D0` | `ObjectManager::getObjectIntensity` | todo | done | recovered |
| `0x08313090` | `ObjectManager::getSamplePoints` | todo | done | recovered |
| `0x08316320` | `ObjectManager::addChildrenRend(vector const&, ...)` | todo | done | existing body; matcher miss |
| `0x08316590` | `ObjectManager::addChildrenRend(IObject*, ...)` | todo | done | existing body; matcher miss |
| `0x0832A070` | `ObjectTemplateAdm::listMeshes` | todo | done | recovered |
| `0x0832A290` | `ObjectTemplateAdm::listTextures` | todo | done | recovered |
| `0x0832A7E0` | `ObjectTemplateAdm::listObjects` | todo | done | recovered |
| `0x0832ABA0` | `ObjectTemplateAdm::listTemplates` | todo | done | recovered |
| `0x0832AEB0` | `ObjectTemplateAdm::deleteAllTemplates` | todo | stop | name-index access |
| `0x0832AFB0` | `ObjectTemplateAdm::deleteAllObjects` | todo | done | recovered |
| `0x0832B040` | `makeDirectory` | todo | done | recovered |
| `0x0832B280` | `ObjectTemplateAdm::saveTemplate` | todo | done | recovered |
| `0x0832B860` | `addFile` | todo | done | recovered |
| `0x0832BE60` | `ObjectTemplateAdm::saveAllUsedTemplates` | todo | stop | renderer-manager call |
| `0x0832C5E0` | `ObjectTemplateAdm::saveVehicleTemplate` | todo | done | recovered |
| `0x0832C8B0` | `ObjectTemplateAdm::saveTemporaryVehicleTemplate` | todo | done | recovered |
| `0x0832CB90` | `ObjectTemplateAdm::saveTemplateHierarchy` | todo | done | recovered |
| `0x0832CFE0` | `ObjectTemplateAdm::getTemplateCategory` | todo | done | recovered |
| `0x0832D0B0` | `ObjectTemplateAdm::saveTemplateHierarchy2` | todo | done | recovered |
| `0x0832D5B0` | `ObjectTemplateAdm::saveVehiclesTemplateHierarchy` | todo | done | recovered |
| `0x0832D920` | `ObjectTemplateAdm::saveTemplateToFile` | todo | done | recovered |
| `0x0832E000` | `ObjectTemplateAdm::saveAllSpawnTemplates` | todo | done | recovered |
| `0x0832E2D0` | `ObjectTemplateAdm::listAllVehicles` | todo | done | recovered |
| `0x0832E390` | `ObjectTemplateAdm::setObjectToGround` | todo | done | recovered |
| `0x0832E410` | `ObjectTemplateAdm::getGroundPos` | todo | done | recovered |
| `0x0832E440` | `ObjectTemplateAdm::saveAllTemplates` | todo | done | recovered |
| `0x0832EE50` | `ObjectTemplateAdm::saveAllObjects` | todo | done | recovered |
| `0x0832F740` | `ObjectTemplateAdm::saveAllSpawners` | todo | done | recovered |
| `0x0832F9C0` | `ObjectTemplateAdm::saveSpawners` | todo | done | recovered |
| `0x0832FC60` | `ObjectTemplateAdm::saveAllTemplatesAndObjects` | todo | done | recovered |
| `0x0832FCC0` | `ObjectTemplateAdm::loadAllObjects` | todo | done | recovered |
| `0x0832FFD0` | `ObjectTemplateAdm::loadAllTemplates` | todo | done | recovered; calls name-index frontier |
| `0x083302E0` | `ObjectTemplateAdm::loadAllTemplatesAndObjects` | todo | done | recovered; calls name-index frontier |
| `0x08330570` | `ObjectTemplateAdm::updateTemplate` | todo | done | recovered |
| `0x083306C0` | `ObjectTemplateAdm::updateAllTemplates` | todo | done | recovered |
| `0x083309C0` | `ObjectTemplateAdm::getMoveObjectToCameraMatrix` | todo | done | recovered; retains null-receiver arm |
| `0x08330D60` | `ObjectTemplateAdm::deleteAllLayers` | todo | done | recovered |
| `0x08330DB0` | `ObjectTemplateAdm::getLayerId` | todo | done | recovered |
| `0x08330E40` | `ObjectTemplateAdm::getLayerName` | todo | done | recovered |
| `0x08330E80` | `ObjectTemplateAdm::setActiveLayer` | todo | done | recovered |
| `0x08330ED0` | `ObjectTemplateAdm::setActiveLayerId` | todo | done | recovered |
| `0x08330F20` | `ObjectTemplateAdm::listLayers` | todo | done | recovered |
| `0x08331220` | `ObjectTemplateAdm::createNewLayer` | todo | done | recovered |
| `0x08331290` | `ObjectTemplateAdm::removeLayer` | todo | done | recovered |
| `0x083312E0` | `ObjectTemplateAdm::renameLayer` | todo | done | recovered |
| `0x08331330` | `ObjectTemplateAdm::hideLayer` | todo | done | recovered |
| `0x08331360` | `ObjectTemplateAdm::showLayer` | todo | done | recovered |
| `0x08331390` | `ObjectTemplateAdm::activateNextLayer` | todo | done | recovered |
| `0x08331400` | `ObjectTemplateAdm::isLayerHidden` | todo | done | recovered |
| `0x08331C50` | `ObjectTemplateAdm::quickReloadTemplate` | todo | done | recovered diagnostic |
| `0x08331D40` | `ObjectTemplateAdm::quickReloadActiveTemplate` | todo | done | recovered diagnostic |
| `0x08331E30` | `ObjectTemplateAdm::setShowEntryPoints` | todo | stop | geometry helper |
| `0x08332080` | `ObjectTemplateAdm::saveAllEffects` | todo | done | recovered empty body |
| `0x08332090` | `ObjectTemplateAdm::restoreFolderFromArchive` | todo | stop | archive interface/ABI |
| `0x08332440` | `ObjectTemplateAdm::saveTreeStructure` | todo | done | recovered |
| `0x083327F0` | `ObjectTemplateAdm::saveTemplateTreeStructure` | todo | done | recovered |
| `0x083328A0` | `ObjectTemplateAdm::saveFolderToArchive` | todo | stop | dormant archive writer |
| `0x08333090` | `ObjectTemplateAdm::addArchiveFiles` | todo | done | recovered zero result |

The measurements are under `out/ledger-before/` and `out/ledger-check/`; the
address-by-address comparison is `out/tool-objects/status.csv`. No committed ledger
tables were regenerated. The srv consistency comparison was disabled in memory
with `bf2_ledger.check_srv = lambda *args: None`, without editing the ledger tool.
Both measurements used the exact original binary. Counts changed from 58 todo to
53 done and 5 stop: 51 newly recovered listed bodies and two matcher misses.

The final measurement invocation was:

```sh
python3 - <<'PY'
import sys
sys.path.insert(0, 'tools/tracks')
import bf2_ledger
bf2_ledger.check_srv = lambda *args: None
sys.argv = ['bf2_ledger.py',
    '--binary', '$BF2_ANALYSIS_DIR/retail-linux/ia-32/bf2',
    '--ledger', 'out/ledger-check/ledger.csv',
    '--summary', 'out/ledger-check/summary.md',
    '--bindings', 'out/ledger-check/bindings.csv',
    '--open-functions', 'out/ledger-check/open.csv',
    '--cache', 'out/ledger-check/cache']
bf2_ledger.main()
PY
```

The baseline invocation used the same arguments under `out/ledger-before/` before
source edits. An intermediate after-measurement reused the baseline parser cache;
the final invocation used its copied cache under `out/ledger-check/cache`.

## Validation and reproducible commands

The build helper requests and outcomes were:

| Request file | Exact request | Outcome |
| --- | --- | --- |
| `tool-objects-b1.req` | `build bf2 bf2_aidll` | Failed: two newly added ID references used the wrong namespace; corrected. |
| `tool-objects-b2.req` | `build bf2 bf2_aidll bf2_tool_objects_check` | Failed: the new check needed production BF2 globals with a renamed unused entry point and the real voice-server implementation. The CMake target now supplies them. |
| `tool-objects-b3.req` | `build bf2 bf2_aidll bf2_tool_objects_check` | Passed; strict Linux server and AI links and the check target. |
| `tool-objects-r1.req` | `run bf2_tool_objects_check` | Helper rejected the path, exit 64; no program ran. |
| `tool-objects-r2.req` | `run out/build/linux-x64/bf2_tool_objects_check` | Passed: 55 checks, zero failures. |
| `tool-objects-b4.req` | `build bf2 bf2_aidll bf2_tool_objects_check` | Passed after expanding the formatting/category fixtures. |
| `tool-objects-r3.req` | `run out/build/linux-x64/bf2_tool_objects_check` | Passed: 78 checks, zero failures. |
| `tool-objects-b5.req` | `build bf2 bf2_aidll bf2_tool_objects_check` | Passed after retaining unrounded x87 duplicate-distance intermediates and explicit identity initialization. |
| `tool-objects-r4.req` | `run out/build/linux-x64/bf2_tool_objects_check` | Passed: 78 checks, zero failures. |

Logs and exit codes are the matching `.log` and `.done` files under `out/requests/`.
The fixture tests layer transitions, bounds, capacity, stale cursors, exact listing
whitespace, asset-name formatting, include recursion/CRLF behavior, malformed
includes, vehicle paths/headers, script suppression, ignored writer refusal,
repeated category queries, archive refusal, zero intensity and the five-point fan.
Its in-memory scripts are synthetic. Production cullers are constructed through a
fixture class factory; no module initialization, sockets or game content are used.

The Ghidra command, after copying `$BF2_ANALYSIS_DIR/ghidra-project-bf2-ia32` into
`out/ghidra/tool-objects`, was:

```sh
XDG_CONFIG_HOME="$PWD/out/ghidra/config" \
XDG_CACHE_HOME="$PWD/out/ghidra/cache" \
JAVA_HOME=$BF2_ANALYSIS_DIR/tools/jdk-21.0.13.1+2 \
GHIDRA_HEADLESS_MAXMEM=6G \
$BF2_ANALYSIS_DIR/tools/ghidra_12.1.4_PUBLIC/support/analyzeHeadless \
  out/ghidra/tool-objects bf2 -process bf2 -noanalysis -readOnly \
  -scriptPath out/tool-objects -postScript ToolObjectsEvidence.java \
  out/tool-objects/work.csv out/tool-objects/xrefs.txt
```

The copied project's owner property was adjusted to the local user before the
successful read-only invocation; the original project was not opened or modified.
The initial invocations failed on an unwritable configuration directory and the
copied ownership property. The successful process exited zero and closed the project.

Instructions were inspected using `objdump -d -C --start-address=... --stop-address=...`
on the original ELF for every listed address/size, and `objdump -t -C` for
symbols. Exports, instructions and xrefs are under `out/tool-objects/`.
The Windows comparison used `objdump -d --no-show-raw-insn --start-address=0x00731D60
--stop-address=0x00732080` on the original BF2.exe program file only.
`git diff --check` passed.

MSVC x86 syntax/semantic checks, the Windows x64 strict link, client builds and
retail data/golden-file validation were unavailable here. The syntax gate now
includes ObjectTemplateAdm.cpp explicitly. No game, server boot, map load,
network listener, client join, gameplay or reload path was exercised. Successful
compilation and these content-free checks do not establish those behaviors.
