# Dedicated helper contracts

The symbolized Battlefield 2 1.50 Linux ia-32 server is the reference for these
helpers. Native builds use the current compiler's containers and pointer sizes;
the original offsets in declarations describe the 32-bit image.

## Animation and arithmetic

`AnimationManager::getAnimations` (`0x08333ED0`),
`BundleManager::getBundles` (`0x0833C0F0`) and
`TriggerManager::getTriggers` (`0x08356120`) append map keys to a **by-value**
vector. They do not return that vector or modify the caller's vector.
`Bundle::readBinary` and `writeBinary` (`0x0833A9F0`, `0x0833AA00`) perform no I/O.

`smoothSet` (`0x08337400`) adds or subtracts the supplied step and clamps an
ordered overshoot. Negative steps can move away from the target. An unordered
target leaves the value unchanged. `implicitEulerSpring` (`0x081DC160`) writes
velocity before position and retains the original coefficient expression.

`CombatAreaManager::calculateCircumferenceSqrs` (`0x08125AB0`) sums squared
lengths of consecutive polygon edges. An empty polygon returns -1; one vertex
returns zero. Closing the polygon requires a repeated first vertex.

`RotationalBundleTemplate::getPotentiallyMouseControlled` (`0x081ECE50`)
recognizes input bindings 1, 2, 4 and 5 on any axis. Its input setters
(`0x081EE000`, `0x081EE020`, `0x081EE040`) store the binding without validation.
`getRagDollBoneIndex` (`0x081B7340`) defaults to primary bone 6 and secondary -1;
indices 11 and 12 select the two-bone pair 15/31.

The unused sound helper `toMB` (ia-32 `0x083D6AA0`, AMD64 `0x0074EE70`) converts
unsigned bytes to float and multiplies by `2^-20`. The AMD64 scalar-single
instructions establish its float return width; the same image establishes the
polygon helper's float result at `0x004CA330`. These checks complement the
ia-32 x87 instructions, which alone do not distinguish float and double returns.

## Clocks and text

The world-map setters (`0x083D26B0`, `0x083D26D0`) retain the fractional float and
a truncating integer copy. The original initial dimensions are 4096 on both
axes. `WorldPref::advanceTime` (`0x083D2760`) rejects negative intervals without
changing either clock. Zero, negative zero and unordered intervals pass the
comparison. Accepted intervals replace `mFrameTime` and add to `mWorldTime`.
Tick-based clock operations continue to derive world time from the tick count.

`SimpleTokenizer::mid` (`0x082B5640`) retains `std::string::substr` clipping and
out-of-range behavior. `floatToString` (`0x083D02F0`) uses twelve decimal places
and its original shared 32-byte `tempBuffer`; it retains the original overflow
limit and lack of synchronization.

The Linux dedicated key helpers (`0x08149F30`, `0x08149FD0`) return empty
strings. `isStringCrypted` (`0x08149F60`) requires a case-sensitive `x9392`
prefix followed by at least one byte. Expansion identification (`0x0814A000`,
`0x0814A170`) recognizes only the bare, case-insensitive name `xpack`, returning
`Battlefield 2 Special Forces` and product ID 1256. Other names return an empty
string and -1. These bodies do not read a registry or a local key file and are
restricted to non-Windows dedicated builds.

## Interfaces and serialization

`GameSpyBackend::getName` returns `gs_qr2` (ELF `0x080BE5D0`, Windows dedicated
PE `0x00616420`). Its base table follows the original order: destructor slots,
`isInitialized() const`, `getName() const`, `shutdown`, `update`,
`getAuthenticator`. The ELF table is at `0x0888DDC8`; the PE table is at
`0x007EAED4` and has one destructor slot instead of two.

The shared `GameLogic` hooks at `0x080CCCB0`, `0x080CCD40`, `0x080CD350` and
`0x080CD360` retain their inert base behavior. `playEffect` uses the existing
interface's void return convention; the ELF also clears eax. The three-argument
template `spawnObject` overload (`0x080CCD50`) forwards to
`createObjectOnAllClients` with `true, 0, 0`. Derived four-argument spawning
overloads retain their existing declarations and dispatch.

