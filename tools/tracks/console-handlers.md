# Console handler evidence

`console_handlers.py` reads a symbolized Linux ia-32 `bf2` with local `objdump`
and writes `docs/tracks/bf2/console-handlers.csv`. It never executes the image.
The companion table does not promote entries in the function or binding ledgers.

```sh
python3 tools/tracks/console_handlers.py --binary "$RETAIL_BF2" --listing "$BUILD_DIR/elf.disassembly"
python3 tools/tracks/console_handlers.py --binary "$RETAIL_BF2" --listing "$BUILD_DIR/elf.disassembly" --check
python3 -m unittest discover -s tools/tracks -p test_console_handlers.py
```

`--binary` can be omitted when `BF2_LINUX_SERVER_DIR` identifies the server
installation containing `bin/ia-32/bf2`. Setting that variable also enables the
original-executor tests. All listings and source-parse caches stay beside the
caller-selected listing, outside tracked source directories. The table records
the complete ELF SHA-256. Source bodies are reparsed when their contents change.

The interpreter follows the actual argument-count branches independently for SET
and GET. Method bindings instead have `method_shapes` for every advertised arity;
their SET and GET columns are marked inapplicable. Addresses, widths and argument
byte offsets describe the original 32-bit image, not native object layouts.
`input_types` records the image's registration metadata; it does not establish
the complete string extractor's semantics. `outgoing_stack` records known words
at a call, including potentially stale outgoing slots; it is not an argument
count inferred from stack occupancy.

Recognized scalar operations include unchanged loads/stores, integer-to-Boolean
normalization, signed and unsigned integer clamps, direct calls and conversions
between Boolean/integer and float at virtual-call boundaries. One direct callee
is followed only when its complete body has a supported scalar leaf shape.
Virtual calls remain `other`, with the dispatch operand and converted values.
Unknown instructions, loops, mixed range relations, unresolved memory effects,
and extra calls remain `other`. Aggregate copies remain `other` because they
contain several stores, even when all copied words are recognized.

Receiver selectors are listed separately in each shape. A selector after a bound
effect or repeated selection cannot establish a plain operation. Selectors are
not a proof of receiver availability, teardown safety, or the selector's own
implementation. The separate `range_shape` describes `checkObjectRange(true)`;
an unchanged executor alone does not prove that console input is unclamped.

The source comparator covers every binding row. Outcome totals are grouped by original
binding evidence; inspected rows retain that origin when stronger target evidence is
subsequently established. A target match identifies the called function, not its argument
ownership, receiver selection or result publication. A scalar equality
requires a current invocation, agreeing registration metadata and receiver CID,
a selector whose complete source body only selects the attested CID, plain
source accessor bodies where applicable, matching argument/store/load widths,
and matching result publication. An explicit ELF-labelled offset is compared only
when the declaration's file also contains a matching `offsetof` assertion;
otherwise the reason says **type/width only; member offset not established**.
An invocation excluded by `!DEDICATED` remains not established for this ELF server
comparison, even when its available handler body matches. Its image-specific registration
and receiver behavior must be inspected before equality can be claimed.
Inherited-member offsets are not projected onto a derived object. Fixed-size
Vec2, Vec3 and RandomDistribution copies remain `other`, with their complete
copy extent recorded separately; their source comparison can establish an
unchanged aggregate assignment only with a source value snapshot before receiver
selection. A reference to the converted aggregate does not establish that ordering.
Missing member identity or a complex operation stays
`not established`. Recognized source forms include field and ordinary accessor
pairs, single-assignment function wrappers, server field/clamp macros and AI
plug-in/weapon fields. The inspected macro implementations are fingerprinted;
changing one invalidates automatic comparisons until its semantics are checked.
An `other` shape is an inspection queue, not evidence that the source differs.

`docs/tracks/bf2/console-executor-findings.csv` lists executor differences,
including the previous source behavior and independently inspected Windows executor
addresses. Its `corrected` column distinguishes corrections from retained intentional
differences. Its `row` column follows the retained non-name-matched catalog order;
the empty index identifies a correction in the original name-matched group.
Windows registration differences are stated explicitly. A matching executor body
does not establish that its console command is registered in every image.
The ELF's HUD-component list is dormant: `HudCompModule::init` can register it,
but dedicated `BF2EngineSetup::initModules` never constructs that module. These rows
describe retained executors, not commands reachable during dedicated startup.

`docs/tracks/bf2/console-handler-evidence.csv` records instruction inspections
that the general interpreter cannot finish. Each row identifies the original
namespace/class, executor, image SHA-256, complete parsed instruction digest,
source dependencies and comparison. A changed instruction stream or dependency
invalidates that hand comparison. Notes distinguish a virtual accessor call from
a classified leaf and distinguish original offsets from native object layouts.
An inspection without a source invocation can retain a pending reason, with image,
instruction and source-dependency checks, but cannot establish equality or a correction.
`original_evidence` preserves each comparison's original evidence group after a corrected
binding acquires stronger evidence. Constant stores and constant results stay `other`; the
tool records their value rather than mistaking an enable-only setter for an
unchanged argument store.

`BF2_CONSOLE_PROPERTY_FN_VALUE` preserves an input copy before the SET result flag
and receiver selection. Its inspection records include the later cache clear or
alternate-name recount. Ordinary string field/accessor forms require a separate
snapshot comparison: matching their target and string assignment does not prove
that a receiver callback cannot change the caller-owned input first.
The fixed-arity value-method variants similarly capture their arguments in declaration order
before the result flag and target expression. Their callers retain each inspected binding's
original metadata and result-discard policy.
The ordered floating-range variant retains NaN; ordinary typed range hooks keep
their existing policy. Each inspected range records its own bounds and comparison
policy rather than deriving it from the macro's name.

The general interpreter does not establish string assignment/refcount paths,
enum lookup semantics, floating range policies, arbitrary getter/setter bodies,
or virtual target behavior. Such comparisons require an instruction inspection
record before they can become equal or justify a correction. Windows
client/dedicated agreement and runtime behavior are separate checks; this tool
does not establish either. Read each row's scope and outcome: an established
handler comparison does not establish the complete console catalog or gameplay.

The client-only inspection table is `docs/tracks/client/console-handler-evidence.csv`.
Its scope is the BF2.exe console names without a dedicated-PE counterpart in the
client binding table. It records original argument-type strings, executor calls,
the name-reference/vtable/executor addresses, manual comparisons and source hashes.
The comparison includes the concrete HUD accessors and the haptic scalar/vector
stores; complex callees remain identified calls rather than classified plain stores.
The recorded original offsets describe x86 images, not native STL-containing layouts.

```sh
python3 tools/tracks/client_console_handlers.py --game "$BF2_RETAIL_GAME_DIR" --listing "$BUILD_DIR/client.disassembly" --check
```

This check verifies the image, vtable entries, complete executor instruction digests
and source dependencies. It does not establish semantic equality itself or replace
the manual comparison. The instruction reader follows branches past early returns
and refuses missing instructions or indirect control flow. A changed dependency
requires reinspection before its fingerprint is refreshed. Windows-console source
discovery recognizes both `BF2_CONSOLE_OBJECT` and named `SetConsoleClassDefaults`
declarations; neither source spelling alone establishes a handler's behavior.
