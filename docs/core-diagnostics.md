# Profiling and allocation diagnostics

The Linux dedicated server ships disabled timer instrumentation. `Profiler::startTimer`,
`stopTimer`, `registerThread` and related methods do nothing; the named `reportFile` overload
returns true without writing a file. Those bodies are retail behavior, not successful report
generation. `Profiler.cpp` retains that distinction.

`doCalibration` samples the wall clock, excludes the first loop iteration, reads the CPU counter
at iteration one, and caches the measured interval. `reportFileGuards` searches from
`ProfilerGuard01.txt` for an absent filename and appends `reportGuards()` to that file. These
operations follow Linux ia-32 `bf2` at `0x083C6EE0` and `0x083C71C0` respectively.

`generateReport` returns a string, selecting the XML or plain formatter before checking the
root timer's sample count. With no samples it returns `No profiling data available` followed
by a newline (`0x083C9710`). The short `reportFile` overload returns a Boolean. With no elapsed
ticks it strips nondigits from the system date, searches for an unused
`Logs/profiler/Profile3153_<date>_fps0.txt` name, and invokes the named overload (`0x083C9AB0`).
Its successful return therefore still does not establish that a file was written.

Data-bearing reports use `ReportFormatter`, `PlainReportFormatter` and `XmlReportFormatter`
(ELF vtables `0x088D2580`, `0x088D2420`, `0x088D2480`). The concrete formatters own native
`std::stringstream` objects; their original STL internals are not copied. Plain text also owns
a nesting-depth integer. Buffer reset preserves depth and stream flags, numeric information
uses default stream precision in plain text and four decimal places in XML, and only XML header
values are escaped. Timer and thread names are emitted verbatim. These details follow the
formatter instructions at `0x083CA1B0..0x083CB600` and format data at
`0x088D1478..0x088D23AF`.

The report section order is summary (`0x083C7310`), frame counters (`0x083C8920`), per-timer
counters (`0x083C8F00`), then process and threads (`0x083C8160`). Summary requests additional
string pairs synchronously through core event 9. Named threads are reported in map order before
unknown threads whose IDs have no named entry. Timing samples divide unsigned by 10,000 before
conversion to float; totals then divide by the frame count. The process samples remain
uninitialized by the shipped constructor. Instrumentation does not populate the thread map,
and the empty `sumTimer` produces no per-timer child rows. Reporting does not enable sampling.

`System`, not `PosixSystemInfo`, owns the unsigned CPU frequency at original ELF offsets
`+0x14..+0x1B`. Both constructors (`0x083D1FA0`, `0x083D1FF0`) clear it;
`resetExactTime` (`0x083D2080`) measures a second of CPU-counter ticks and subtracts the cost
of a wall-clock call. Reports access the existing typed member, so native alignment never
depends on those original offsets. `testCalibration` (`0x083C6FF0`) divides the frequency by
1,000 and busy-waits strictly beyond one deadline per positive iteration. The short `reportFile`
overload also handles nonzero ticks: it truncates frames/seconds for the filename and still
calls the shipped no-op named overload.

The standalone `Memory` image already implements the allocation and trace bookkeeping in
`Memory/AllocInfo.cpp` and `Memory/MemoryTrace.cpp`, with declarations in `MemoryInternal.h`.
Their names differ from the Linux server's `AllocInfoManager` and `TraceInfoManager` static
members. They are not linked into the engine: the native engine uses the shared CRT under
[issue #7](https://github.com/B2BF/OpenBF2/issues/7). Reintroducing a second set of those
implementations would duplicate existing recovered behavior and cross that image boundary.
The Linux Memory image uses `pthread_self`, as do the original ia-32 helpers
(`0x0804F5B0`, `0x08050710`, `0x08051210`). Each allocation/trace caller uses its own
translation unit's helper. Other platforms retain their numeric thread-id API;
Windows uses `GetCurrentThreadId` (`Memory.dll` `0x10001DB0`) and macOS uses
`pthread_threadid_np`. Those representations are not interchangeable ABI evidence.
Linux's default error callback aborts even for continuable errors (`0x08050720`).
Other builds follow the PE callback (`0x10001DC0`): report the message and fault only
for non-continuable errors; native non-Windows ports report to stderr.
`CallStack` consistently owns the disabled initialization, capture and module-count
methods (`0x0804FE60` through `0x0804FEA0`); capture and module enumeration return zero.

`StringManagerEvent` is a dormant short-chat event (`0x0807D920..0x0807E396`). Its constructors
have no incoming code references in the inspected server, and `getType` returns zero. It is
not registered as a new event. Text is truncated using `strlen` to 63 bytes. The wire payload
contains a one-bit target, six-bit text length, the text, an optional eight-bit recipient and
two flags. Empty text serializes but fails deserialization because the zero-bit text read
returns false. Write failures restore the position and high-water mark and clear the stream
error. Read failures clear the error without rewinding. The server body builds and discards
formatted text; it never broadcasts it.

The content-free CMake targets `bf2_profiler_diagnostics_check`,
`bf2_string_manager_event_check` and `bf2_memory_diagnostics_check` exercise calibration and
whole fixed plain/XML reports, event-supplied summary values, thread ordering, unsigned timing,
formatter reuse, codec truncation and rollback, and the existing allocation/trace checks.
The profiler fixture advances its virtual wall clock so constructor calibration terminates;
its expected texts document the instruction-derived arithmetic and original format addresses.
They do not start a game, initialize a listener, or establish client compatibility. Linux x64
execution also does not validate retail x86 object sizes or Windows builds.