The seven particle-template classes have binary hooks that return false without
accessing the stream (`0x08203E70/80`, `0x08205010/20`, `0x0820D500/10`,
`0x0820E280/90`, `0x08210750/60`, `0x08212730/40`, `0x082147E0/F0`). They must
override the generic object-template serializer, which accesses the stream.
The Linux dedicated `KitTemplate::makeScript` (`0x08185BE0`) aborts immediately;
this is the shipped body, not an unresolved implementation.

`EffectProperties::effectPropertiesForceUsed` (`0x081FDC50`) checks the six
explicit-use bytes. `makeScript` first checks ordinary property use and then
this helper. The sound selectors (`0x083D6AF0`, `0x083D6B20`) return borrowed
interfaces through the active template or facade, retaining their respective
null guards. The animation trigger selector (`0x088187D0`) repeats the manager
lookup after its initial null test.

`UDPSocket::getNonLocalInterfaceList` (`0x0847E520`) emits the original Error
diagnostic and leaves its vector unchanged. Emitted Error diagnostics terminate
through `Debug`. If the diagnostic is filtered, the method returns whether the
input vector already contained an entry. It does not enumerate interfaces or
create a socket.

`IgnorePredicator::predicate` (`0x0830D1A0`) checks the ignored root before its
optional soldier-template test and all-bits flag comparison. The caller supplies
the root, mask and soldier flag; no original constructor has been identified.
`PCOIgnorePredicator::predicate` (`0x0830D220`) then requires the PCO interface
and that the object itself be a root. Only the accessed fields and the original
four-slot interface are represented; no factory publishes these classes.

`dumpObjectHierarchy` (`0x08087D50`) only traverses descendants. `dumpFlags`
(`0x08087D90`) queries `IID_IResponsePhysics` as both component and interface ID
on each object before traversing its children. Neither prints text. The related
`printSpringStates`, `printStateMask` and `SWConnection::outputStats`
(`0x08087DF0`, `0x08098A20`, `0x0847C1E0`) likewise produce no output.

The Python debug `execute` hook (`0x0815F780`) returns
`tl: This was only a debug feature!` without executing the input. The exception
helpers (`0x0815FB40`, `0x0815FD20`) directly query and clear the Python C API's
pending exception.

## Evidence boundaries

The following declarations or bodies require additional evidence before they can
be exposed as recovered interfaces:

| ELF address | Boundary |
| --- | --- |
| `0x081FB9E0` | `EffectBundle::getWorkOnMaterials` returns the address of template member `+0x318`; no caller establishes pointer/reference or constness. |
| `0x0812CE10` | `CObjectTickManager::add` inserts a player pointer and a zero word; no other access identifies the second record field's type. |
| `0x080CCCE0` | `GameLogic::spawnMultipleObjects` returns a guarded local vector address, while the current interface and derived implementations declare void. Resolving that contract requires the full override family. |
| `0x080D9AA0` | `GameLogic::reportMapEntitlement` clears eax and has no observed callers to establish its return type or receiver convention. |
| `0x0849F840` | `InputHandler::mouse` clears eax; the class is absent and no caller establishes its receiver or result contract. |
| `0x081A3B90` | `findHelicopterMainEngineObject` queries the still-undeclared `IEngineTemplate` interface before calling its engine-type slot. |

None of these exact entry points has a current production caller. The original
base-vector method has a base-vtable entry, but the current concrete game-logic
classes override that slot. The helicopter search has only its own recursive
incoming call in the original image. Missing methods remain absent rather than
publishing guessed interfaces or successful substitutes.

## Content-free checks

`bf2_tail_sweep_check` exercises arithmetic, clock updates, substring bounds,
prefix recognition, particle serialization refusals, manager ownership, borrowed
interfaces, hierarchy predicates and the dedicated kit abort. Its objects and
service observers are test fixtures. It initializes only the Python C runtime for
the exception-helper checks; it does not initialize the engine, load game content,
bind server sockets or exercise gameplay. The neighbouring `bf2_fx_sound_check`,
`bf2_game_animation_helpers_check` and `bf2_server_utils_check` also run without
starting a game. Native compilation does not establish retail x86 layout parity
or Windows/macOS runtime behavior.
