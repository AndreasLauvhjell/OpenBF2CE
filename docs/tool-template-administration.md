# Tool template administration

`Scene/Object/ToolObject/ObjectTemplateAdm.cpp` implements tool commands in the
engine image. It remains in its existing image manifests. The original server
translation unit is attested as `Scene/Object/ToolObject/ObjectTemplateAdm.cpp`.
These commands do not correspond to joining, spawning or entering a vehicle in
ordinary play; the entry-point display command operates on vehicle entry objects
already registered in the world.

## Template deletion

`ObjectTemplateAdm::deleteAllTemplates` releases every template in global-list
order, clears that list, then clears the template-name hash. It deliberately
retains the ID index, working-file provenance, active template cursor and ID
counters. The ID index and active cursor can therefore retain pointers to released
objects. Replacing this operation with `ObjectTemplateManager::deleteAll(false)`
would change those effects and reverse the list/hash clearing order.

The Linux ia-32 instructions are at `0x0832AEB0..0x0832AFA0`: releases occur at
`0x0832AF84`, list clearing at `0x0832AEE8`, and the inlined name-hash clearing loop
at `0x0832AEF0..0x0832AF5E`. The manager is captured once. BF2.exe
`0x007323C0..0x0073241B` performs the same sequence, using the Windows list at
manager `+0x34` and name hash at `+0x3C`; the Linux offsets are `+0x30` and `+0x34`.
Friend access uses the existing C++ members, without new virtual slots or layout
changes.

The original direct caller is `loadAllTemplates` (`0x0832FFD0`, call at
`0x0832FFF1`). `Editor.loadAllTemplatesAndObjects` reaches it before executing
`object/ObjectTemplates.con` and loading `level/Objects.con`, on both server and
client. Loading must complete before the caller clears the active cursor. This
is tool-script reload behavior, not the normal server map-loading lifecycle.

## Entry-point display

`Editor.ShowEntryPoints 1` and `Editor.ShowEntryPoints 0` walk the registered-object
map. Each object answering `IEntryPointObject` gets `dummySphere` geometry, an
optional scale adjustment from its template radius, a geometry lookup whose result
is discarded, and `IObject::updateFlags(2, 0)`. Both Boolean inputs set the same
object flag. The method returns the input and does not write the administrator's
display byte.

The Linux body is `0x08331E30..0x08332071`. The recovered tail queries `IObject`
at `0x08332006`, calls `world::getGeometry` at `0x08332010`, queries `IObject`
again at `0x08332021`, then updates flags at `0x08332036`. The helper
`0x0831B8F0` returns cached geometry or queries `IObject` once more when the cache
is empty. It does not traverse children and its result need not be nonnull.

BF2.exe `0x007331F0..0x007333DE` has the same lookup/flag tail, with helper
`0x0071AE50` called at `0x00733368`. Client `setGeometry` (`0x0071B150`)
creates renderer geometry; the dedicated helper (`0x0831B770`) returns false
without attaching geometry. The dedicated call still performs the subsequent
component query and discarded geometry lookup. No renderer implementation is
added to the server.

