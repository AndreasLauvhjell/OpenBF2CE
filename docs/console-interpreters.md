# Console interpreters and registry

The engine contains two interpreter implementations. `io::OldConsole` in
`IO/Console/Console.cpp` remains the process-wide console. The separate
`console::Parser` in `Parser.cpp` owns scoped declarations and argument parsing;
`console::InteractiveConsole` in `InteractiveConsole.cpp` derives from
`io::Console` and holds a separate `console::Console` backend. These are distinct
classes in the original Linux ia-32 server, not alternate names for OldConsole.
The original FILE symbols attest the three basenames; the directories of
Parser.cpp and InteractiveConsole.cpp are inferred from the existing console tree.

Parser has ten scopes, including its persistent global scope. Entering a scope
resets it, and leaving resets the departing scope. Names compare without case.
Declarations preserve an existing value in the same scope; assignment updates the
innermost existing variable. Listings walk from global to local scope, append
` (depth)` for local entries, and filter by case-insensitive prefix. This behavior
comes from ELF `0x084593B0..0x0845ADE0`.

Argument extraction (`0x0845AED0`) treats a leading quote as a literal token and
does not expand its contents. Quoted extraction appends to the supplied raw slot;
unquoted extraction replaces it. Quotes are rejected before the caller's expansion
boundary. Unquoted arguments at or beyond that boundary receive one expansion:
`v_` names require variables, `c_` names require constants, and other words also
receive a constant lookup without requiring a match. Errors do not clear earlier
output slots. These rules differ from the current OldConsole implementation.

Parser's file runner (`0x08463430`) adds `.con` only when the entire name contains
no dot, opens through `io::File`, seeds the eight argument variables, and unwinds
scopes after execution. It preserves the original EOF-only line-loop check and
the short-read allocation leak. Its dispatcher (`0x0845B380`) publishes
`console::currentParser`, handles declarations, conditionals, block comments,
return/exit, echo, result capture and Object dispatch. While bodies are recorded
and replayed in child scopes with access 2, with a 1000-iteration ceiling. The
initial condition check validates syntax even though its truth value is discarded.
Unknown object lookup returns status 0 without changing the caller's result.
Capture targets undergo ordinary argument expansion before capture syntax is
processed. An undeclared target therefore fails expansion unless quoted. One
extra token after the capture target is accepted and discarded. Ordinary commands
resolve Objects through Manager, independently of the legacy binding registry.
Parser is not wired into the process-wide console.

`console::Manager` retains borrowed type names, objects and object vectors. Its
constructor and destructor default-construct and destroy the four containers
(`0x08456890..0x08456C30`). `unregisterObjects` is empty in the original
(`0x08457080`). ID lookup (`0x08457090`) uses `id << 16` for the group index,
including the bounds check; this is intentionally preserved. Property lookups
share the same map, and vector lookup returns a borrowed pointer without insertion
(`0x084572C0..0x08457550`). Registration (`0x08456D60`) allocates a borrowed metadata
record, writes each Object's ID as `(group >> 16) + index`, and groups Objects by
their borrowed type pointer. A null type selects the global completion group.
Object-name lookup (`0x08457590`) returns the first case-insensitive match. These
ID write/read shifts are preserved despite not forming inverse operations.
Objects without flag 4 receive owning Wrapper allocations registered with
`mainConsoleObjects`. Static Objects with flag 4 replace the property-map entry
named by `getReturnObjectName`; dynamic Objects with flag 4 are only grouped.
Unregistration remains inert, and metadata records and wrappers remain allocated.
OldConsole's original dispatcher calls `Manager::getObjectProperty` at `0x084410EA`
and then invokes Object converter slots. That branch now follows a non-null
`ConsoleObject::getObject()` through the typed Object interface. It rejects a
missing property, a dynamic property, or a null receiver with a null conversion.
The converter result only establishes activity: execution receives the original
property pointer, including null when conversion alone establishes activity.
The existing OldConsole parser, access checks and production creation path are
otherwise unchanged. Wrapper's shipped access value 0 still encounters the
existing OldConsole access-mask check; registering a Wrapper does not establish
that it can execute through that existing check.

The backend contracts are separate from the macro-generated binding contract:

