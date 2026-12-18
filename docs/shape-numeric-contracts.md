# Object arithmetic and snapshot contracts

These contracts use the Battlefield 2 1.50 Linux ia-32 dedicated server and the
1.50 Windows client and dedicated executables. Native dedicated arithmetic uses
`bf2x87` extended intermediates. Clients retain the client numeric policy described
in [Building](building.md); differences in instruction sequence select the ELF body
with `DEDICATED && !defined(_MSC_VER)`.

| Method | Linux ia-32 | BF2.exe | Bf2_w32ded.exe | Contract |
| --- | --- | --- | --- | --- |
| `DestroyableObjectNetworkable::init` | `0x08232540` | `0x006348F0` | `0x005E6910` | Integer hit-point snapshots in every image. ELF narrows `ceil` to float before truncating to int32; PE truncates directly. These sequences give identical results for every input; only their text differs. |
| `AreaObject::addAbsolutePoint` | `0x0816B0C0` | `0x005FFE10` | `0x0059C2A0` | ELF subtracts each position component from positive zero. PE negates X and Z without evaluating Y. ELF also adds positive zero to the arrow's updated Y; PE copies Y. FLDS quiets signaling NaNs, including the copied arrow Y. |
| `ArmorGLComp::addColObject` | `0x0821BC20` | `0x00685980` | `0x0062F750` | Subtract each live entry from one, keep the running result live until the float store, clamp negative remainders to zero, retain unordered remainders, advance head on tail overlap. |
| `AmmoComp::getTotalReloadTimeLeftInPercent` | `0x08257C80` | `0x00622200` | `0x005C1690` | ELF stores the unsigned wrapped numerator as float before division. Both PE images read the tick first, form reload - tick + start modulo 32 bits, and convert it unsigned using signed FILD plus a conditional 2^32 bias, retaining the numerator live. Minimum and reload are converted independently in that order with the same bias. The auto-reload byte is read after these loads, before FADDP/FDIVRP and the quotient's float store. Manual mode then dispatches virtually; automatic mode reads the tick again, recomputes end, and returns the stored quotient for unsigned end >= tick, positive zero otherwise. |
| `GrapplingHookRope::applyForces` | `0x081786A0` | `0x005D5640` | `0x00575460` | Only force Y is updated for particles whose event flag is clear. X and Z are untouched, including signed zeros and signaling-NaN payloads. |

The ring's ELF `FUCOMI` / `FCMOVBE` at `0x0821BC54..58` preserves unordered
remainders. Both PE bodies preserve them too, using `FCOM`, status bits and a parity
branch. PE comparison raises invalid for a quiet NaN; ELF's quiet comparison does
not. The native dedicated comparison checks for NaN before ordering; the other
images use the numeric adapter's signaling comparison. The client fixture also
checks the signaling comparison against BF2.exe's instruction sequence.

## Destroyable hit-point records

The record is six dwords, with an `int` hit-point field at offset `+0x08`.
The native record keeps this stride; it contains no pointers or STL objects.

- Initialization calls `ceil`, stores to binary32 at `0x082325BF`, uses `CVTTSS2SI`
  at `0x082325C7`, and writes the integer at `0x082325CB`.
- `updateStateMask` stores truncated armor hit points at `0x0823262A..2E` and
  compares integer dwords at `0x0823263E..45`.
- `getNetUpdate` truncates maximum wreck hit points separately and adds the
  integer snapshot at `0x08232905..13`. It never interprets the snapshot as float.
- `setNetUpdate` copies the dword during rotation at `0x08232CBA..BE`, writes
  the decoded integer at `0x082330A1`, and converts the signed integer to float
  for the armor setter at `0x08232DD9`.
- Baseline cursor rotation in `updateStateMask` is `0x082325EC..FE`;
  `NetworkableBase::makeRoomForNextUpdate` is `0x080F8D50..E9`.

Retail initialization skips `+0x08` in all four slots, then primes slot zero only
when armor exists. Sender rotation writes the next slot before comparing it to
the preceding snapshot. Receiver rotation copies the preceding initialized
snapshot before applying the packet. Slots 1 through 3 must not be read before
these writes. A destroyable requires armor to serialize or apply an update; the
existing missing-armor diagnostics remain. No fabricated hit-point initialization
is added to the other slots.

The Windows initializer likewise writes an integer, using `FISTP` at client
`0x0063499F` and dedicated `0x005E69BF`. Its state-mask writers use `FISTP` and
integer comparisons at client `0x0063466E..8E` and dedicated `0x005E668E..AE`.
The client vtable at `0x008C6F08` and dedicated vtable at `0x007AE770` identify
the initializers at slot `+0x14`, state-mask writers at `+0x28`, packet writers
at `+0x2C` and packet readers at `+0x30`.
The typed field and its consumers are shared. The initializer's two narrowing
sequences give identical results for every input: the ceil of a finite binary32
value is representable in binary32, and out-of-int32 values, NaNs and infinities
produce `0x80000000` on both paths. The arms differ in text only.

`GrapplingHookRope::m_gravity` retains the ELF symbol's original class scope and
name. Its initializer writes `{0, 0xBCF5C28F, 0}` at `0x0817F616..21` to
`0x08AAD030..38`.

## Content-free validation

`bf2_shape_numeric_check` links the dedicated production objects.
`bf2_shape_numeric_client_check` recompiles the five production translation units
with `DEDICATED=0`; remaining dependencies come from dedicated objects and do not
establish a complete client image. Those five units are also compiled with the
check's own options (`-frounding-math`, `-fno-access-control`) and without the
Linux client's platform definitions, so the target tests the client selectors of
these functions, not the client's compiler settings. Expected arithmetic is transcribed into inline
x87 instructions, with the original addresses beside each oracle. The client
oracles use BF2.exe's FCHS and copied arrow Y, signaling ring comparison, and live
unsigned reload numerator. Dedicated oracles use extended precision control;
client oracles use 24-bit precision control. Both targets gate their exit status
on round-to-nearest in both the x87 control word and MXCSR. Matched down, up and
toward-zero modes print diagnostic counts only; mixed modes are never run.
The original environment is restored afterward.

The check observes baseline integer bits and rotation, wire encoding and decoding,
area points and arrows, every ring object/value slot and both cursors, reload tick
reads and manual virtual dispatch, and pinned/free rope particle fields. Inputs
include fractional binary32 values, unsigned tick wrap, large unsigned denominators,
both zeros, infinities, quiet and signaling NaNs, distinct point X/Z components,
and exact ring cancellation. A subtraction of one from one produces positive zero
in nearest mode and negative zero in downward mode; the ring retains each sign.
A zero reload denominator exercises NaN/infinite quotients even when manual
dispatch later replaces the result. Synthetic collaborators comprise the class
factory's culler creation, arrow-template lookup and object creation, the overridden
area `getAbsolutePosition`, the arrow's `init` and `setAbsolutePosition`, the armor
`setHitPoints`, `WorldPref::getTickCount`, and the overridden
`getReloadTimeLeftInPercent`.
The client fixture wraps the unrelated effect path's `isDedicated` dependency with
an aborting guard, which must remain unreached. The five methods under test are
production bodies.

The executable accepts `baseline`, `area`, `ring`, `reload` or `rope` to select one
group. With no argument it runs all five. These checks do not start a server, load
content, test a client connection, or establish gameplay or production teardown.
