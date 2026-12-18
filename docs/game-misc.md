# Input, history and rotation helpers

The Linux 1.50 ia-32 server retains several helpers with no incoming game-code
references. A body in the executable does not establish a production call path.
The input-name reader, team-history codec, supply-menu predicates, rotation
movement/plasma query and statistics filename builders have no such callers in
the inspected server. Map-list block decoding and recursive frame snapshots do
have internal callers.

## Source locations

`Game/MapList.cpp` is an attested source path. It owns rotation storage,
validation, mutation, script persistence and the cached network block; console
registration is split into `Game/MapListConsole.cpp`.

`Game/GameLogic/ScoreSystem/ScoreManager.cpp` is also attested. The original unit
contains both `TeamScore` and `ScoreManager`. The reconstruction already splits
team construction and ticket accessors into `TeamScore.cpp`; the history codec
remains beside score replication in `ScoreManager.cpp`. `TicketHistory.cpp` is
a separate original unit containing ticket-record construction and copying,
represented by the value types in `Game/GameLogic/TicketHistory.h`.

`Game/Main/BF2FrameInterpolator.cpp` is attested. Its existing client methods
`update`, `snapshotObject`, `interpolateObject` and `postRender` correspond to
the ELF names `storeObjectStates`, `storeObjectState`, `interpolateObjectState`
and `restoreObjectStates`. These bodies are shared with the dedicated image.
The client owns and drives the interpolator from `BF2Engine`; the inspected
dedicated ELF has no external calls into these helpers.

The original supply unit is named `supplydepot.cpp`; its directory remains
inferred as `Game/Objects/Game`. Both depot and template bodies live there.
The original `StatsMonitor.cpp` contains three free filename helpers; its
directory is inferred as `Game/Main`, beside the existing empty `StatsMonitor`
type. That type is allocated by `GameServer` and is independent of these helpers.

The wide `GameInputMap` extraction body already lives in
`IO/Input/InputMapStream.cpp`, using `std::wistream` as the spelling of the
original full standard-stream type. The original input-unit attribution is
ambiguous among `GameInput.cpp`, `InputHandler.cpp`, `InputManager.cpp` and
`InputUtils.cpp`; this split file's placement remains inferred.

## Compatibility contracts

The team-history writer (`0x08105DA0`) and reader (`0x08106990`) use 73 bits:
18 signed values, each one sign bit followed by three magnitude bits, then one
ticket-bleed bit. Field order is offsets `+0x04` through `+0x34`, tickets at
`+0x84`, fields `+0x38`, `+0x3C`, `+0x40`, then ticket state at `+0x8C`.
Team ID, rounds won and scratch storage are omitted. Values are truncated by
the wire width. Reading writes directly without ticket clamping or HUD events.
An error reports the original Error diagnostic, then clears the stream latch
and returns false if diagnostics are filtered. It retains partial cursor/state.
This is distinct from `ScoreManager`'s wider live replication format.

Map movement (`0x08062A30`, `0x08062BB0`) inserts a copy before calling
`removeEntry`. Bounds rejection returns false. Removal owns modification checks,
dirty/cache updates and current-index adjustment. If modification is forbidden,
insertion still occurs, the duplicate remains, cached data stays valid and the
move returns true. The plasma query (`0x08063290`) first checks the receiver's
current index, then looks up the published global rotation's current map in
`ModInfo`; these two rotations must not be collapsed into one receiver.

Map-list `read_raw` pointer parameters already have equivalent reference-parameter
bodies in the same unit. Its unsigned word writer also emits the same two bytes
as the unused signed-word writer. The string decoder preserves embedded zero
bytes. Block decoding ignores the supplied size and does not validate bounds.

Supply-menu predicates (`0x081BAAE0`, `0x081BAC10`, `0x081BAD60`) check team,
vehicle relationship, range and supplied types. Distances greater than the
radius are rejected; unordered distances pass. The ammo query uses the soldier's
`getWeapons(0)` on foot, the flat list in a child seat, all seats for a vehicle
root, and a same-root soldier fallback. It checks ammo types rather than current
stock. The original unchecked player, vehicle, seat and weapon accesses remain.
These methods do not publish HUD notifications or change supply bookkeeping.
Their weapon access keeps the existing `pco-getweapons-vector` retirement seam:
the interface still returns `void*` for the attested vector reference. Retyping
that interface requires updating all overrides and callers across images.

The dedicated interpolator setter (`0x0813C4F0`) and aggregate interpolation call
(`0x0813CF30`) are empty in retail. Its snapshot entry (`0x0813C500`) reports
`no renderview` after player lookup; if the diagnostic is filtered, the original
then dereferences a null view. The client instead obtains its renderer view and
performs aggregate interpolation. Snapshot/interpolation helpers retain their
existing recursive traversal, teleport threshold and restoration list.

Statistics filenames (`0x083CF7D0`, `0x083CF870`, `0x083CFA30`) concatenate the
prefix, literal build number `3153`, underscore, computer name, underscore and
date/time. Only `makeFilename` appends `.bin`. Sanitization retains alphanumerics,
underscore, dot, slash and backslash, replacing every other byte with underscore.
The signed character is passed directly to the C character classifier, as in
the original. Windows dedicated counterparts at `0x00537800`, `0x00537870` and
`0x005379A0` preserve this formatting and character set.

## Focused validation

Build `bf2_game_misc_check` and run it without game content. It checks the
history wire order at every bit alignment, truncation and partial-error state;
map movement, refused removal and serialization; deterministic filenames; all
printed game-input names and numeric-prefix parsing; and the dedicated empty
interpolation calls. Its fixed system-information observer is test scaffolding.
It does not start a game, open sockets, validate supply-menu presentation or
exercise interpolation against live world objects.

The server and AI strict-link targets are `bf2` and `bf2_aidll`. Linux native
builds do not validate retail 32-bit layouts, Windows compilation, client
rendering or gameplay. There are no new frontier bodies in these helpers.
