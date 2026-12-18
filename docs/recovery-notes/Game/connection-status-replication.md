# Connection status and replication

The reference dedicated image is the symbolized Linux ia-32 server, SHA-256
`375142257fd35ccef948701755ec133015251664eb8bdf8b5c1ef0b95379d675`.
Instruction addresses below refer to that image unless prefixed with `BF2.exe`.
The corrected Ghidra project's export and the original instructions agree at the
boundaries described here. Native STL storage uses the current compiler's layout.

## Packet-status latency accounting

`ClientConnection::handlePacketStatusNotification` starts at `0x08084CC0`.
After every 32 delivered-packet samples, a non-remote player's action queue size
is added to the accumulator and the sample count increases
(`0x08085075..0x080850D2`). This happens even when automatic adjustment is disabled.
After eight such windows the window counter resets, including for absent players,
remote players and disabled adjustment.

For a local player with `m_useAutoPingAdjust` enabled, the eighth window reads the
exact clock, stores the new timestamp and separately truncates two durations:

- Elapsed seconds divided by processed packets, multiplied by 1000.
- Mean action queue depth, multiplied by 1000 and divided by 30.

The processed-packet count, queue sum and queue count clear before the negative-ping
test. A negative smoothed ping returns false with the packet status still queued and
the window counter still eight. Otherwise the sum of the two durations becomes the
interpolation time, and the extrapolation time copies the published interpolation
time. There are no added zero-denominator guards. The instruction range is
`0x08084F6D..0x08085070`.

The Windows client has the same local-player gates, accumulator resets, negative-ping
failure and latency stores at `BF2.exe 0x005B222F..0x005B2351`. Its queue duration
multiplies by the compiled reciprocal of 30 Hz and truncates to signed 32 bits;
the ELF truncates that term through 64 bits and retains the low 32 bits. Packet
duration retains all unsigned 32 bits in both images. The compiler-selected queue
conversion preserves this difference; native POSIX uses the ELF arm.
The client's STL list caches the count;
the ELF's older libstdc++ walks its nodes. Typed `IPlayer::getActionBuffer` dispatch
and the source-level list size operation preserve both interfaces without raw slots.

The auto-adjust switch is zero-initialized. Ghidra reports only a read at
`0x08084F79` for `m_useAutoPingAdjust` (`0x089860C4`), apart from its exported-symbol
reference. Thus ordinary dedicated connections to remote retail players do not
write latency through this arm. No console command or setting is added to enable it.
The dedicated callers are `GameServer::updateConnections` (`0x080A8BD9`),
`processGameStateAndSendPackets` (`0x080A93B9`), `recordDemo` (`0x080B5417`) and
`flushDemoPackets` (`0x080B58D7`).

## Existing replication paths

These functions contain callable implementations at the former marked calls.
Removing an obsolete marker from a call does not establish complete gameplay or
fidelity of the surrounding function.

| Function | Original boundary and implementation | Reachability |
| --- | --- | --- |
| `ClientConnection` C2 `0x080826F0`, C1 `0x08083450` | Recording reads `serverSettings + 0xBC`; `demoQualityFromSettings` already reads the typed member. | Server connection allocation uses recording mode for connection 129, otherwise normal mode. Client joining uses normal mode; demo playback uses mode 2. Recording uses mode 1. |
| `debugShowActiveGhosts` `0x080858E0` | Null guard followed by the call to `GhostManager::debugShowActiveGhosts`, `0x08099030` (388 bytes). The callee performs template/class-name lookups and string trimming; dedicated rendering is absent. | Server `debugShowActiveGhosts(connectionId)` with an existing, non-null connection and a specific id. The -1 server arm only walks the connections; `GameClient`'s implementation is empty. No public console binding is established here. |
| `GameEventManager::processReceivedPacket` `0x0808F730` | `readGameEvent` `0x0808FD60` and `insertEvents` `0x0808FE60` already decode registry events and assign ordered receive sequences. | Nonempty reliable game-event blocks in a connection's incoming packets, in either direction. Out-of-order blocks wait for the missing index; duplicate pending indices fail. |
| `GhostManager::readData` `0x08095DF0` | The update arm calls the existing `NetworkManager::setNetUpdate`, `0x0809C130` (187 bytes), which rewinds each property for its readers. | Client reception of action-1 ghost updates or demo playback. Dedicated connections normally send this stream; client-to-server ghost processing is disabled by the existing dedicated packet-manager path. |
| `NetworkManager::removeNetworkable` `0x0846A240` | Object entries call the existing `removeDescriptors`, `0x0846A3D0` (252 bytes); plain entries delete their own descriptor. | Object/player destruction, disconnect and spawn-group removal on the server; client destruction events and unload remove replicas. Unknown ids return without work. |
| `ModuleNetworkables::getClassList` `0x08778930` | All sixteen registrations already exist in ELF order, including the double dot in `dice..bf2.Networkable.PlayerControlObject`. The obsolete projectile prediction/interpolation marker does not describe an abort in registration. | Module registration at server/client startup, before replicated objects are created. This does not validate the factories' later gameplay paths. |
| `StickyProjectileEvent::executeClient` `0x0807CCA0` | The target arm already calls `findChildTypeIndex`, `0x0831CCA0` (116 bytes by ELF symbol extent), at `0x0807CE19`. Matching-child-only recursion and absolute fallback remain. | A client receives a sticky projectile attachment, such as a C4 collision, or replays its event from a demo. The dedicated dispatch executes `executeServer`, so this client attachment arm is not run there. |
| `KilledByEvent::executeClient` `0x08075EE0` | The armor calls at `0x08075F82` and `0x08075F9D` already use `IArmorGLComp::setLastHitBoneIndex` and `setLastHitDirection`. The comment contained the marker inside a denial that either call was a stub. | Client kill notification for a victim whose current vehicle is a soldier; absent victims, absent vehicles and other templates skip the armor calls. Dedicated event dispatch uses `executeServer`. |

