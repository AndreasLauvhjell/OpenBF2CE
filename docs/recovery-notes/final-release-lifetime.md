# Final-release lifetime

## What was wrong

`StaticMesh::release` (`Code/BF2/Geom/StaticMesh.cpp`) decremented `m_refCount`, called
the object's scalar deleting destructor through its own vtable slot `+0x34` when the count
reached zero, and then evaluated `return m_refCount` on the freed object.
`ZipArchiveHandler::release` (`Code/BF2/IO/File/ZipArchiveHandler.cpp`) had the same
shape: it freed itself with `::operator delete(this)` and then returned `m_refCount`.

Both functions now keep the decremented count in a local and return that local, which is
what the original binaries do. This corrects an error of the reconstruction: retail
already has the right ordering, so this is not a retail fix and has no entry in
[retail-fixes.md](../retail-fixes.md). Nothing else changes: no ABI, layout, protocol,
file format, destruction order or renderer-unload order, and no platform guard.

## How it was found

The 64-bit Windows client crashed intermittently when leaving a level. Three crash logs
from two different builds, resolved with debug symbols, put the fault at
`dice::hfe::geom::StaticMesh::release +0x55`, the `return m_refCount` line, called from
the renderer thunk `sm_release +0x13`. The release came from world teardown
(`BF2Engine::shutdown` → `GameClient::shutdown` → `GameLogic::unload` →
`ObjectManager::deleteAllRegisteredObjects` → `Object::release` → `Object::~Object`),
where each world object's base map drops its `SmartPtr` to its geometry instance. The
faulting read was the freed instance's reference count. Whether such a read faults
depends on whether the allocator has already reused or unmapped the block, which is why
some runs left the level cleanly.

## Original instructions

Read with `objdump -d` from the Battlefield 2 1.50 images.

| Function | Image and entry | Count kept across the free | Free | Return |
| --- | --- | --- | --- | --- |
| StaticMesh::release | RendDX9.dll x86 `0x10103C20` | `add [ecx+0x34],-1`; `mov esi,[ecx+0x34]` at `0x10103C25` | if zero: `mov eax,[ecx]`; `push 1`; `call [eax+0x34]` at `0x10103C30` | `mov eax,esi` at `0x10103C33` |
| ZipArchiveHandler::release | BF2.exe x86 `0x006ABFD0` | `dec [ecx+4]`; `mov esi,[ecx+4]` at `0x006ABFD4` | if zero: `push ecx`; `call 0x00402D10` at `0x006ABFDC` (operator delete, a jump to Memory.dll `bf_free`) | `mov eax,esi` at `0x006ABFE2` |
| ZipArchiveHandler::release | bf2 ELF i386 `0x0848CE40` | `mov ebx,[eax+4]`; `dec ebx`; `mov [eax+4],ebx` at `0x0848CE4C`..`0x0848CE52` | if zero: `call _ZdlPv` at `0x0848CE63` | `mov eax,ebx` at `0x0848CE57` |

In every image the value returned is the count after the decrement, read once into a
register before the free; the freed object is never read again. The ZIP handler has no
destructor: its last release frees the storage directly.

`0x10103C20` is slot `+0x08` of the StaticMesh primary table at `0x1021B158` (between
getRef `0x10103C10` and queryInterface `0x10103A70`). The ILightSampleable face reaches it
through the adjustor at `0x10103C70` (`sub ecx,0x30`; `jmp 0x10103C20`), which passes the
return value through. A second table at `0x10221B90` shares the same first three slots
(identical bodies folded by the linker). The return value is the IBase release contract,
the remaining count: the `SmartPtr` destructor on the crash path discards it, while any
caller that tests `release() == 0` would have read freed memory on the final release.

## Source sweep

The rest of the tree was searched for the same defect: an object that ends its own
lifetime, or another object's, and then touches it again in the same function.

Method:

- `python3 tools/release_lifetime_scan.py --post-delete` lists every statement in a
  function body under `Code/` that may end an object's lifetime and whose reachable
  remainder still names that object. It recognises `delete X`, `delete[] X`,
  `engineFree`/`free`/`bf_free`/`operator delete` of X (also through a cast), a call
  through an indexed vtable slot with `(X, 1)` (the scalar deleting destructor, as in
  StaticMesh), an explicit `X->~T()`, `X->release()`, `[X->]destroy(1)` and
  argument-less self-destroying helpers, and calls that hand `this` to an owner
  (`remove`/`erase`/`unregister`/`destroy...(this)`). For `this` and thunk `self`
  pointers it reports every remainder other than a bare `return <local or literal>;`,
  because unqualified member names cannot be told apart from locals lexically; this also
  covers members reached through an alias of `this`. The remainder follows the
  enclosing blocks outward, stops at `return`/`break`/`continue`/`throw`, skips the
  other arm of the enclosing `if`, reads both arms of conditional compilation, adds the
  loop body for a deletion inside a loop, and includes macro bodies. It was checked on
  synthetic sources for each of these shapes before it was run over the tree.
- Independently, every `delete this`, `operator delete(this)`, `engineFree(this)`,
  `free(this)`, `bf_free(this)` and indexed-slot call with `(X, 1)` under `Code/`
  (497 sites) was read up to the end of its function.
- The scanner's default mode is an inventory of release definitions, thunks, macro
  expansions and reference-count decrements. The
  [release inventory](release-lifetime-sweep.csv) records the 557 release
  implementations and what each does after the deletion; its evidence column separates
  freshly read original instructions from ledger attribution and source-only checks. The
  [self-destruction list](self-destruction-sweep.csv) records 221 other places where an
  object removes itself from an owner or frees itself (terminal deletion, deferred world
  destruction, non-owning registry removal and lexical false positives).

Result: no further defect. All 276 scanner reports were reviewed: the remainders return
saved locals or the freed address only, belong to the other arm of the deleting branch,
release a reference that another owner still holds (the original's order of attaching a
component to its object and then dropping the factory reference), touch a different
object or a new loop iteration, or reach world objects whose destruction is queued to
`ObjectManager` and drained later.

Limits: this is a lexical search, not a proof. Deletion inside an arbitrary callee that
receives no `this` argument, aliases of objects other than `this`, reentrant callbacks
that drop the last owner, and lifetime ended by another thread are outside it.

## Device-free AddressSanitizer check

`bf2_release_lifetime_asan` (macOS builds) rebuilds the production `StaticMesh.cpp` and
`ZipArchiveHandler.cpp` with AddressSanitizer and links them against the built client's
other objects; `Code/Tests/release_lifetime_runtime.cpp` is its entry point and
`bf2_release_lifetime_asan_check` runs it. For StaticMesh it builds an unloaded
`StaticMeshTemplate` and an instance the way `createInstance` does (engine allocation,
construction, registry insertion, without `load()`), takes the IBase face or the
ILightSampleable face through `queryInterface`, and releases twice through that face: the
first release returns 1, the last returns 0, frees the instance through the real
deleting destructor and removes it from the template's instance set. For the ZIP handler
it creates the handler through its factory and does the same. Both classes can be
constructed without a device in these states.

With the old `release` bodies the check stops on an AddressSanitizer
`heap-use-after-free` read in `sm_release` (StaticMesh inlined) and in
`ZipArchiveHandler::release`, each block freed by the deleting path of the same call;
with the corrected bodies it passes. `release_lifetime_asan.py --negative-control
mesh|handler` repeats that negative run on private copies without touching the sources.

The check covers the final release in these device-free states only. A loaded mesh with
GPU resources, a full level teardown, the Windows and ARM64 runtimes and gameplay are
outside it.
