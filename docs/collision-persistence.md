# Collision persistence and query contracts

The reference is the symbolized Battlefield 2 1.50 Linux ia-32 server. These routines live
in the engine's existing physics translation units; native clients keep their existing
static renderer linkage. They add no ABI slots, image copies or file-format extensions.

| Routine | ELF entry | Contract |
| --- | --- | --- |
| `CollisionMeshTemplate::save` | `0x083A1380` | Refuses an unloaded mesh. Writes each raw geometry/LOD, builds its BSP if needed, and saves that tree. |
| `CollisionMeshTemplate::getDistanceToCapsules` | `0x083A3950` | The debug arm looks up CollisionManager then DebugRenderer, queues one radius-0.1 sphere at each newly transformed contact, then draws its unit normal with colour `0xFFFF`. |
| `CollisionManager::load` | `0x08398C70` | The conversion arm writes `mods/bf2/` + the actual opened mesh path + `.new`, then version words `0,8`, the retained part count, and every part. Releases the output before building part 0's edges. |
| `Bsp::save` | `0x0838D050` | Returns false without a V8 tree; otherwise forwards its save result. It does not serialize the legacy root. |
| `BspNode::getCollidingFacesInsideSphere` | `0x0838EFC0` | Uses shared origin, direction, radius, result vector and stamp. Overlapping splits visit left then right; other splits select one child. |
| `BspNode::getAllFaces` | `0x0838F320` | A leaf applies the negative-facing filter regardless of the Boolean parameter. Internal nodes call `getCollidingFaces` on both children with that parameter. |
| `BspV8::save` | `0x08394C50` | Writes bounds, nodes and face-index pool, including zero-length writes. Always returns true. |
| `MMCell::setSoundTemplate(int, IObjectTemplate*)` | `0x0810E1D0` | Only a new nonnull map entry calls the template's virtual `setIsUsed`. Replacement releases and clears an existing sound; null binding clears only the template. |
| `MMCell::getSound` | `0x0810E360` | Resolves the indexed/fallback cell, creates its missing instance through the sound template's virtual `impl` and `IBfSound::createSound(impl, nullptr)`, and caches the result. |

The MMCell sound calls were already implemented; their obsolete frontier annotations have
been removed. Instances release through `ISound::release`. Dedicated null sound can return a
shared nondeleting instance. Binding an existing entry does not call `setIsUsed` again.

## Stored bytes and failure behaviour

Mesh saves start with a 32-bit geometry count. Each geometry contains a 32-bit raw LOD
count. Each LOD writes a 32-bit face count, eight bytes per face, a 32-bit vertex count,
twelve bytes per vertex, two material bytes per vertex, and 24 bytes of min/max bounds.
The following single byte is ASCII `1` when BSP construction succeeds and ASCII `0`
otherwise. Only the former is followed by a V8 tree.

A V8 tree writes two twelve-byte bounds, a 32-bit node count, sixteen bytes per node,
a 32-bit face-index count, and two bytes per index. No STL object, native pointer or
native container extent enters either payload. Mesh saving uses the vertex count for
material bytes, with no separate material count or bounds check. Stream write return
values and the nested BSP save result are ignored as in the original. Output-open
failure in the conversion arm is not guarded.

The sphere walk preserves the original x87 unordered branches: an unordered plane
distance selects the right child, and an unordered leaf-facing dot is accepted. Both
legacy walkers stamp rejected faces and report true for a nonempty leaf even when they
append nothing. `getAllFaces` must not become a conventional recursive all-face gather.

The dedicated PE confirms mesh save at `0x6B90A0`, BSP forwarding at `0x6C0C30`,
V8 serialization at `0x6C2CF0`,
and conversion at `0x6B06CB..0x6B07EA`. Capsule debug submission is the same sequence
in the dedicated PE (`0x6BBB30..0x6BBC8D`) and BF2.exe (`0x705A10..0x705B6D`):
sphere class 81010, empty technique, then normal line. It has no client-only extra
operation at this boundary. MMCell's corresponding dedicated PE calls are
`0x5ECA74` and `0x5ECAD8`.
The dedicated PE legacy sphere and all-face entries (`0x6C1EF0`, `0x6C2160`)
also retain unordered-facing acceptance and the same child dispatch.

## Reachability