No file changes image ownership. The original `ModuleNetworkables.cpp` basename is
attested, but its current combined placement in `Core/ModuleRegistry.cpp` is retained.
`GenericProjectileNetworkable` already implements its prediction and interpolation
methods; the old registration comment does not describe their current state. The
tree-wide `GameEvent::executeClient` void declaration still differs from the original
return materialization and needs an atomic interface change.

## Known surrounding differences

The recording constructor currently sets rate/packet values from `quality - 1`
directly. The ELF instead divides that value by 9, then scales by 16 and 3836
before truncation and adds 4 and 260 (`0x08082EE0..0x08082F99`,
`0x08083C40..0x08083CF9`). At quality 10 the source produces 13/269, while the
ELF produces 20/4096. Its ghost capacity scaling already uses the normalized
quality. Both constructor entry points contain this difference.

The original constructor's final clock store targets the float at `this + 4`
(`0x08082C79`, `0x080839D9`); the source assigns `m_lastUpdateTime` instead.
That double is zeroed earlier in the original. The packet-status implementation
uses the existing declared members without changing this initialization difference.

The source's ping filter compares each sample with the preceding sample. The ELF
retains a fixed 1.5-second threshold (`0x08084E3F..0x08084E6E`), including equal
successive samples below that threshold. The Windows client's unrolled filter at
`BF2.exe 0x005B2010..0x005B21DD` also uses a fixed threshold and tracks extrema.
The fixture excludes samples from this pre-existing filter to isolate latency accounting.

`GhostManager::readData` currently narrows the owner id to signed 16 bits. The ELF
loads/tests the full signed 32-bit `INetworkableObject::m_ownerId`
(`0x08095ED1..0x08095ED6`). Its timestamp multiplication also operates on the double
before narrowing (`0x0809606D..0x080960A3`), while the source first narrows time to
float. Those differences are outside the former `setNetUpdate` marker.

## Content-free validation

`bf2_connection_status_check` links the production connection and managers with a
clock observer and a player whose unassigned id suppresses camera allocation. It
checks disabled accumulation, eighth-window reset, separately truncated durations,
both latency stores, an unsigned duration above the signed-int range, repeated
remote-state dispatches, remote ping publication,
absent-player handling, negative/non-finite ping failures and lost-packet retirement.
The auto-adjust switch is enabled only inside this fixture. No socket or game session
starts, and no content is loaded. This fixture builds with `DEDICATED=1`; Windows,
native client compilation and retail x86 layout validation require their own gates.

Build `bf2 bf2_aidll bf2_connection_status_check` with the Linux preset, then run
`bf2_connection_status_check` from the build directory. The status ledger's `done`
classification means that its source matcher found no stop marker; it is not a
claim that the surrounding differences above have been resolved.

The Linux x86-64 strict links for `bf2`, `bf2_aidll` and the fixture passed, and the
fixture exited zero with `PASS connection packet-status latency accounting`.
The raw-slot scan reported 149 reviewed sites and zero errors. Scratch measurements
with server sub-ledger comparison disabled changed exactly the ten addresses listed
above from `stop` to `done`; committed ledgers remain untouched. No game was run.