The Linux scale arithmetic uses the existing `Platform/X87Compat.h` helpers (extended for
dedicated/AI and opt-in clients; binary32 for default clients except MSVC x86 on every architecture,
see [numeric policy](macos-port.md#port-rules)):
the expansion is stored to float at `0x08331ED7`, but expanded axes remain in
x87 registers through division (`0x08331F56..0x08331F86`). Discarded `FSTS`
copies do not round those live values. Ratios remain extended through the
`0.05f` clamps and are stored to float at `0x08331FB2..0x08331FB8`, before the
second scale query and multiplication. All three clamps preserve unordered ratios:
X and Y use `FCMOVNBE` after comparing the minimum to the ratio; Z uses
`FCMOVBE` (`0x08331FAA..0x08331FAC`), which selects the ratio for unordered input.

MSVC x86 and dedicated arithmetic is unchanged; MSVC x64 clients use the shared binary32
expansion helper and keep the existing float ratios and products.
BF2.exe `0x007332BB..0x007332E6` retains
the expanded X axis through division but reloads the expanded Y and Z axes
from float stores; its clamps also preserve unordered values. The existing MSVC
C++ does not explicitly reproduce all those intermediate rounding boundaries.
Windows arithmetic and runtime validation remain outstanding.

## Remaining boundaries

| Method | Original boundary | Required dependency |
| --- | --- | --- |
| `saveAllUsedTemplates` (`0x0832BE60`, 1913 symbol bytes) | Absolute load from address zero at `0x0832BF4F`, then renderer slot `+0x2C` at `0x0832BF5B`; successful destination open reaches it even with no used templates. | A dedicated-compatible declaration of the existing geometry-template-manager interface, preserving this failure and the later ordered geometry/networkable filename passes. The current shared renderer header imports the plugin-only `HfeAbi.h` contract; it cannot be included in a POSIX dedicated translation unit as it stands. |
| `restoreFolderFromArchive` (`0x08332090`, 932 symbol bytes) | `FileManager::openArchive(path, false)`, then query `IID_IFlatArchive` (`0xD0B8F8FB`) and enumerate/read files. | Correct the complete `openArchive` declaration and all affected callers/overrides, and establish the inherited `IFlatArchive` interface and implementation. |
| `saveFolderToArchive` (`0x083328A0`, 2024 symbol bytes) | Positive enumeration enters archive open/reopen, compression, existence/read/write and metadata methods. | The same archive interface and `openArchive` correction, plus compression slot `+0x74` and metadata slot `+0x38`. |

`Editor.saveAllUsedTemplates <output>` is the original console caller (ELF
`0x0880BA4F`). BF2.exe `0x007345F0` instead loads the live geometry manager at
`0x009A5578` and calls its registry slot at `0x00734703`. Its existing renderer
methods are `GeometryTemplateManager::slot_0x2C` (RendDX9 `0x1015D940`, an empty
vector) and `slot_0x30` (`0x1015D430`, an empty string). The later original Linux
passes query networkable descriptors at `0x0832C0DA`, their defining filenames at
`0x0832C11A`, call `addFile` at `0x0832C27A`, and write the final empty working-path
directive. The diagnostic stop remains in place; an empty vector or successful
return must not substitute for the dedicated null receiver.

The existing filename-collection prefix also reloads the global template-manager
pointer for each filename query. The original captures it in `edi` at
`0x0832BEC1` and reuses that receiver at `0x0832BF33`, including across virtual
template-name calls. This surrounding difference is unchanged.

`FileManager::openArchive(std::string const&, bool)` is `0x08488580`, 398 bytes.
The present source declaration adds an `int` parameter. Restore's call at
`0x083320F9` prepares only the string and Boolean after the receiver. Existing
archive code exposes `IArchive` and `ZipArchive`, but no `IFlatArchive` declaration
or implementation. The corresponding file operations have symbolized ZipArchive
bodies: `readFile` at `0x0848ABE0` (296 bytes), `writeFile` at `0x0848AD10`
(188 bytes), and `findFiles` at `0x0848ADD0` (888 bytes). These establish file-system
operations, not the missing flat archive's complete contract.

Restore has no incoming code reference in the analyzed Linux image and no source
caller or console binding. Its file loop skips directories, allocates one buffer
per file, counts full reads before attempting the output open, and contains no
corresponding buffer deletion. That ownership must be preserved in a faithful
implementation. No player action reaching restore is established.

`Editor.saveFolderToArchive <folder> <recursive> <compress>` calls the writer
(ELF `0x088139ED`). The shipped Linux `addArchiveFiles` (`0x08333090`, 7 bytes)
always returns zero, so the positive-enumeration frontier is unreachable through
that helper on the original server. Native dedicated builds retain that return.
BF2.exe `0x734970` and Windows dedicated `0x6F3D80` enumerate files in OS order,
descending into each eligible directory immediately. Dot-prefixed directories
are skipped; dot files are included. The PEs leave the search handles open.
`[CHOSEN, not recovered]` POSIX clients use `opendir`/`readdir` and `stat` with
the same traversal rules, closing their directory handles. They have no retail
POSIX client counterpart; ordering between siblings follows the native filesystem.

With a nonempty file list the console command reaches the named
`ObjectTemplateAdm::saveFolderToArchive: IFlatArchive writer` diagnostic and
aborts on Windows and POSIX clients. Removing `tool-flat-archive-write` requires
the complete archive metadata/compression methods, allocation ownership and
validated output from the whole writer. The command currently cannot write an
archive. A client restore caller remains unestablished.

## Content-free checks

The POSIX `bf2_tool_objects_check` target includes
`Code/Tests/tool_template_admin_runtime.cpp`. It calls the production methods
using fixture template factories, registered-object maps and scale interfaces.
Checks cover release ordering, visibility of indexes during release, stale ID and
active cursors, repeated empty deletion, name reuse and ID-counter continuity.
Entry checks cover cached and absent geometry, repeated interface queries,
scalable and nonscalable objects, both Boolean inputs and non-entry objects.
On x86 hosts, direct x87 instructions provide an independent scaling oracle across
all four rounding directions, including zeros, subnormals, overflow, infinities,
unordered ratios and a changed second scale result.
The neighboring fixture also checks the archive writer's zero-enumeration return.
No game content, socket listener or game startup is needed. A passing fixture
does not establish a working reload or rendered entry-point display in gameplay.