Ordinary map loading reaches `CollisionManager::load` from immediate mesh creation or
deferred `postLevelLoad`. Conversion and the three save routines require the original
conversion cell to be nonzero and the loaded minor version to be at most seven. This
cell defaults to zero; no console command for enabling it is established here. The
original loader aborts on a nonempty version-0 pre-V8 LOD before conversion, so this
arm is not a general-purpose old-format converter. Empty LOD sets can reach it.
The ELF save chain is `0x083992EC -> 0x083A1380 -> 0x0838D050 -> 0x08394C50`.

Ragdoll capsule/object separation calls the capsule query at collision LOD 2 when
capsule collision is enabled and the update mode allows it. A soldier death with a
corpse touching a collision mesh is a client-side way to exercise that caller; a server
must actually simulate the same ragdoll path. The additional sphere/line submission
requires the private draw-intersections cell, which defaults false, and registered
CollisionManager and DebugRenderer singletons. No ordinary console toggle for that
cell is established here. A headless server normally has no reason to enable it.

Neither legacy query has a nonrecursive caller in the analyzed ELF: the sphere entry
has only self-calls, and `getAllFaces` has no code xref. Normal loaded trees use V8.
No player action, map or mode is established as a production trigger for these two
entries. They require an already prepared shared query context if called directly.
The Windows client callers for these two legacy entries have not been established.

`BspBuilder::build2` (`0x08391DF0`) likewise has no dedicated entry: its only code references
are the recursive calls at `0x0839270D` and `0x08392726`, with no immediate address load or
entry pointer in allocated non-executable ELF sections. The constructor calls `build` at
`0x08390945`; the source's private nonvirtual `build2` also has only self-calls. This establishes
dedicated unreachability, not arithmetic equality for a direct tool invocation.

Material-pair scripts bind sounds through MaterialManager and IMMCell on both images.
Collision response and impulse effects query cached sounds on the server as well as
the client; the dedicated backend is silent. On the client, projectile impacts and
soldier movement also query material sounds. Trigger an authored material pair by
walking on its surface, firing into it, or colliding a vehicle with it. First use
creates the sound; later contacts reuse it. These paths do not establish that any
particular content set authors a sound for every material pair.

## Static collision diagnostics

`CollisionCheck.checkStaticCollisionMeshes <lod>` is the original always-active diagnostic
command, registered last with the BF object-template commands. It copies the grid object map,
skips objects without collision geometry and objects with mobile physics, then counts each
undirected triangle edge. Every use after the second produces a diagnostic and, when the AI
static-primitive creator exists, a red world-space line and an object-name label. The maximum
label height starts at `FLT_MIN`, so an entirely negative mesh retains that positive minimum.

The ELF body at `0x08581BF0` aborts when a selected object lacks the requested collision LOD.
It also writes an unopened output `File`, dereferencing a null stream even for the summary
when no objects qualify. The [retail fix](retail-fixes.md#collision-checks-skip-unopened-report-files)
guards only those writes; the command still does not produce a report file. The console
fixture observes edge counting, transform order, map-copy lifetime and the label, then
checks that both a populated check and the empty-map summary return in a child process.

`CollisionMeshTemplate::createDebugMesh` and `extractAdjacencyFromDebugMesh` are members;
their face-color vector is passed by value. Debug resources carry the attested opaque
`geom::IGeometry*` type. Their existing named native adapters remain until the complete
geometry interface and both image tables have been verified.

## Focused validation

`bf2_collision_persistence_check` uses synthetic streams, triangles, real registry/event
objects and typed renderer/sound observers. It includes the relevant production TUs
to select their private configuration and query context without adding a production
test API. It checks unloaded/no-tree refusal, stored widths and call order, empty
pools, ignored transfer failures, V8 roundtrips, legacy traversal/stamps/unordered
comparisons, the capsule debug queue, version-gated conversion and MMCell ownership.
It neither starts the engine nor opens a physical mesh file, socket, map or game.

The BSP-build-false mesh-save arm is preserved from the original instructions but is
not forced through a fake builder. Windows x86/x64 and macOS execution, retail content
roundtrips, renderer output and gameplay require separate validation.

`COLLISION-DEBUG-GEOMETRY-TYPE` remains on the separate collision debug-mesh resources
in `CollisionGeometry.h`; this shape-queue path does not require their complete type.
The existing capsule contact loop appends normals before positions, whereas the ELF
appends positions first (`0x083A3C43..0x083A3CCB`). That ordering is outside the
debug submission and remains unchanged.
