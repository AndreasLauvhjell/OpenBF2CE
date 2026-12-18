# Network telemetry and health logging

`IO/Network/NetworkStats.cpp` contains the basic telemetry sampler, the graphical
sampler and the registration-map helpers. The original ELF names that path.
The [native numeric policy](native-client-numerics.md#per-image-operation-order)
records the BF2.exe and dedicated PE operation order separately from the ELF order,
including host differences at rounding edges.
`Game/Main/HealthMonitor.cpp` is also directly attested. The ELF names
`SafeStreamUtil.cpp` without a directory; its placement beside `IStream.h` under
`IO/Stream/` is `[INFERRED]`, as are the corresponding header paths.

## Exact stream transfers

`safeRead` and `safeWrite` make one stream call and compare its byte count with
the requested count. They do not retry, convert byte order, validate primitive
values, or restore partially overwritten destinations. Raw zero-length transfers
still call the stream. The primitive widths are 1, 2, 4 and 8 bytes.

Strings use a signed 32-bit character count followed by character data, without
a terminator. Narrow reads accept lengths from zero through 999999; wide reads
accept zero through 499999. Negative and oversized lengths fail without changing
the destination. A failed prefix read also leaves the destination unchanged.
An accepted positive length resizes the destination before reading; short payloads
retain that size and the data already read. Embedded NULs are preserved. Wide
data uses native `wchar_t` units: four bytes in the Linux ia-32 reference. This is
not a portable interchange encoding. The `ostringstream` writer serializes
`str()` through the narrow-string overload.

The ELF implementations occupy `0x08435D30` through `0x08436570`. Primitive
read/write calls use IStream slots `+0x10`/`+0x14`; string helpers call the signed
integer overload for their prefixes.

## Graphical network statistics

`getStatsSize` (`0x08471990`) returns the registration-map size.
`getNetworkableColors` (`0x084719B0`) walks the map in key order and converts
registered RGB values to opaque ARGB by truncating each component and keeping
its low eight bits. Values are neither normalized nor clamped.

`GraphicalNetworkStats` constructs four null graph pointers after its basic
sampler (`0x08471A40`/`0x08471A80`). `initGraphs` (`0x08471BE0`) creates two line
graphs and two block graphs through ClassManager. An optional
`DebugLineGraphRenderer` singleton receives the four graphs in creation order.
The sent pointer gates the entire initialization, so repeated calls do nothing.
The received graph deliberately has no name or legends. The ghost graph uses
the registration count for its layer count, overwrites the last registered
colour with white and appends an extra `Unknown` legend. An empty registration
map therefore leaves the original out-of-bounds last-colour write; callers must
not initialize these graphs before registrations exist.

`updateGraphs` (`0x08472A60`) does nothing until the networkable-read vector is
nonempty. It then initializes missing graphs, sends byte rates to the sent and
received line graphs, and forwards the networkable-read and stream-manager-read
buffers to the block graphs. The ELF divides rates by 1000. The Windows dedicated
implementation (`0x00666840`) multiplies by binary32 `0.001`; the platform branch
preserves that rounding difference. `update` (`0x08472B00`) updates the basic
sampler first.

The destructor (`0x08471AC0`/`0x08471B20`/`0x08471B80`; Windows `0x00666C60`)
checks only the sent pointer, then deallocates all four pointers directly. It
does not call graph destructors, release interfaces, or unregister graphs.
The typed graph views preserve the renderer tables' slot order without adding
virtual destructors. They are private to this telemetry interface and do not
register renderer factories.

## Health log

`HealthMonitor` opens `@ROOT@/health_log.txt` in mode 0, access 2, flags 0. A failed
open emits the original Error diagnostic. A successful open writes a timestamped
header. Construction (`0x081434B0`/`0x081440B0`) initializes nine zero-filled,
128-element sample rings in this order: `fps`, `players`, `ghosts`, `soldiers`,
`alive`, `objects`, `netwobj`, `dframe`, `oframe`.

`sampleFrame` (`0x081451D0`) requires an open log, a game and its IGameServer
interface. It samples reciprocal engine frame time, connected clients and active
ghosts, then copies the player list. For players with a vehicle it calls
`getVehicle` again to count soldier templates, and separately counts alive
players. There are no additional singleton or template guards.

After sampling those first five rings, frame 128 calls `flushAndClear`, flushes
the stream and resets the frame counter. Object counts and dropped/overshot-frame
deltas are sampled afterward. Consequently the first periodic record contains
128 samples of the first five metrics and 127 samples of the remaining four.
Subsequent periods retain the same boundary ordering.

`flushAndClear` (`0x08145650`) formats the unsigned 32-bit tick and all nine
summaries as `name: mean [l:minimum/h:maximum]`. It clears all rings before writing
the resulting text and ignores the returned write count. The last two clears
occur in overshot/dropped order, while formatting uses dropped/overshot order.
Calling it directly does not reset the frame counter or flush the underlying
stream. Empty rings retain the original zero-count division and read extrema
from their zero-filled backing storage. Float sums stay at x87 precision until
the mean is materialized as double (`0x08146490`, accumulator `0x0813A8E0`);
integer sums retain signed integer accumulation (`0x081465A0`). Native numeric
arms use the shared numeric policy: binary32 for all clients except MSVC x86, extended for
dedicated/AI and opt-in clients ([policy](macos-port.md#port-rules)). Destruction
(`0x08144BB0`/`0x08144EC0`) destroys the rings in reverse order and releases the
file last, without writing a final record.

## Reach and checks

The inspected ELF references contain no external callers of HealthMonitor or
the SafeStreamUtil overloads, and no GraphicalNetworkStats construction caller.
The graphical virtual methods are present in its vtable. Internal calls between
these implementations are retained. The existing game owners continue to
construct BasicNetworkStats. HealthMonitor log/header strings were not found in
either inspected Windows executable; no Windows HealthMonitor implementation or
SafeStreamUtil counterpart has been identified.

The Windows client has two external construction sites: `GameClient::playDemo`
and `GameClient::joinServer` call `0x006BB270` at `0x004D43AB` and `0x004D4A9D`.
That constructor initializes the four graphical pointers and installs table
`0x009135C8`, whose update is the graphical update at `0x006BB110`. The current
source constructs BasicNetworkStats at both sites and retains an unresolved
subtype comment. Those client call sites are outside these telemetry units and
remain unchanged; graphical telemetry is therefore not enabled by client joins
or demo playback in the current source.

`bf2_net_monitor_check` builds the three implementation units with typed stream,
graph, file and system-information observers. It exercises primitive and raw
transfers, malformed string lengths, partial transfers, embedded NULs, native
wide widths, graph configuration with and without a renderer, lazy-update gates,
colour ordering, ring wrapping, formatting, resets and file release. The file
observer models an already opened stream; this does not test the filesystem.
Health sampling with a live game, the periodic-flush branch, actual renderer
resources, Windows builds and gameplay require separate validation. No server
or game session is started by the check.
