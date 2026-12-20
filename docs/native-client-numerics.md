# Native client numeric policy

`[CHOSEN, not recovered]` The owner's client precision decision under
[issue #36](https://github.com/kr4uzi/OpenBF2/issues/36) selects binary32 arithmetic
in `Platform/X87Compat.h` for `DEDICATED=0`, except the legacy MSVC x86 client.
The extension to MSVC native clients changes both `BF2X87_CLIENT_FLOAT` (the
helper/type policy) and `BF2_NATIVE_X87` (the portable adapter guards). Every
engine translation unit force-includes `Core/BuildConfig.h`. Every catalogued
translation unit and its include owners include `Platform/NumericPolicyCheck.h`
under `_MSC_VER && !_M_IX86`, before any numeric guard or image guard. This small
header rejects a missing `Core/BuildConfig.h` on every MSVC-family non-x86
compilation of those files, including dedicated/AI builds and compilations with
`DEDICATED` undefined, even when the arithmetic header would be disabled. The
adapter-selection checks remain client-only. `X87Compat.h` also checks both halves
of the selection; the client `FreeCamera.cpp` and numeric policy fixture check it too.

Retail BF2.exe starts at 53-bit precision (`_controlfp`, `0x83DBBC`), then its D3D9
device creation without `D3DCREATE_FPU_PRESERVE` selects 24-bit arithmetic on the
device thread. The native binary32 policy follows that precision, with the
exponent-range and exact-load limits described in [port rules](macos-port.md#port-rules).
It is an intentional port policy, not an assertion that every thread and every
floating-point expression in retail used binary32.

## Selection and scope

The default `_MSC_VER && !_M_IX86 && !DEDICATED` predicate includes clang-cl x64
and MSVC/clang-cl ARM64 clients. Plain MSVC previously used binary64 `long double`;
clang-cl configurations that define `__LDBL_MANT_DIG__ != 64` could previously
select software extended instead. Their default now selects binary32. ARM64
Windows compilation and runtime are not established by this predicate.

MSVC x86, every dedicated image and the AI library retain their existing default
selection. The AI manifest always compiles with `DEDICATED=1`, including when
loaded by a client. Apple/Linux and other non-MSVC builds retain their previous
selection. In particular, the Windows adapter guards retain the old MinGW arms:
the new bypass and the Windows statistics/team-balance binary32 aliases require
`_MSC_VER` as well as the native-client selection. Without that requirement 31
MinGW translation units would change arms; that collateral selection change is
excluded here to preserve the requested non-MSVC scope.

On plain MSVC native clients, `BF2X87_CLIENT_EXACT_EXTENDED` selects the legacy binary64
type **and** legacy Windows adapters: `BuildConfig.h` does not define
`BF2_NATIVE_X87`. Explicitly supplying that adapter macro together with the
extended opt-in is an error. Clang-cl keeps its previous extended type selection
under that opt-in; configurations selecting `ExtendedFloat` remain unverified on
Windows. `BF2_TEST_SOFT_EXTENDED` is rejected on plain MSVC because
`ExtendedFloat` needs `unsigned __int128` and compiler builtins. Clang-cl is
excluded from that rejection; its existing dedicated/AI software selection and
explicit software override remain available, with Windows execution unverified.
GCC/Clang extended opt-ins and `BF2_TEST_CLIENT_FLOAT` retain their existing roles.
Contradictory test overrides are not supported configurations.

The arithmetic type is not an engine/AI interface type. The client engine loads the
AI library built with `DEDICATED=1`, so both must declare identical virtual returns.
`[CHOSEN, not recovered]` `AIInterfaceReturn<Stored>` in `Platform/AIExtendedReturn.h`
keeps the dedicated image's return conversion for timer update time and terrain
altitude: native non-MSVC x87 uses long double; MSVC and software-extended hosts
use double and float respectively. The build-wide `BF2_TEST_SOFT_EXTENDED` and
`BF2_TEST_CLIENT_FLOAT` overrides retain that stored representation in both images;
the per-image arithmetic flags and client extended opt-in do not select the carrier.
Computation within each image is unchanged.
The existing slope, field-of-view-modifier and map maximum-slope interfaces use
`AIExtendedReturn`, including its software-extended carrier. The device-free
`bf2_ai_interface_{client,dedicated}_{native,float,exact,soft}_check` targets compile
their provider and caller with separate image definitions and test the live returns.
CTest registers them with `BUILD_TESTING=ON`; plain MSVC omits the soft targets.
Build the group with `cmake --build <build> --target bf2_ai_interface_checks -j2`,
then run `ctest --test-dir <build> -R '^bf2_ai_interface_' --output-on-failure`.

## Per-image operation order

The original program files were read without modification. BF2.exe 1.50 is PE x86,
SHA-256 `2f08d8fced27d8512fc0d0681c33a0eb066947af08d156b191744cc89f4ac257`.
Its instructions were inspected through REA/Ghidra; the dedicated PE instructions
were cross-checked with `llvm-objdump`. The existing ELF addresses identify the
Linux reference order; that order is retained by the Mac/Linux ports.

| Function | BF2.exe | Bf2_w32ded.exe | Linux ELF |
| --- | --- | --- | --- |
| `PlayerManager::getTeamToAddPlayer` | `0x4D7790` | `0x4503A0` | `0x8302040` |
| `BasicNetworkStats::updateServerStats` | `0x6BAE90` | `0x666640` | `0x84717A0` |
| `GraphicalNetworkStats::updateGraphs` | `0x6BB090` | `0x666840` | `0x8472A60` |

BF2.exe `0x4D7805..0x4D783E` computes the reciprocal of the weight sum, multiplies
each weight by it, and spills the targets and errors to float. The team-2 count
also spills to float. Placement scores remain on the x87 stack through comparison
(`0x4D7937..0x4D79AC`). The dedicated PE uses the same order, starting at
`0x450423`. The ELF uses direct weight division and float placement-score stores.
Windows keeps the PE ordering at the selected precision; the native policy does
not rewrite the ELF ordering.

BF2.exe `0x6BAF55..0x6BB03F` spills both read-total additions, retains the write
total, and divides each sample by its total before multiplying by 100. The
dedicated PE does the same at `0x666705..0x6667EF`. The ELF
`0x847181E..0x84718CF` multiplies by 100 before division. The graph update
multiplies by the binary32 constant `0x3A83126F` (`0.001f`): BF2.exe
`0x6BB0BE`/`0x6BB0D3`, constant `0x89ABD4`; dedicated PE
`0x66686E`/`0x666883`, constant `0x78A724`. ELF
`0x8472A82`/`0x8472AA4` instead divides by 1000.

These `[PLATFORM]` differences can produce different rounded percentages, graph
values and team-selection comparisons on a Windows host versus a Mac/Linux host,
even when both hosts use binary32. They preserve the shipped per-image ordering;
they are not a regression introduced by enabling the MSVC client adapters. The
precision change itself remains `[CHOSEN, not recovered]`. This is not a claim of
bit-identical cross-host simulation or Windows gameplay validation.

For example, with binary32 rounding after each operation, a sample of 1 out of a
total of 3 produces percentage bits `0x42055556` in PE order and `0x42055555` in
ELF order. These are arithmetic illustrations of the inspected expressions, not
results from a Windows game session.

## Known binary64 expressions

`[CHOSEN, not recovered]` On hosts without x87, including Apple silicon,
`perspectiveScales` approximates FPTAN with binary64 `tan`, retaining that result
until the policy-rounded reciprocal. `cotangentFromSinCos` likewise retains
binary64 `cos` and `sin` until their policy-rounded division. Neither rounds the
transcendental operands to binary32 first. On x86 these two helpers execute the
original x87 instructions with client precision selected locally and restore the
caller's control word. Transcendental last bits can differ across x87 processors
and from libm; bit-identical projection and zoom across those hosts is not promised.

Stored FSINCOS pairs use `bf2x87::trig` after the radians store. An unstored FSIN
or FCOS result instead uses `sineOperand` or `cosineOperand`: binary64 libm retains
the approximation until the consuming operation rounds under the selected policy.
Rounding that result to `Real` before its first multiply can change particle
quantization, UV transforms and camera shake. This approximation is intentional
port policy; the operation order and float stores come from the client instructions.

The native `ShadowProjectionLayout::yawPitchRoll` remains an Euler approximation of
the imported D3DX operation. D3DX9_25 `0x0043FF06` dispatches through a quaternion:
the baseline quaternion body `0x00440D12` uses FSINCOS, while the SSE/SSE2 optimization tables
select `0x0060734B`/`0x00609017` with vector trigonometry. The active table in the
reference capture has not been inspected, so this fallback is not claimed to match
the imported operation. The non-dispatched perspective helper `0x00440609` does
use a stored FSINCOS pair and is reproduced by `storedTrigPerspective`.

## Windows light perspective library

`makeFrustumPerspectiveMatrix` keeps the original `D3DXMatrixPerspectiveFovLH` call
on Windows x86 and x64, including the no-SDK DLL import path. RendDX9 PE
`0x10079720` computes and stores the reciprocal aspect, then calls the import at
`0x1007974C`. Platforms whose D3DX subset lacks
the helper, including the Windows seam build (`BF2_GFX_SEAM=ON`, which compiles the
renderer against that subset), replay D3DX9_25 `0x00440609`: stored float half-angle and FSINCOS pair,
then PC24 cotangent, aspect division, depth division and depth-times-near. The
camera's FPTAN projection and zoom helpers are separate and remain unchanged.

The owner accepted the measured Windows library difference on 2026-12-04. Of
4,470 cases, only case 2451 differed, in elements 0 and 5:

| Input or result | Value |
| --- | --- |
| FOV | `0x1.97d168p+0` |
| D3DX aspect (`1 / Frustum::m_aspect`) | `1` |
| Near | `0x1.99999ap-4` |
| Far | `300` |
| 32-bit D3DX arithmetic replay, PC24 | `0x3f7a5e46` |
| 64-bit D3DX library | `0x3f7a5e47` |

The measured library was the system's x64 `d3dx9_25.dll`, with no copy in the
client's folder; its version and hash were not recorded. The other 4,469 cases
agreed. This is a measured platform difference, not a replacement arithmetic
policy or evidence that either result improves a rendered image.

Build `bf2_d3dx_perspective_compare` on Windows x64 and run it with the absolute
path of the client's x64 D3DX DLL. A test-only MASM oracle replays the original
32-bit sequence. The default cases cover light near/far ranges, aspects, named
light FOVs and a dense angular sweep. An optional text file adds captured values,
one `fov aspect near far` row per line. The program prints differing elements as
CSV (`case,fov,aspect,near,far,element,x86_pc24,x64_d3dx`) and a summary:

```text
D3DX perspective: cases=4470 differing_cases=1 differing_elements=2 DIFFERENT
SINCOS cases=1053047 differing=0 EQUAL
```

Both lines above were measured on Windows x64. SINCOS compares production CRT
sine/cosine float words against PC24 FSINCOS for the projection half-angles and
1,048,577 uniformly spaced angles in [-pi, pi]. Both paths use round-to-nearest;
the x64 DLL sees PC24 in the x87 control word, independently of SSE2 precision.
Exit zero means the measurement completed, including an accepted difference;
exit two means a DLL, export or input could not be loaded. CTest uses
`BF2_D3DX_PERSPECTIVE_DLL` and skips with code 77 when it is unset. No device,
game content, network or audio is used.

## Terrain arithmetic and binary64 boundaries

The default terrain LOD walk uses the nearest point of the patch's XZ box, a square root, and the
camera height above terrain. Equality chooses the nearer LOD; unordered distance
chooses LOD 2. Crack repair runs in visible-list order and reads retained neighbour
state, including invisible neighbours' LODs in the LOD-2 demotion scan. Nodes below
an unvisited parent are not reset every frame. Matching this stateful contract does
not establish matching raster coverage without the draw inputs and GPU output.

The policy is scoped to the numeric adapters, not a global replacement of double.
These pre-existing expressions are retained deliberately:

| Site | Retained calculation and reason |
| --- | --- |
| `RendDX9/BF2Render.cpp`, display-mode enumeration | Double aspect-ratio division/subtraction and a +/-0.1 threshold. This filters display modes before device creation; it does not drive simulation or packet data. |
| `IO/Network/NetworkStats.cpp`, read/write stream sampling | Signed int32 counter plus float sample in double, followed by one float store. This keeps the exact integer load and the existing Windows accumulation path rather than rounding the counter before addition. These are telemetry counters. |
| `Game/Main/HealthMonitor.cpp`, `sampleFrame` | Double `1.0L / frameTime` on MSVC, then a float sample. This is FPS logging only; no scheduling, gameplay or protocol decision consumes it. |
| `IO/BitStream.cpp`, `readNormalVector`, `_M_X64` arm | Double `sin`/`cos` on already rounded float angles, each result cast to float before float products. This existing native Windows codec policy is retained; Mac/Linux x86-64 use `sinf`/`cosf`. Production BitStream fixtures cover conversion and malformed-buffer behavior, but do not prove identical results from different host libm implementations. |

## Windows build audit

The inventory must include files with no source hunk: defining `BF2_NATIVE_X87`
changes existing guards, and changing `Real` also affects existing helper users.
Regenerate the machine-readable inventory from the repository root:

```sh
python3 tools/tracks/numeric_guard_inventory.py --base 9921a15d --write-catalog
```

`out/numeric-selection/msvc-guards.csv` includes every compiler, Windows and
`BF2_NATIVE_X87` guard in numeric sources, its old/new line and complete first
arm, enclosing conditions, and whether that arm is active before/after. A false
selection can mean an enclosing condition excluded it. AI entries are evaluated
with their actual `DEDICATED=1` contract. `active-files.csv` distinguishes direct
source selection changes from unchanged source tokens that depend on the shared
helper/type selection. This is preprocessing evidence only; includes are not
expanded and no MSVC standard library or compiler is impersonated for compilation.

The checked-in catalog below deliberately also includes active helper/type users,
not only changed guard arms. It is a conservative Windows compile audit: some
conversion-only users retain the same numerical result. Shared `.h` and `.inl`
files are checked through every owner that includes them, not as standalone
translation units. The source manifests remain authoritative for image ownership.

Audit include visibility separately from source-arm selection:

```sh
python3 tools/tracks/numeric_include_audit.py
```

This uses two preprocessing workers, one translation unit at a time, under an
explicit MSVC x64 client macro profile. It expands repository includes, records
active `bf2x87`/`rendmath` declarations before qualified uses and imported adapter
calls, and checks that omitting the forced include is rejected. It covers all 148
catalogued `.cpp` files, the additional owners below, and the explicit RendDX9,
SwiffPlayer and BF2Audio `.cmd` source lists (including optional entries). Per-file
results and preprocessed text are in `out/numeric-includes/`. System and SDK
includes are omitted and listed separately; `/MD` and the April 2005 SDK's version
macros are supplied explicitly. This proves conditional declaration visibility,
not overload resolution, C++ syntax, Windows headers, code generation or linking.

`VideoOptions.cpp` now also includes `X87Compat.h` for MSVC portable-adapter
arithmetic, retaining the existing Apple/Linux includes. Host/CPU headers keep their platform guards.
The clang-cl numeric fixture excludes the host x87 oracle, whose ten-byte loads and
stores require an 80-bit `long double`. In `portable_x87.cpp`,
`macos_bitstream_numeric.cpp` and `degree_constants.cpp`, the fixture pragmas
precede the helper includes on every compiler: plain MSVC uses
`#pragma fenv_access(on)`; other compilers use `#pragma STDC FENV_ACCESS ON`.
In particular, the inline production math from `UAVVehicleMath.h` and
`RendDX9Math.h` is compiled inside the degree fixture with FP-environment access
enabled. Production translation units do not enable it; a fixture result alone
does not establish production code generation. The rounding-mode and exception-flag
checks need floating-point environment access; MSVC's default `/fp:precise` alone
does not enable it. Intentional overflow and zero-division cases in these fixtures
can diagnose C4756/C4723 in the inlined
helpers; no production warning suppression is added.

For the Windows handoff, build the x64 client and its renderer, SwiffPlayer and
audio plugins, and compare the compile log and dependencies against this catalog.
Also build the x86 client and x86/x64 dedicated and AI images. Run
`bf2_numeric_policy_{client,dedicated,aidll,float,exact}_check` on Windows x86/x64;
on x64 run `bf2_portable_x87_client_check` and
`bf2_bitstream_numeric_client_check`. Confirm that a missing forced include is
rejected. Mac forced-arm checks do not validate MSVC overload resolution, headers,
code generation, strict links or runtime behavior. No recovery frontier is retired
by the policy change; joined and playable clients remain separate validation.

<!-- BEGIN GENERATED NUMERIC CATALOG -->

This audit covers 176 adapter/helper source files (148 `.cpp`, 21 `.inl`, 7 `.h`). The policy/check headers are `Core/BuildConfig.h`, `Platform/X87Compat.h` and `Platform/NumericPolicyCheck.h`; [Math/PortableX87.h](../Code/BF2/Math/PortableX87.h) supplies the expression adapters.

### Files with active source selection changes

133 files. "Diff" means a source hunk relative to `9921a15d`, including comments.

| Source | Diff |
| --- | --- |
| [External/BFMeme/AlphaFadeEffect.cpp](../Code/BF2/External/BFMeme/AlphaFadeEffect.cpp) | yes |
| [External/BFMeme/CullNode.cpp](../Code/BF2/External/BFMeme/CullNode.cpp) | yes |
| [External/BFMeme/Data.cpp](../Code/BF2/External/BFMeme/Data.cpp) | yes |
| [External/BFMeme/IntData.cpp](../Code/BF2/External/BFMeme/IntData.cpp) | yes |
| [External/BFMeme/MovePointer.cpp](../Code/BF2/External/BFMeme/MovePointer.cpp) | yes |
| [External/BFMeme/Quad.cpp](../Code/BF2/External/BFMeme/Quad.cpp) | yes |
| [External/BFMeme/SetVariableSineAction.cpp](../Code/BF2/External/BFMeme/SetVariableSineAction.cpp) | yes |
| [External/BFMeme/SetVariableSoftAction.cpp](../Code/BF2/External/BFMeme/SetVariableSoftAction.cpp) | yes |
| [External/BFMeme/TransformNode.cpp](../Code/BF2/External/BFMeme/TransformNode.cpp) | yes |
| [External/gameswf/SwiffPlayer/SwiffPlayer.cpp](../Code/BF2/External/gameswf/SwiffPlayer/SwiffPlayer.cpp) | yes |
| [External/gameswf/gameswf_text.cpp](../Code/BF2/External/gameswf/gameswf_text.cpp) | yes |
| [Game/GameLogic/PlayerVOHelp.cpp](../Code/BF2/Game/GameLogic/PlayerVOHelp.cpp) | yes |
| [Game/GameLogic/ServerGameLogic.cpp](../Code/BF2/Game/GameLogic/ServerGameLogic.cpp) | yes |
| [Game/Main/HealthMonitor.cpp](../Code/BF2/Game/Main/HealthMonitor.cpp) | yes |
| [Game/Objects/Base/Camera.cpp](../Code/BF2/Game/Objects/Base/Camera.cpp) | yes |
| [Game/Objects/Base/FreeCamera.cpp](../Code/BF2/Game/Objects/Base/FreeCamera.cpp) | yes |
| [Game/Objects/Base/SimpleObject.cpp](../Code/BF2/Game/Objects/Base/SimpleObject.cpp) | yes |
| [Game/Objects/Fx/Particle.cpp](../Code/BF2/Game/Objects/Fx/Particle.cpp) | yes |
| [Game/Objects/Game/ForceObject.cpp](../Code/BF2/Game/Objects/Game/ForceObject.cpp) | yes |
| [Game/Objects/Game/LadderContainer.cpp](../Code/BF2/Game/Objects/Game/LadderContainer.cpp) | yes |
| [Geom/BundledMesh.cpp](../Code/BF2/Geom/BundledMesh.cpp) | yes |
| [Geom/BundledMeshDraw.cpp](../Code/BF2/Geom/BundledMeshDraw.cpp) | yes |
| [Geom/DecalSystem/DecalObject.cpp](../Code/BF2/Geom/DecalSystem/DecalObject.cpp) | yes |
| [Geom/DecalSystem/DecalRenderer.cpp](../Code/BF2/Geom/DecalSystem/DecalRenderer.cpp) | yes |
| [Geom/DecalSystem/DecalTemplate.cpp](../Code/BF2/Geom/DecalSystem/DecalTemplate.cpp) | yes |
| [Geom/LightmapGeneration/LightmapGeneration.cpp](../Code/BF2/Geom/LightmapGeneration/LightmapGeneration.cpp) | yes |
| [Geom/LightmapGeneration/MeshLightSampling.cpp](../Code/BF2/Geom/LightmapGeneration/MeshLightSampling.cpp) | yes |
| [Geom/LightningManager.cpp](../Code/BF2/Geom/LightningManager.cpp) | yes |
| [Geom/NametagManager.cpp](../Code/BF2/Geom/NametagManager.cpp) | yes |
| [Geom/NametagManagerUpdate.inl](../Code/BF2/Geom/NametagManagerUpdate.inl) | yes |
| [Geom/ObjectDrawer.cpp](../Code/BF2/Geom/ObjectDrawer.cpp) | yes |
| [Geom/Overgrowth/OverGrowth.cpp](../Code/BF2/Geom/Overgrowth/OverGrowth.cpp) | yes |
| [Geom/Overgrowth/OverGrowthCellRender.cpp](../Code/BF2/Geom/Overgrowth/OverGrowthCellRender.cpp) | yes |
| [Geom/Overgrowth/OverGrowthCells.cpp](../Code/BF2/Geom/Overgrowth/OverGrowthCells.cpp) | yes |
| [Geom/Overgrowth/OverGrowthLoad.cpp](../Code/BF2/Geom/Overgrowth/OverGrowthLoad.cpp) | yes |
| [Geom/Overgrowth/OverGrowthRender.cpp](../Code/BF2/Geom/Overgrowth/OverGrowthRender.cpp) | yes |
| [Geom/ParticleSystem/NSAParticleSystemTemplate.cpp](../Code/BF2/Geom/ParticleSystem/NSAParticleSystemTemplate.cpp) | yes |
| [Geom/ParticleSystem/ParticleInstanceType0Emission.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType0Emission.inl) | yes |
| [Geom/ParticleSystem/ParticleInstanceType0Update.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType0Update.inl) | no |
| [Geom/ParticleSystem/ParticleInstanceType1.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType1.inl) | no |
| [Geom/ParticleSystem/ParticleInstanceType1Emission.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType1Emission.inl) | yes |
| [Geom/ParticleSystem/ParticleInstanceType1Update.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType1Update.inl) | no |
| [Geom/ParticleSystem/ParticleInstanceType2.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType2.inl) | no |
| [Geom/ParticleSystem/ParticleInstanceType2Emission.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType2Emission.inl) | yes |
| [Geom/ParticleSystem/ParticleInstanceType2Update.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType2Update.inl) | no |
| [Geom/ParticleSystem/ParticleInstanceType3Emission.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType3Emission.inl) | yes |
| [Geom/ParticleSystem/ParticleInstanceType3Update.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType3Update.inl) | no |
| [Geom/ParticleSystem/ParticleInstanceType4Emission.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType4Emission.inl) | yes |
| [Geom/ParticleSystem/ParticleInstanceType4Update.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType4Update.inl) | no |
| [Geom/ParticleSystem/ParticleManagerRuntime.inl](../Code/BF2/Geom/ParticleSystem/ParticleManagerRuntime.inl) | yes |
| [Geom/ParticleSystem/ParticleRendererActive.inl](../Code/BF2/Geom/ParticleSystem/ParticleRendererActive.inl) | yes |
| [Geom/ParticleSystem/ParticleRendererConstruction.inl](../Code/BF2/Geom/ParticleSystem/ParticleRendererConstruction.inl) | yes |
| [Geom/ParticleSystem/ParticleRendererDraw.inl](../Code/BF2/Geom/ParticleSystem/ParticleRendererDraw.inl) | no |
| [Geom/ParticleSystem/ParticleRendererMesh.inl](../Code/BF2/Geom/ParticleSystem/ParticleRendererMesh.inl) | no |
| [Geom/ParticleSystem/ParticleRendererNsa.inl](../Code/BF2/Geom/ParticleSystem/ParticleRendererNsa.inl) | yes |
| [Geom/ParticleSystem/ParticleSystemManager.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp) | yes |
| [Geom/ParticleSystem/ParticleSystemTemplate.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemTemplate.cpp) | yes |
| [Geom/ParticleSystem/TrailSystemTemplate.cpp](../Code/BF2/Geom/ParticleSystem/TrailSystemTemplate.cpp) | yes |
| [Geom/QuadPatch.cpp](../Code/BF2/Geom/QuadPatch.cpp) | yes |
| [Geom/QuadPatchEditable.cpp](../Code/BF2/Geom/QuadPatchEditable.cpp) | yes |
| [Geom/Rain/RainManager.cpp](../Code/BF2/Geom/Rain/RainManager.cpp) | yes |
| [Geom/RoadCompiled.cpp](../Code/BF2/Geom/RoadCompiled.cpp) | yes |
| [Geom/RoadEditable.cpp](../Code/BF2/Geom/RoadEditable.cpp) | yes |
| [Geom/RoadEditableTessellate.inl](../Code/BF2/Geom/RoadEditableTessellate.inl) | no |
| [Geom/SkinnedMesh.cpp](../Code/BF2/Geom/SkinnedMesh.cpp) | yes |
| [Geom/StaticMesh.cpp](../Code/BF2/Geom/StaticMesh.cpp) | yes |
| [Geom/StaticMeshMaterial.cpp](../Code/BF2/Geom/StaticMeshMaterial.cpp) | yes |
| [Geom/StaticMeshTemplate.cpp](../Code/BF2/Geom/StaticMeshTemplate.cpp) | yes |
| [Geom/SurroundingPatch.cpp](../Code/BF2/Geom/SurroundingPatch.cpp) | yes |
| [Geom/SurroundingPatchEditable.cpp](../Code/BF2/Geom/SurroundingPatchEditable.cpp) | yes |
| [Geom/SwiffRender.cpp](../Code/BF2/Geom/SwiffRender.cpp) | yes |
| [Geom/Terrain.cpp](../Code/BF2/Geom/Terrain.cpp) | yes |
| [Geom/TerrainArithmetic.h](../Code/BF2/Geom/TerrainArithmetic.h) | yes |
| [Geom/TerrainCullerConsole.cpp](../Code/BF2/Geom/TerrainCullerConsole.cpp) | yes |
| [Geom/TerrainDraw.cpp](../Code/BF2/Geom/TerrainDraw.cpp) | yes |
| [Geom/TerrainEditable.cpp](../Code/BF2/Geom/TerrainEditable.cpp) | yes |
| [Geom/TerrainLightSampling.cpp](../Code/BF2/Geom/TerrainLightSampling.cpp) | yes |
| [Geom/UndergrowthSystem.cpp](../Code/BF2/Geom/UndergrowthSystem.cpp) | yes |
| [Geom/UndergrowthSystemLoad.cpp](../Code/BF2/Geom/UndergrowthSystemLoad.cpp) | yes |
| [Geom/UndergrowthSystemRender.cpp](../Code/BF2/Geom/UndergrowthSystemRender.cpp) | yes |
| [Geom/WeatherManager.cpp](../Code/BF2/Geom/WeatherManager.cpp) | yes |
| [Geom/XpLightManager.cpp](../Code/BF2/Geom/XpLightManager.cpp) | yes |
| [GeomMisc/DebugBoxMesh.cpp](../Code/BF2/GeomMisc/DebugBoxMesh.cpp) | yes |
| [GeomMisc/DebugCircleDrawer.cpp](../Code/BF2/GeomMisc/DebugCircleDrawer.cpp) | yes |
| [GeomMisc/DebugLineDrawer.cpp](../Code/BF2/GeomMisc/DebugLineDrawer.cpp) | yes |
| [GeomMisc/DebugLineGraphD3d.cpp](../Code/BF2/GeomMisc/DebugLineGraphD3d.cpp) | yes |
| [GeomMisc/DebugMeshCommon.h](../Code/BF2/GeomMisc/DebugMeshCommon.h) | no |
| [GeomMisc/DebugPlaneMesh.cpp](../Code/BF2/GeomMisc/DebugPlaneMesh.cpp) | yes |
| [GeomMisc/DebugRenderer.cpp](../Code/BF2/GeomMisc/DebugRenderer.cpp) | yes |
| [GeomMisc/DebugSphereMesh.cpp](../Code/BF2/GeomMisc/DebugSphereMesh.cpp) | yes |
| [GeomMisc/DebugTextWriter.cpp](../Code/BF2/GeomMisc/DebugTextWriter.cpp) | yes |
| [GeomMisc/PerlinNoise.cpp](../Code/BF2/GeomMisc/PerlinNoise.cpp) | yes |
| [IO/BitStream.cpp](../Code/BF2/IO/BitStream.cpp) | yes |
| [IO/Network/NetworkStats.cpp](../Code/BF2/IO/Network/NetworkStats.cpp) | yes |
| [Math/Frustum.cpp](../Code/BF2/Math/Frustum.cpp) | yes |
| [Math/Mat4.cpp](../Code/BF2/Math/Mat4.cpp) | yes |
| [Math/Mat4Inverse.cpp](../Code/BF2/Math/Mat4Inverse.cpp) | yes |
| [Math/PortableX87.h](../Code/BF2/Math/PortableX87.h) | yes |
| [Math/Quat.cpp](../Code/BF2/Math/Quat.cpp) | yes |
| [Menu/BF2HudManager.cpp](../Code/BF2/Menu/BF2HudManager.cpp) | yes |
| [Menu/BF2HudManagerAbilities.cpp](../Code/BF2/Menu/BF2HudManagerAbilities.cpp) | yes |
| [Menu/BF2HudManagerChatInput.cpp](../Code/BF2/Menu/BF2HudManagerChatInput.cpp) | yes |
| [Menu/BF2HudManagerHudEvents.cpp](../Code/BF2/Menu/BF2HudManagerHudEvents.cpp) | yes |
| [Menu/BF2HudManagerInput.cpp](../Code/BF2/Menu/BF2HudManagerInput.cpp) | yes |
| [Menu/BF2HudManagerPointer.cpp](../Code/BF2/Menu/BF2HudManagerPointer.cpp) | yes |
| [Menu/BF2HudManagerProjection.cpp](../Code/BF2/Menu/BF2HudManagerProjection.cpp) | yes |
| [Menu/BF2HudManagerSpottedTarget.cpp](../Code/BF2/Menu/BF2HudManagerSpottedTarget.cpp) | yes |
| [Menu/BF2HudManagerUpdate.cpp](../Code/BF2/Menu/BF2HudManagerUpdate.cpp) | yes |
| [Menu/Bf2CullNode.cpp](../Code/BF2/Menu/Bf2CullNode.cpp) | yes |
| [Menu/Bf2HoverNode.cpp](../Code/BF2/Menu/Bf2HoverNode.cpp) | yes |
| [Menu/Bf2TransformNode.cpp](../Code/BF2/Menu/Bf2TransformNode.cpp) | yes |
| [Menu/BfListBoxData.cpp](../Code/BF2/Menu/BfListBoxData.cpp) | yes |
| [Menu/BfNewListBoxNode.cpp](../Code/BF2/Menu/BfNewListBoxNode.cpp) | yes |
| [Menu/BfTransformNode.cpp](../Code/BF2/Menu/BfTransformNode.cpp) | yes |
| [Menu/HudAmmo.cpp](../Code/BF2/Menu/HudAmmo.cpp) | yes |
| [Menu/HudCommander.cpp](../Code/BF2/Menu/HudCommander.cpp) | yes |
| [Menu/HudQuestionManager.cpp](../Code/BF2/Menu/HudQuestionManager.cpp) | yes |
| [Menu/HudVehicleFrontiers.cpp](../Code/BF2/Menu/HudVehicleFrontiers.cpp) | yes |
| [Menu/HudVehicleInformation.cpp](../Code/BF2/Menu/HudVehicleInformation.cpp) | yes |
| [Physics/PhysicsSpring.cpp](../Code/BF2/Physics/PhysicsSpring.cpp) | yes |
| [RendDX9/BF2Render.cpp](../Code/BF2/RendDX9/BF2Render.cpp) | yes |
| [RendDX9/PostProductionFrameWork.cpp](../Code/BF2/RendDX9/PostProductionFrameWork.cpp) | yes |
| [RendDX9/RendDX9Init.cpp](../Code/BF2/RendDX9/RendDX9Init.cpp) | yes |
| [RendDX9/RendDX9Math.h](../Code/BF2/RendDX9/RendDX9Math.h) | yes |
| [RendDX9/RenderQueues.cpp](../Code/BF2/RendDX9/RenderQueues.cpp) | yes |
| [RendDX9/VideoOptions.cpp](../Code/BF2/RendDX9/VideoOptions.cpp) | yes |
| [RendMisc/EnvMapSystem/EnvMapManager.cpp](../Code/BF2/RendMisc/EnvMapSystem/EnvMapManager.cpp) | yes |
| [RendMisc/RenderView.cpp](../Code/BF2/RendMisc/RenderView.cpp) | yes |
| [Scene/Object/Object.cpp](../Code/BF2/Scene/Object/Object.cpp) | yes |
| [Scene/Object/ObjectManager.cpp](../Code/BF2/Scene/Object/ObjectManager.cpp) | yes |
| [Scene/Object/PlayerManager.cpp](../Code/BF2/Scene/Object/PlayerManager.cpp) | yes |
| [Scene/Object/ToolObject/ObjectTemplateAdm.cpp](../Code/BF2/Scene/Object/ToolObject/ObjectTemplateAdm.cpp) | yes |
| [Scene/Object/WorldObjTemplPortal/PortalManager.cpp](../Code/BF2/Scene/Object/WorldObjTemplPortal/PortalManager.cpp) | yes |

### Additional active helper/type users

43 files. "Diff" means a source hunk relative to `9921a15d`, including comments.

| Source | Diff |
| --- | --- |
| [External/BFMeme/ButtonEvents.cpp](../Code/BF2/External/BFMeme/ButtonEvents.cpp) | yes |
| [External/BFMeme/CenterAlignedStyle.cpp](../Code/BF2/External/BFMeme/CenterAlignedStyle.cpp) | yes |
| [External/BFMeme/DisableNode.cpp](../Code/BF2/External/BFMeme/DisableNode.cpp) | yes |
| [External/BFMeme/EditNode.cpp](../Code/BF2/External/BFMeme/EditNode.cpp) | yes |
| [External/BFMeme/MultiplyColorEffect.cpp](../Code/BF2/External/BFMeme/MultiplyColorEffect.cpp) | yes |
| [External/BFMeme/OperatorData.cpp](../Code/BF2/External/BFMeme/OperatorData.cpp) | yes |
| [External/BFMeme/RightAlignedStyle.cpp](../Code/BF2/External/BFMeme/RightAlignedStyle.cpp) | yes |
| [External/BFMeme/RotateAroundCoordinateEffect.cpp](../Code/BF2/External/BFMeme/RotateAroundCoordinateEffect.cpp) | yes |
| [External/BFMeme/RotateEffect.cpp](../Code/BF2/External/BFMeme/RotateEffect.cpp) | yes |
| [External/BFMeme/SinMoveEffect.cpp](../Code/BF2/External/BFMeme/SinMoveEffect.cpp) | yes |
| [External/BFMeme/SizedStyles.cpp](../Code/BF2/External/BFMeme/SizedStyles.cpp) | yes |
| [External/BFMeme/StateEffectNodes.cpp](../Code/BF2/External/BFMeme/StateEffectNodes.cpp) | yes |
| [External/BFMeme/Style.cpp](../Code/BF2/External/BFMeme/Style.cpp) | yes |
| [External/BFMeme/TimedActionNodes.cpp](../Code/BF2/External/BFMeme/TimedActionNodes.cpp) | yes |
| [External/BFMeme/TranslateNode.cpp](../Code/BF2/External/BFMeme/TranslateNode.cpp) | yes |
| [External/BFMeme/VariableActions.cpp](../Code/BF2/External/BFMeme/VariableActions.cpp) | yes |
| [External/BFMeme/VertexColorEffect.cpp](../Code/BF2/External/BFMeme/VertexColorEffect.cpp) | yes |
| [External/BFMeme/ZoomNode.cpp](../Code/BF2/External/BFMeme/ZoomNode.cpp) | yes |
| [External/gameswf/SwiffPlayer/SwiffNativesRecovered.inl](../Code/BF2/External/gameswf/SwiffPlayer/SwiffNativesRecovered.inl) | no |
| [External/gameswf/gameswf_action.cpp](../Code/BF2/External/gameswf/gameswf_action.cpp) | yes |
| [External/gameswf/gameswf_fontlib.cpp](../Code/BF2/External/gameswf/gameswf_fontlib.cpp) | yes |
| [External/gameswf/gameswf_impl.cpp](../Code/BF2/External/gameswf/gameswf_impl.cpp) | yes |
| [External/gameswf/gameswf_impl.h](../Code/BF2/External/gameswf/gameswf_impl.h) | no |
| [External/gameswf/gameswf_morph2.cpp](../Code/BF2/External/gameswf/gameswf_morph2.cpp) | yes |
| [External/gameswf/gameswf_shape.cpp](../Code/BF2/External/gameswf/gameswf_shape.cpp) | yes |
| [External/gameswf/gameswf_shape.h](../Code/BF2/External/gameswf/gameswf_shape.h) | no |
| [External/gameswf/gameswf_string.cpp](../Code/BF2/External/gameswf/gameswf_string.cpp) | yes |
| [External/gameswf/gameswf_tesselate.cpp](../Code/BF2/External/gameswf/gameswf_tesselate.cpp) | yes |
| [External/gameswf/gameswf_timers.cpp](../Code/BF2/External/gameswf/gameswf_timers.cpp) | yes |
| [External/gameswf/gameswf_types.cpp](../Code/BF2/External/gameswf/gameswf_types.cpp) | yes |
| [Game/Objects/Fx/ParticleTemplate.cpp](../Code/BF2/Game/Objects/Fx/ParticleTemplate.cpp) | yes |
| [Game/Objects/Game/UAVVehicleMath.h](../Code/BF2/Game/Objects/Game/UAVVehicleMath.h) | no |
| [Game/Objects/GameLogicComp/ArmorGLComp.cpp](../Code/BF2/Game/Objects/GameLogicComp/ArmorGLComp.cpp) | yes |
| [Game/Objects/Projectiles/DetonationComponents/DefaultDetonationComp.cpp](../Code/BF2/Game/Objects/Projectiles/DetonationComponents/DefaultDetonationComp.cpp) | yes |
| [Menu/Bf2MenuMapNodeHelpers.cpp](../Code/BF2/Menu/Bf2MenuMapNodeHelpers.cpp) | yes |
| [Menu/BfAddSubEffectNode.cpp](../Code/BF2/Menu/BfAddSubEffectNode.cpp) | yes |
| [Menu/BfButtonNode.cpp](../Code/BF2/Menu/BfButtonNode.cpp) | yes |
| [Menu/BfEditNodeInt.cpp](../Code/BF2/Menu/BfEditNodeInt.cpp) | yes |
| [Menu/BfLocaleData.cpp](../Code/BF2/Menu/BfLocaleData.cpp) | yes |
| [Menu/BfRectangle.cpp](../Code/BF2/Menu/BfRectangle.cpp) | yes |
| [Menu/BfSliderNode.cpp](../Code/BF2/Menu/BfSliderNode.cpp) | yes |
| [Menu/LoadGameLogic.cpp](../Code/BF2/Menu/LoadGameLogic.cpp) | yes |
| [Menu/LocaleStringData.cpp](../Code/BF2/Menu/LocaleStringData.cpp) | yes |

### Include owners for the build log

Quoted-include owners are listed conservatively, including conditional includes. Check the applicable Windows image manifest; an include path alone does not establish active code.

| Included source | Owning translation units |
| --- | --- |
| [External/gameswf/SwiffPlayer/SwiffNativesRecovered.inl](../Code/BF2/External/gameswf/SwiffPlayer/SwiffNativesRecovered.inl) | [External/gameswf/SwiffPlayer/SwiffPlayer.cpp](../Code/BF2/External/gameswf/SwiffPlayer/SwiffPlayer.cpp) |
| [External/gameswf/gameswf_impl.h](../Code/BF2/External/gameswf/gameswf_impl.h) | [External/gameswf/SwiffPlayer/SwiffPlayer.cpp](../Code/BF2/External/gameswf/SwiffPlayer/SwiffPlayer.cpp), [External/gameswf/gameswf_action.cpp](../Code/BF2/External/gameswf/gameswf_action.cpp), [External/gameswf/gameswf_button.cpp](../Code/BF2/External/gameswf/gameswf_button.cpp), [External/gameswf/gameswf_dlist.cpp](../Code/BF2/External/gameswf/gameswf_dlist.cpp), [External/gameswf/gameswf_font.cpp](../Code/BF2/External/gameswf/gameswf_font.cpp), [External/gameswf/gameswf_fontlib.cpp](../Code/BF2/External/gameswf/gameswf_fontlib.cpp), [External/gameswf/gameswf_impl.cpp](../Code/BF2/External/gameswf/gameswf_impl.cpp), [External/gameswf/gameswf_morph2.cpp](../Code/BF2/External/gameswf/gameswf_morph2.cpp), [External/gameswf/gameswf_shape.cpp](../Code/BF2/External/gameswf/gameswf_shape.cpp), [External/gameswf/gameswf_sound.cpp](../Code/BF2/External/gameswf/gameswf_sound.cpp), [External/gameswf/gameswf_styles.cpp](../Code/BF2/External/gameswf/gameswf_styles.cpp), [External/gameswf/gameswf_text.cpp](../Code/BF2/External/gameswf/gameswf_text.cpp), [External/gameswf/gameswf_timers.cpp](../Code/BF2/External/gameswf/gameswf_timers.cpp) |
| [External/gameswf/gameswf_shape.h](../Code/BF2/External/gameswf/gameswf_shape.h) | [External/gameswf/gameswf_font.cpp](../Code/BF2/External/gameswf/gameswf_font.cpp), [External/gameswf/gameswf_fontlib.cpp](../Code/BF2/External/gameswf/gameswf_fontlib.cpp), [External/gameswf/gameswf_impl.cpp](../Code/BF2/External/gameswf/gameswf_impl.cpp), [External/gameswf/gameswf_morph2.cpp](../Code/BF2/External/gameswf/gameswf_morph2.cpp), [External/gameswf/gameswf_shape.cpp](../Code/BF2/External/gameswf/gameswf_shape.cpp), [External/gameswf/gameswf_text.cpp](../Code/BF2/External/gameswf/gameswf_text.cpp) |
| [Game/Objects/Game/UAVVehicleMath.h](../Code/BF2/Game/Objects/Game/UAVVehicleMath.h) | [Game/Objects/Game/UAVVehicleManager.cpp](../Code/BF2/Game/Objects/Game/UAVVehicleManager.cpp) |
| [Geom/NametagManagerUpdate.inl](../Code/BF2/Geom/NametagManagerUpdate.inl) | [Geom/NametagManager.cpp](../Code/BF2/Geom/NametagManager.cpp) |
| [Geom/ParticleSystem/ParticleInstanceType0Emission.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType0Emission.inl) | [Geom/ParticleSystem/ParticleSystemManager.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp) |
| [Geom/ParticleSystem/ParticleInstanceType0Update.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType0Update.inl) | [Geom/ParticleSystem/ParticleSystemManager.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp) |
| [Geom/ParticleSystem/ParticleInstanceType1.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType1.inl) | [Geom/ParticleSystem/ParticleSystemManager.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp) |
| [Geom/ParticleSystem/ParticleInstanceType1Emission.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType1Emission.inl) | [Geom/ParticleSystem/ParticleSystemManager.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp) |
| [Geom/ParticleSystem/ParticleInstanceType1Update.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType1Update.inl) | [Geom/ParticleSystem/ParticleSystemManager.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp) |
| [Geom/ParticleSystem/ParticleInstanceType2.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType2.inl) | [Geom/ParticleSystem/ParticleSystemManager.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp) |
| [Geom/ParticleSystem/ParticleInstanceType2Emission.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType2Emission.inl) | [Geom/ParticleSystem/ParticleSystemManager.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp) |
| [Geom/ParticleSystem/ParticleInstanceType2Update.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType2Update.inl) | [Geom/ParticleSystem/ParticleSystemManager.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp) |
| [Geom/ParticleSystem/ParticleInstanceType3Emission.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType3Emission.inl) | [Geom/ParticleSystem/ParticleSystemManager.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp) |
| [Geom/ParticleSystem/ParticleInstanceType3Update.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType3Update.inl) | [Geom/ParticleSystem/ParticleSystemManager.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp) |
| [Geom/ParticleSystem/ParticleInstanceType4Emission.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType4Emission.inl) | [Geom/ParticleSystem/ParticleSystemManager.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp) |
| [Geom/ParticleSystem/ParticleInstanceType4Update.inl](../Code/BF2/Geom/ParticleSystem/ParticleInstanceType4Update.inl) | [Geom/ParticleSystem/ParticleSystemManager.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp) |
| [Geom/ParticleSystem/ParticleManagerRuntime.inl](../Code/BF2/Geom/ParticleSystem/ParticleManagerRuntime.inl) | [Geom/ParticleSystem/ParticleSystemManager.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp) |
| [Geom/ParticleSystem/ParticleRendererActive.inl](../Code/BF2/Geom/ParticleSystem/ParticleRendererActive.inl) | [Geom/ParticleSystem/ParticleSystemManager.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp) |
| [Geom/ParticleSystem/ParticleRendererConstruction.inl](../Code/BF2/Geom/ParticleSystem/ParticleRendererConstruction.inl) | [Geom/ParticleSystem/ParticleSystemManager.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp) |
| [Geom/ParticleSystem/ParticleRendererDraw.inl](../Code/BF2/Geom/ParticleSystem/ParticleRendererDraw.inl) | [Geom/ParticleSystem/ParticleSystemManager.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp) |
| [Geom/ParticleSystem/ParticleRendererMesh.inl](../Code/BF2/Geom/ParticleSystem/ParticleRendererMesh.inl) | [Geom/ParticleSystem/ParticleSystemManager.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp) |
| [Geom/ParticleSystem/ParticleRendererNsa.inl](../Code/BF2/Geom/ParticleSystem/ParticleRendererNsa.inl) | [Geom/ParticleSystem/ParticleSystemManager.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp) |
| [Geom/RoadEditableTessellate.inl](../Code/BF2/Geom/RoadEditableTessellate.inl) | [Geom/RoadEditable.cpp](../Code/BF2/Geom/RoadEditable.cpp) |
| [Geom/TerrainArithmetic.h](../Code/BF2/Geom/TerrainArithmetic.h) | [Geom/QuadPatch.cpp](../Code/BF2/Geom/QuadPatch.cpp), [Geom/RoadCompiledRenderer.cpp](../Code/BF2/Geom/RoadCompiledRenderer.cpp), [Geom/TerrainDraw.cpp](../Code/BF2/Geom/TerrainDraw.cpp) |
| [GeomMisc/DebugMeshCommon.h](../Code/BF2/GeomMisc/DebugMeshCommon.h) | [GeomMisc/DebugCylinderMesh.cpp](../Code/BF2/GeomMisc/DebugCylinderMesh.cpp), [GeomMisc/DebugPlaneMesh.cpp](../Code/BF2/GeomMisc/DebugPlaneMesh.cpp), [GeomMisc/DebugPolygonMesh.cpp](../Code/BF2/GeomMisc/DebugPolygonMesh.cpp), [GeomMisc/DebugSphereMesh.cpp](../Code/BF2/GeomMisc/DebugSphereMesh.cpp), [GeomMisc/DebugTorusMesh.cpp](../Code/BF2/GeomMisc/DebugTorusMesh.cpp), [GeomMisc/DebugXMesh.cpp](../Code/BF2/GeomMisc/DebugXMesh.cpp), [RendDX9/RenderQueues.cpp](../Code/BF2/RendDX9/RenderQueues.cpp) |
| [Math/PortableX87.h](../Code/BF2/Math/PortableX87.h) | [External/BFMeme/AlphaFadeEffect.cpp](../Code/BF2/External/BFMeme/AlphaFadeEffect.cpp), [External/BFMeme/CullNode.cpp](../Code/BF2/External/BFMeme/CullNode.cpp), [External/BFMeme/Data.cpp](../Code/BF2/External/BFMeme/Data.cpp), [External/BFMeme/DisableNode.cpp](../Code/BF2/External/BFMeme/DisableNode.cpp), [External/BFMeme/MovePointer.cpp](../Code/BF2/External/BFMeme/MovePointer.cpp), [External/BFMeme/Quad.cpp](../Code/BF2/External/BFMeme/Quad.cpp), [External/BFMeme/SetVariableSineAction.cpp](../Code/BF2/External/BFMeme/SetVariableSineAction.cpp), [External/BFMeme/SetVariableSoftAction.cpp](../Code/BF2/External/BFMeme/SetVariableSoftAction.cpp), [External/BFMeme/StateEffectNodes.cpp](../Code/BF2/External/BFMeme/StateEffectNodes.cpp), [External/BFMeme/TransformNode.cpp](../Code/BF2/External/BFMeme/TransformNode.cpp), [External/BFMeme/TranslateNode.cpp](../Code/BF2/External/BFMeme/TranslateNode.cpp), [Game/Objects/Base/Camera.cpp](../Code/BF2/Game/Objects/Base/Camera.cpp), [Game/Objects/Base/SimpleObject.cpp](../Code/BF2/Game/Objects/Base/SimpleObject.cpp), [Game/Objects/Game/LadderContainer.cpp](../Code/BF2/Game/Objects/Game/LadderContainer.cpp), [Geom/BundledMesh.cpp](../Code/BF2/Geom/BundledMesh.cpp), [Geom/BundledMeshDraw.cpp](../Code/BF2/Geom/BundledMeshDraw.cpp), [Geom/BundledMeshTemplate.cpp](../Code/BF2/Geom/BundledMeshTemplate.cpp), [Geom/DecalSystem/DecalObject.cpp](../Code/BF2/Geom/DecalSystem/DecalObject.cpp), [Geom/LightmapGeneration/LightmapGeneration.cpp](../Code/BF2/Geom/LightmapGeneration/LightmapGeneration.cpp), [Geom/LightningManager.cpp](../Code/BF2/Geom/LightningManager.cpp), [Geom/MeshTemplate.cpp](../Code/BF2/Geom/MeshTemplate.cpp), [Geom/NametagManager.cpp](../Code/BF2/Geom/NametagManager.cpp), [Geom/ObjectDrawer.cpp](../Code/BF2/Geom/ObjectDrawer.cpp), [Geom/Overgrowth/OverGrowthCellRender.cpp](../Code/BF2/Geom/Overgrowth/OverGrowthCellRender.cpp), [Geom/Overgrowth/OverGrowthCells.cpp](../Code/BF2/Geom/Overgrowth/OverGrowthCells.cpp), [Geom/Overgrowth/OverGrowthRender.cpp](../Code/BF2/Geom/Overgrowth/OverGrowthRender.cpp), [Geom/ParticleSystem/ParticleSystemManager.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp), [Geom/QuadPatch.cpp](../Code/BF2/Geom/QuadPatch.cpp), [Geom/Rain/RainManager.cpp](../Code/BF2/Geom/Rain/RainManager.cpp), [Geom/RoadCompiled.cpp](../Code/BF2/Geom/RoadCompiled.cpp), [Geom/RoadCompiledTemplate.cpp](../Code/BF2/Geom/RoadCompiledTemplate.cpp), [Geom/RoadEditable.cpp](../Code/BF2/Geom/RoadEditable.cpp), [Geom/SkinnedMesh.cpp](../Code/BF2/Geom/SkinnedMesh.cpp), [Geom/SkyDome.cpp](../Code/BF2/Geom/SkyDome.cpp), [Geom/StaticMesh.cpp](../Code/BF2/Geom/StaticMesh.cpp), [Geom/StaticMeshLightmapGeneration.cpp](../Code/BF2/Geom/StaticMeshLightmapGeneration.cpp), [Geom/StaticMeshMaterial.cpp](../Code/BF2/Geom/StaticMeshMaterial.cpp), [Geom/StaticMeshTemplate.cpp](../Code/BF2/Geom/StaticMeshTemplate.cpp), [Geom/SurroundingPatch.cpp](../Code/BF2/Geom/SurroundingPatch.cpp), [Geom/SurroundingPatchEditable.cpp](../Code/BF2/Geom/SurroundingPatchEditable.cpp), [Geom/TerrainDraw.cpp](../Code/BF2/Geom/TerrainDraw.cpp), [Geom/TerrainEditable.cpp](../Code/BF2/Geom/TerrainEditable.cpp), [Geom/UndergrowthSystem.cpp](../Code/BF2/Geom/UndergrowthSystem.cpp), [Geom/UndergrowthSystemRender.cpp](../Code/BF2/Geom/UndergrowthSystemRender.cpp), [Geom/XpLightManager.cpp](../Code/BF2/Geom/XpLightManager.cpp), [GeomMisc/DebugBoxMesh.cpp](../Code/BF2/GeomMisc/DebugBoxMesh.cpp), [GeomMisc/DebugCircleDrawer.cpp](../Code/BF2/GeomMisc/DebugCircleDrawer.cpp), [GeomMisc/DebugLineDrawer.cpp](../Code/BF2/GeomMisc/DebugLineDrawer.cpp), [GeomMisc/DebugPlaneMesh.cpp](../Code/BF2/GeomMisc/DebugPlaneMesh.cpp), [GeomMisc/DebugRenderer.cpp](../Code/BF2/GeomMisc/DebugRenderer.cpp), [GeomMisc/DebugSphereMesh.cpp](../Code/BF2/GeomMisc/DebugSphereMesh.cpp), [GeomMisc/EditorSpline.cpp](../Code/BF2/GeomMisc/EditorSpline.cpp), [GeomMisc/MenuRend/MemeTexture.cpp](../Code/BF2/GeomMisc/MenuRend/MemeTexture.cpp), [Math/Frustum.cpp](../Code/BF2/Math/Frustum.cpp), [Math/Mat4.cpp](../Code/BF2/Math/Mat4.cpp), [Math/Mat4Inverse.cpp](../Code/BF2/Math/Mat4Inverse.cpp), [Math/Quat.cpp](../Code/BF2/Math/Quat.cpp), [Menu/BF2HudManager.cpp](../Code/BF2/Menu/BF2HudManager.cpp), [Menu/BF2HudManagerAbilities.cpp](../Code/BF2/Menu/BF2HudManagerAbilities.cpp), [Menu/BF2HudManagerChatInput.cpp](../Code/BF2/Menu/BF2HudManagerChatInput.cpp), [Menu/BF2HudManagerInput.cpp](../Code/BF2/Menu/BF2HudManagerInput.cpp), [Menu/BF2HudManagerPointer.cpp](../Code/BF2/Menu/BF2HudManagerPointer.cpp), [Menu/BF2HudManagerProjection.cpp](../Code/BF2/Menu/BF2HudManagerProjection.cpp), [Menu/BF2HudManagerSpottedTarget.cpp](../Code/BF2/Menu/BF2HudManagerSpottedTarget.cpp), [Menu/BF2HudManagerUpdate.cpp](../Code/BF2/Menu/BF2HudManagerUpdate.cpp), [Menu/Bf2CullNode.cpp](../Code/BF2/Menu/Bf2CullNode.cpp), [Menu/Bf2TransformNode.cpp](../Code/BF2/Menu/Bf2TransformNode.cpp), [Menu/BfListBoxData.cpp](../Code/BF2/Menu/BfListBoxData.cpp), [Menu/BfNewListBoxNode.cpp](../Code/BF2/Menu/BfNewListBoxNode.cpp), [Menu/BfSliderNode.cpp](../Code/BF2/Menu/BfSliderNode.cpp), [Menu/BfTransformNode.cpp](../Code/BF2/Menu/BfTransformNode.cpp), [Menu/HudAmmo.cpp](../Code/BF2/Menu/HudAmmo.cpp), [Menu/HudCommander.cpp](../Code/BF2/Menu/HudCommander.cpp), [Menu/HudConsoleBindings.cpp](../Code/BF2/Menu/HudConsoleBindings.cpp), [Menu/HudQuestionManager.cpp](../Code/BF2/Menu/HudQuestionManager.cpp), [Menu/HudVehicleInformation.cpp](../Code/BF2/Menu/HudVehicleInformation.cpp), [RendDX9/BF2Render.cpp](../Code/BF2/RendDX9/BF2Render.cpp), [RendDX9/PostProductionFrameWork.cpp](../Code/BF2/RendDX9/PostProductionFrameWork.cpp), [RendMisc/RenderView.cpp](../Code/BF2/RendMisc/RenderView.cpp) |
| [RendDX9/RendDX9Math.h](../Code/BF2/RendDX9/RendDX9Math.h) | [Geom/BundledMesh.cpp](../Code/BF2/Geom/BundledMesh.cpp), [Geom/BundledMeshDraw.cpp](../Code/BF2/Geom/BundledMeshDraw.cpp), [Geom/BundledMeshTemplate.cpp](../Code/BF2/Geom/BundledMeshTemplate.cpp), [Geom/DecalSystem/DecalObject.cpp](../Code/BF2/Geom/DecalSystem/DecalObject.cpp), [Geom/LightmapGeneration/LightmapGeneration.cpp](../Code/BF2/Geom/LightmapGeneration/LightmapGeneration.cpp), [Geom/LightningManager.cpp](../Code/BF2/Geom/LightningManager.cpp), [Geom/MeshTemplate.cpp](../Code/BF2/Geom/MeshTemplate.cpp), [Geom/NametagManager.cpp](../Code/BF2/Geom/NametagManager.cpp), [Geom/ObjectDrawer.cpp](../Code/BF2/Geom/ObjectDrawer.cpp), [Geom/Overgrowth/OverGrowthCellRender.cpp](../Code/BF2/Geom/Overgrowth/OverGrowthCellRender.cpp), [Geom/Overgrowth/OverGrowthCells.cpp](../Code/BF2/Geom/Overgrowth/OverGrowthCells.cpp), [Geom/Overgrowth/OverGrowthRender.cpp](../Code/BF2/Geom/Overgrowth/OverGrowthRender.cpp), [Geom/ParticleSystem/ParticleSystemManager.cpp](../Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp), [Geom/QuadPatch.cpp](../Code/BF2/Geom/QuadPatch.cpp), [Geom/Rain/RainManager.cpp](../Code/BF2/Geom/Rain/RainManager.cpp), [Geom/RoadCompiled.cpp](../Code/BF2/Geom/RoadCompiled.cpp), [Geom/RoadCompiledTemplate.cpp](../Code/BF2/Geom/RoadCompiledTemplate.cpp), [Geom/RoadEditable.cpp](../Code/BF2/Geom/RoadEditable.cpp), [Geom/SkinnedMesh.cpp](../Code/BF2/Geom/SkinnedMesh.cpp), [Geom/SkyDome.cpp](../Code/BF2/Geom/SkyDome.cpp), [Geom/StaticMesh.cpp](../Code/BF2/Geom/StaticMesh.cpp), [Geom/StaticMeshLightmapGeneration.cpp](../Code/BF2/Geom/StaticMeshLightmapGeneration.cpp), [Geom/StaticMeshMaterial.cpp](../Code/BF2/Geom/StaticMeshMaterial.cpp), [Geom/StaticMeshTemplate.cpp](../Code/BF2/Geom/StaticMeshTemplate.cpp), [Geom/SurroundingPatch.cpp](../Code/BF2/Geom/SurroundingPatch.cpp), [Geom/SurroundingPatchEditable.cpp](../Code/BF2/Geom/SurroundingPatchEditable.cpp), [Geom/TerrainDraw.cpp](../Code/BF2/Geom/TerrainDraw.cpp), [Geom/TerrainEditable.cpp](../Code/BF2/Geom/TerrainEditable.cpp), [Geom/UndergrowthSystemRender.cpp](../Code/BF2/Geom/UndergrowthSystemRender.cpp), [Geom/XpLightManager.cpp](../Code/BF2/Geom/XpLightManager.cpp), [GeomMisc/DebugBoxMesh.cpp](../Code/BF2/GeomMisc/DebugBoxMesh.cpp), [GeomMisc/DebugCircleDrawer.cpp](../Code/BF2/GeomMisc/DebugCircleDrawer.cpp), [GeomMisc/DebugLineDrawer.cpp](../Code/BF2/GeomMisc/DebugLineDrawer.cpp), [GeomMisc/DebugPlaneMesh.cpp](../Code/BF2/GeomMisc/DebugPlaneMesh.cpp), [GeomMisc/DebugRenderer.cpp](../Code/BF2/GeomMisc/DebugRenderer.cpp), [GeomMisc/DebugSphereMesh.cpp](../Code/BF2/GeomMisc/DebugSphereMesh.cpp), [GeomMisc/EditorSpline.cpp](../Code/BF2/GeomMisc/EditorSpline.cpp), [RendDX9/BF2Render.cpp](../Code/BF2/RendDX9/BF2Render.cpp), [RendMisc/RenderView.cpp](../Code/BF2/RendMisc/RenderView.cpp) |

<!-- END GENERATED NUMERIC CATALOG -->
