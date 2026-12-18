# Sampled curves and class-registry lifetime

## Curve generation

`Core/OverTimeDistribution.cpp` follows the dedicated ia-32 ELF at `0x082013A0`
and BF2.exe at `0x00561F8A`. Generation starts at sample zero and interpolates
through successive authored keys, including both segment endpoints. Each iteration
reloads the endpoints after earlier sample stores. The authored mask is unchanged.

When the search reaches 102, it selects 101 and copies the current endpoint there
if 101 is unauthored, then interpolates the inclusive final segment. Reaching key
100 ends generation immediately, leaving sample 101 unchanged, even if authored.
An empty curve extends sample zero through 101. Nonfinite values retain the
original arithmetic, including zero times infinity at endpoints.

ELF `0x08201415..0x0820142C` keeps products, sum and division on the x87 stack,
narrowing only at the sample store. POSIX uses the existing `Platform/X87Compat.h`
numeric policy for those intermediates: binary32 for clients except MSVC x86, extended for
dedicated/AI and opt-in clients ([policy](macos-port.md#port-rules)). MSVC retains its
float expression, already binary32 on x64.

The engine-source users are:

| Owner or surface | Curves and behavior |
| --- | --- |
| `Game/Objects/EngineTemplate.cpp` | Torque (`m_distributionA`) and gear ratio (`m_distributionB`); constructor keys and `setGearRatios` regenerate after each key. `getTorque` and `getGearRatio` sample the arrays for `Engine` and `CarEngine`. |
| `Game/Objects/Fx/ParticleTemplate.cpp` | Alpha, size, gravity modifier and drag; typed setters/clearers regenerate size, gravity and drag, and serialization writes all four authored curves. `Particle.cpp` samples size, gravity and drag; alpha has no recovered sample reader. |
| `Game/Objects/TemplateLeaves.cpp`, `Fx/Emitter.cpp` | Emitter intensity; construction seeds one, setters/clearers regenerate, serialization writes authored keys, and the emitter samples the array. |
| `Game/Objects/Fx/ModuleWorldObjTemplFx.cpp` | Emitter intensity and the four particle console properties parse and copy distributions. |
| Stream operators in `Core/OverTimeDistribution.cpp` | Extraction resets to the curve default and regenerates after every key; insertion writes authored keys only. Generated tail samples do not become keys. |

The vehicle module's nearby tuning properties are scalar engine parameters; its
audio properties use `EngineSoundTemplate`. Sound volume/pitch envelopes use
`SoundEnvelopePoint` sequences through `ISoundTemplate`, not `OverTimeDistribution`.
`SimpleSoundTemplate` and `EffectBundleTemplate` do not own this curve class.
Particle systems and effect bundles can reference emitter/particle templates and
therefore observe their changed generated curves.

The previous implementation left an unauthored tail at its initialized value.
Restoring generation changes vehicle and effect behavior for curves whose last
authored key is below 100: `50/2` with default one holds two at samples 51 through
101. Native interpolation can also differ in its last bit because intermediates
follow the selected numeric arm.

For defaults authored by shipped constructors, the changed curves are:

| Curve | Previous sample 101 | Original sample 101 | Reason |
| --- | --- | --- | --- |
| Engine torque | 1 | 0.85 | Key 85 propagates to 101 before key 100 is added. |
| Engine gear ratio | 1 | 1.1 | Key 80 propagates to 101 before key 100 is added. |

The constructor sequence is attested at ELF `0x082A3FC0..0x082A40D9`.
Samples 0 through 100 retain the same interpolation segments, with possible
numeric rounding differences. The four particle defaults and emitter-intensity
default remain constant one with no keys. Sound-envelope and effect-bundle
defaults are unaffected by this method. This inventory concerns program-authored
defaults; installed game scripts and archives are not inspected.

## Registry destruction

`Core/ClassManager.cpp` follows ELF `0x083BA540` and BF2VoipServer.exe
`0x0040C090`. A nonempty server map first produces the original Error diagnostic
at `Core/ClassManager.cpp:32` with an empty expression. Debug filtering determines
whether it returns or aborts. The destructor does not release leaked servers.

If execution continues, the destructor repeatedly unregisters the last name in
the normal-singleton map (`0x083BA590..0x083BA5CD`), obtaining the last entry again
after each removal. `unregisterSingleton` (`0x083BC100`, release and clear at
`0x083BC1C7..0x083BC1DE`) releases nonnull objects whose flags contain bit 0 or 1,
clears their global slots, then erases the row. Other flags only erase the row.
Simple singleton pointers are borrowed; container destruction does not release
them. The existing class declaration and virtual ordering are preserved.

The production manager is heap-allocated by `BF2Engine` before module setup,
not a static object. On Windows and native clients, deleting `BF2` calls engine
shutdown, then deletes `BF2Engine`. Shutdown removes the game and world state,
then calls `shutdownEngine`, which deletes engine subobjects and invokes
`BF2EngineSetup::shutdownModules`. Modules close and unregister their servers;
`ClassManager::unregisterServer` unregisters their singleton rows first. Only
afterwards does `BF2Engine::~BF2Engine` stop any remaining watchdog, close the log,
and delete ClassManager. System is deleted last. No static-destruction callback
deletes the production ClassManager.

The editor's `EngineHost::shutdown` similarly tears down world state, calls
`shutdownEngine`, deletes the engine (and manager), then deletes System.
Module-owned singleton rows are already erased before manager destruction.
Separately managed settings, HUD, sound and diagnostic globals use borrowed flag 4
registrations and do not acquire a second release from this destructor. No normal
shutdown path leaves an owning row pointing at an already deleted object.

The Linux dedicated entry point, like original ELF `main` at `0x08052AB0`, returns
without deleting its heap-allocated `BF2`. Normal Linux process exit consequently
does not run this destructor. Explicit engine destruction and the other entry
points above do run it. The existing entry-point behavior is preserved.
The Windows `WM_QUIT` path and native client event-pump quit path call `exit(0)`
directly, bypassing engine destruction. Initialization failure also returns without
deleting `BF2`. Neither path gains automatic manager cleanup from a heap-object
destructor; process exit alone is not evidence that this body runs.

## Content-free checks

`bf2_fx_sound_check` exercises parsing, authored-key serialization, empty, single-key
and two-key curves, boundaries 100/101, nonfinite endpoints, negative zero, an x87
rounding golden value, engine defaults, and particle/emitter edits.
`bf2_class_manager_check` uses synthetic objects and real registry/debug bodies to
check flags 1/2/3 and 0/4, null entries, reverse name order, release-before-clear/erase,
and filtered/aborting leaked-server diagnostics. Its abort check uses a child process
with core dumps disabled. `bf2_ragdoll_debug_0_check` additionally compiles shared
headers and ClassManager in client configuration.

Build with the `linux-x64` preset and run the check executables from the build
directory. These checks load no content and do not establish production shutdown,
vehicle simulation, effects, sound, or gameplay.