| Class | Original ELF contract |
| --- | --- |
| `console::Console` | Abstract backend. LocalConsole vtable `0x088DCCE0` orders connect, disconnect, connection status, two single-line calls, two batch calls, completion, parser access, then the destructor pair. |
| `console::LocalConsole` | Embeds Parser at ia-32 offset 4; always reports connected; dispatches at access 2 (`0x08456220..0x08456880`). Completion appends matches in registration order and returns their common prefix length, or -1 for no candidates/group. Existing candidates participate in that comparison. |
| `console::Object` | Vtable `0x088DCDA0`; name/type/ID at ia-32 offsets 4/8/12. Execution (`0x08458DC0`) validates maximum then minimum arity, compiles into a fixed 256-byte buffer, then executes. Base binary/compile hooks return zero, conversion is identity, and return-object hooks return null (`0x08458F10..0x08458F50`). |
| `console::ObjectWrapper` | Vtable `0x088DCE00`; owns legacy ConsoleObject at ia-32 offset 16. Serializes NUL-terminated argument strings and decodes them into ten strings before legacy execution (`0x08458F60..0x084592F0`). Return type is index zero; arguments are one-based. |
| `console::Wrapper` | Vtable `0x088DCFA0`; owns Object at ia-32 offset 4, exposing it through legacy ConsoleObject. Maps property flags, type aliases and activity (`0x084644F0..0x08464A40`). Execution passes null; OldConsole's Object branch supplies a property receiver separately. |

The macros in `Core/ConsoleObjectMacro.h` continue to create subclasses of
`ConsoleObjectBaseImpl`, deriving from `ConsoleObject`. ObjectWrapper and Wrapper
adapt in opposite directions; neither changes generated binding layouts or
virtual order. These headers document ELF layouts, not retail PE overlays.
Native pointer widths and STL containers determine native layouts.

The symbol inventory also contains `console::ModuleConsole`, already declared
with the module contracts and implemented in `Core/ModuleRegistry.cpp`, plus the
nested bookkeeping types `Parser::Level` and `Manager::ObjectsInfo`. Manager and
Parser are non-polymorphic. ModuleConsole's registration remains separate from
the backend; its type aliases do not construct an interpreter.

InteractiveConsole retains its original abstract interface. The original vtable
at `0x088DCBC8` leaves compiler, full-access/include, working-path, access and
completion-argument slots pure. Its constructor (`0x08452960`/`0x08452B00`)
takes a `console::Console*`, borrows its Parser, and sets the shipped history,
line-length, prompt and echo defaults. The backend type is explicitly qualified
to avoid the inherited `io::Console` name hiding it. Completion (`0x084538B0`)
supports global and one-dot names; the second unchanged Tab prints the prompt
and candidates. Execution (`0x08454390`) handles result/silent/error/echo statuses
(0/1/2/3), optional input echo and history, script diagnostics and line counting,
and appends result text without separators. Its EOF-only getline check discards
an unterminated last line and retains the original long-line failure behavior.

The destructor directly deallocates its backend without a virtual destructor call
(`0x08452CA0..0x084531A0`). `setMaxCommandHistorySize` stores the command limit but
trims against the output-history limit (`0x08455ED0`). No new guard changes the
original fixed-buffer or history-limit behavior. The class is not instantiated or
registered by the current production console path. Direct cross-reference checks
in the corrected Ghidra project found no construction callers of either
InteractiveConsole constructor or either Parser constructor in the original ELF.
No production construction site is added.

OldConsole's prompt setter appends one space (`0x0844D870`). Alias insertion
(`0x0844FD80`) emits the shipped Error diagnostic before validating the lowercased
name. If that diagnostic is filtered, aliases accept letters, digits and underscore,
including an empty name; duplicate declarations retain their first value. Reserved
names preserve the original diagnostic spellings. There is no current dispatcher
connection to alias insertion, matching the absence of original direct callers.
The dedicated PE body at `0x00651250..0x006515AE` confirms the diagnostic, validation,
insertion and status results. Its alias map is at `+0x8A4`; the ELF map is at `+0x42C`.
These STL-containing layouts are not interchangeable.

`bf2_console_core_check` exercises Parser scopes, declarations, listing, token
boundaries, expansion, control flow and dispatch; real Manager registration and
lookup; Object argument encoding and legacy adaptation; property conversion
through Parser and OldConsole; backend completion and interactive formatting.
Test-only Objects and an abstract-surface fixture supply synthetic commands
without game content. Unused file/game-facing fixture slots abort. File execution,
alias diagnostics, production registration and gameplay are not exercised.
The reference is the corrected Ghidra project and Linux ia-32 ELF instructions;
Windows bodies other than alias insertion and retail x86 object layouts remain unverified.
