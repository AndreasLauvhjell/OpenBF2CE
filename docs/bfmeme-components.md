# BFMeme component contracts

The client UI component implementations under `Code/BF2/External/BFMeme` use
`DEDICATED=0` and the client source manifest. Their reference image is the x86
Battlefield 2 1.50 `BF2.exe`, SHA-256
`2f08d8fced27d8512fc0d0681c33a0eb066947af08d156b191744cc89f4ac257`.
The symbolized dedicated Linux executable has no matching BFMeme classes.
Unattested individual source paths and member names remain marked `[INFERRED]`.

`PathNode` retains two borrowed node references for a requested path and its outgoing
path, alongside Node's active successor. It keeps independent two-float interaction
states and four transition rates. Its paint and update bodies (`0x00836710`,
`0x00836D10`) preserve outgoing/active ordering, separate activation and fade phases,
zero-duration transitions, callback-driven reference changes and child-update refusal.
The two transition visitors normalize interaction states before traversing children.
MSVC x64 currently computes transition intermediates in binary64 on this branch;
the client binary32 policy is maintained separately.
The native event-16 adapter reaches its recovered reset handler without extending
Node's still-incomplete virtual suffix. `StackPathNode` (table `0x94E460`, size
`0x44`, descriptor parent PathNode) owns singly linked entries containing borrowed
path pointers. Set clears the stack, push saves the pending requested path (or the
active one), and pop clamps only the signed upper bound. Node slots 0x84/0x88 remain
unresolved. Content-free checks cover transitions, stack lifetime and fade contexts; no
live menu rendering or gameplay is established by those checks.

`ClassTypeDescriptor<T, Base>` represents the complete eight-slot descriptor:
destructor, base type, factory, description, increment, decrement, count, and
instance size. Each specialization has its own counter, independent of object
construction and destruction. `createRuntimeObject` and `destroyRuntimeObject`
adjust it through the object's virtual descriptor; direct factory calls do not.
Decrement has no zero guard. Factories retain ordinary allocation, the null
allocation branch, and the original constructor initialization. The new type
instances cite each factory and counter address beside the specialization.
Descriptor lookup retains eager discovery and the same function-local descriptor
used by the lazy type getter.

The client body ledger ties explicitly named `ClassTypeDescriptor` member addresses
at each concrete instantiation to the written template methods. This covers all
169 descriptor classes' counter triples, including the descriptors with explicit
counter overrides. Counter instantiations are source bodies, not compiler-created
functions without source. A parent or constructor address merely mentioned beside
an instantiation does not receive a tie.

`NotEqualData`, `LessEqualData`, `LessData`, and `ExclusiveOrData` retain
LogicalData's complete 29-slot interface. Their sample methods are at
`0x0082E700`, `0x0082E750`, `0x0082E7A0`, and `0x0082E8D0`. Both operands
must be present before either is sampled. Comparisons retain the second receiver
across the first callback and spill the first result to a float. Exclusive-or
samples both operands and reloads the second receiver after the first callback.
Unordered values are unequal and logically true; ordered comparisons reject them.

Right-aligned text (`0x0082F0B0`) measures scalar text length, walks indexed
characters backwards, wraps at the left edge, and checks the bottom edge after
advancing a line. Centered text (`0x0082F2D0`) measures each line before drawing
it, ignores carriage returns during measurement, and does not wrap at the bounds.
Neither painter draws Style's optional shadow. Both retain virtual font
preparation, glyph positioning, and early refusal from the effect chain.

`ActionFunction::call` (`0x0082F4D0`) supplies a type-1 input event, the System's
own bounds and state, and discards the action result. It returns true even with
no action. Its property visitor is `0x0082F540`.

`RotateEffect` (`0x0082FC10`/`0x0082FCB0`) rotates about the quad's mean position.
`RotateAroundCoordinateEffect` (`0x0082FDA0`/`0x0082FE50`) samples explicit X
and Y coordinates after sampling the start angle and multiplier. Both use
`start + multiplier * context.field18`, mutate the supplied quad, and forward
through Effect to the parent context. Each optional data source defaults to zero.
The shared quad rotation is clockwise (`0x00800BE0`). Numeric expressions use
the native policy in `Platform/X87Compat.h`: binary32 for all clients except MSVC x86, with
`BF2X87_CLIENT_EXACT_EXTENDED` opting into extended arithmetic ([policy](macos-port.md#port-rules)).

The conditional effect-node painters (`0x0082C350..0x0082CAA0`) preserve raw
float-word predicates for transitional effects, encoded interaction-state tests,
unordered comparisons, and the extended classes' two interpolation branches.
VariableEffectNode retains context changes made by callbacks and clears only the
temporarily installed effect when reusing the input context.

ZoomNode (`0x0082F660..0x0082F850`) offsets only the copied bounds' Z component
and forwards directly to the next node. DisableNode (`0x0082F890..0x0082FBD0`)
keeps its own interaction state and may sample disable data twice when the first
callback changes its enabled flag. Its visitor permits disabled traversal only
in mode zero. Its paint path retains the inherited effect chain.

EditNode (`0x008300A0..0x00830740`) streams a maximum-character value but does
not enforce it in these input handlers. Type-1 key input toggles pointer locking,
moves the cursor, cycles a character through space to lowercase z, or deletes
characters. Character input retains the low byte and advances the cursor even
when the data setter refuses. Painting clips glyphs to the node's bounds; cursor
quads have no clip. The blink timer compares its unrounded sum before resetting.
IfElseEventActionNode's property visitor (`0x00830850`) streams the main action,
variable, else action, and event in that order. Its dispatch (`0x008308E0`)
retains the original null-variable dereference when both variable and main action
are absent after a matching event.

TimeoutActionNode (`0x00830990`/`0x008309F0`) accumulates elapsed time, compares
the unrounded sum with the timeout, resets to zero and supplies a zeroed input
event to its optional action. Its ordinary event dispatcher returns false.
CullActionNode (`0x00830A50..0x00830AF0`) matches only the low byte of the input
type and truncates the first float payload to a signed integer. Its load visitor
retains the deprecation warning. CullEventActionNode and
CullVariableAndEventActionNode (`0x00830B50..0x00830D30`) retain the action check
before sampling their predicates and reload the action after those callbacks.
CullEventTimeoutActionNode (`0x00830DA0..0x00830E10`) first invokes ActionNode's
update, so a matching type-22 event can reset its timer before accumulation. Its
timeout arm dereferences the action without a null check, as shipped.

SizeStyle (`0x00831610`) scales glyph metrics and stops at the right edge;
SingleLineSizeStyle (`0x00831750`) then draws exactly three periods, using the
same character index for all three. Neither special-cases carriage return or
line feed. RowDistanceStyle (`0x00831920`) uses its row-distance field for an
explicit line feed and the font height for wrapping. A line feed leaves X
unchanged; carriage return and wrapping reset it. These painters do not prepare
the font or draw Style's optional shadow.

SinMoveEffect (`0x00832340`/`0x00832450`) samples direction before length and
uses `length * (1 - sin(context.field18 * 1.57075f))` as the remaining distance.
It translates the quad, temporarily translates an existing clip on the stack,
forwards through Effect and restores the original clip pointer even on refusal.
It adds no virtual slots to MoveEffect.

The variable actions (`0x00832820..0x00832CF0`) always return false after
discarding setter results. SetStringAction copies through a 1024-byte buffer;
ToggleVariableAction maps zero to one and nonzero or unordered samples to zero.
ModifyVariableAction adds its delta and clamps only an ordered overshoot in
the delta's direction. SetVariableArrayAction captures the destination's
implementation and the index receiver before sampling the source, then reloads
the destination receiver after sampling the retained index. SetVariableSinusAction
inherits SetVariableSineAction and retains its creation and load warnings.
Each concrete descriptor has an independent counter through the same
`ClassTypeDescriptor<T, Base>` mechanism.

TranslateNode (`0x00833250..0x008335D0`) samples X before Y, translates the
copied bounds, and uses its own interaction state for paint, update and child
visits. Pointer containment in update uses the original bounds. Its effect
context decodes the node's current state and supplies the state transition rate.
ClipNode (`0x00833DE0`) sends the bounds as both bounds and clip to its next node,
discarding the incoming clip rather than intersecting it.

OperatorData (`0x00833EB0..0x00834400`) derives directly from Data and keeps its
28-slot table. Its operand visitor shares LogicalData's original body without
acquiring LogicalData's additional slot. The owned 18-byte formatting cache uses
nine fractional digits and unchecked character indexing. Each character read
samples the virtual float getter, including when the cached text is unchanged.
AddData and MulData sample the second operand before the retained first receiver;
SubData and DivData sample the first operand before the retained second receiver.
Missing operands produce zero, and division adds no zero-denominator guard.

ButtonEvent, ExtendedButtonEvent, AnyKeyEvent and TypeEvent
(`0x00834440..0x00834C30`) retain Event's input-index filter. Button matching
compares the float payload against an exactly loaded integer; unordered values
do not match. ExtendedButtonEvent checks the repeat count as a second predicate.
Its factory leaves that count untouched: it must be loaded before matching.
Both button descriptors name TypeEvent as their metadata base, even though the
extended class calls ButtonEvent's property visitor. AnyKeyEvent groups button
and Unicode press/release types. Enum visitors retain their separate iteration
and text callbacks, including the final named value before the zero sentinel.

CallFunctionVariableAction (`0x00834930`/`0x00834990`) streams Function followed
by Result data. It samples the Function once, reloads the result-data pointer
after the callback, writes zero or one if that pointer exists, and always
returns false. Its descriptor names CallFunctionAction as its metadata base.

MultiplyColorEffect (`0x00834EA0`/`0x00834EE0`) multiplies all four corner colors
in place and then forwards through Effect. Its descriptor derives from
ColorEffect and uses the inherited color visitor and storage.

VertexColorEffect (`0x00834FC0..0x00835288`) stores a separate RGBA color for
each corner, initializes every component to one, and streams top left, top right,
bottom right and bottom left in that order. MultiplyVertexColorEffect
(`0x00835290`/`0x00835380`) multiplies those components in place before forwarding
through Effect. Both descriptors name Effect as their metadata base; the
multiply class inherits VertexColorEffect's storage and visitor in C++.

TextNode (`0x008360E0`/`0x00836110`) is distinct from BfTextNode. It streams
String followed by Style after the inherited next node, draws only when both
pointers exist, and leaves the supplied bounds unchanged. It adds no Node slots
and retains the Node suffix limitations below.

LockPointerAction and UnlockPointerAction (`0x00837BF0`/`0x00837C30`) check the
System pointer object's descriptor chain for DynamicIndexPointer, reset all four
mapping entries to 100 and the assigned count to zero, and set or clear locking.
They always return false. LockPointerAction streams Input index data but does
not sample it. PlayerInputIndexData (`0x00837C70`) exposes four elements and
returns the first physical index mapped to the requested logical index plus one.
Its range test is signed and accepts negative indices; an unmatched mapping or
wrong pointer type returns zero. The cast helper (`0x00837B80`) obtains the
requested descriptor before the virtual type lookup and visits each base once.

SingleLineStyle (`0x00838AD0`) retains the Error diagnostic before drawing.
When that diagnostic is filtered, the painter skips carriage returns, replaces
line feeds with spaces, wraps at the right edge, and stops at the bottom edge.
It neither prepares the font nor draws Style's optional shadow. Its body stays
in the attested `Style.cpp` translation unit.

The guarded event matcher (`0x0083AE70`) returns false for a null Event and
otherwise forwards the System and input pointer unchanged. The existing action
node dispatchers already inline this guard and retain their callback ordering.

`bf2_meme_input_check` links these production bodies and their shared bases in
the client configuration. Content-free fixtures cover arithmetic callback order,
retained receivers, cached text, event filters and enum callbacks, stream refusal,
function result mutation, translated traversal, clipping, effect forwarding,
descriptor lifecycle and compiler-derived virtual slots. The pointer-dependent
TranslateNode update path, fonts, rendering and production UI remain
unexercised. Unrelated HUD suffix and descriptor collaborators abort if reached.

`bf2_meme_pointer_style_check` links production pointer actions, mapping data,
System, DynamicIndexPointer, text nodes and styles. Content-free observers check
mapping reset and negative-index lookup, descriptor lifecycle, property refusal,
text forwarding, carriage-return skipping, line-feed replacement, wrapping and
draw refusal. SingleLineStyle's diagnostic is filtered through the real Debug
filter for painting checks. Unrelated HUD suffix descriptors and registry saving
abort if reached. Neither fixture starts a game or loads fonts or game content.

SetPathAction, PushPathAction and PopPathAction stream their fields in retail order
and stop at the first refusal (`0x00831BA0`, `0x00831C70`, `0x00831D40`). Pop omits
the destination link but retains the inherited 32-byte allocation. Both derived
descriptors have SetPathAction as parent. Execution casts through the descriptor
chain (`0x00831E90`, `0x00831ED0`, `0x00831F10`) and always returns false, even
after a successful operation. The native +C8 adapter selects StackPathNode's
stack-clearing override without guessing the intervening Node slots. This is the
same temporary native-prefix policy as PathNode publication; a full retail Node
vtable and live UI transitions remain unverified.

These node classes add no virtual slots. They use the existing typed Node prefix
through `+0x80`; Node's `+0x84/+0x88` signatures and suffix-routing boundaries
remain unresolved. The existing `node-native-prefix-publication`,
`node-suffix-call-frontiers`, `node-startup-event-native-defaults`,
`node-event17-native-default` boundaries still apply. Completing these
component methods does not establish a complete retail Node table or working
menu/game startup.

VariablePictureNode (`0x007CAE20..0x007CAFF0`) concatenates three optional data
strings, each through a 256-byte buffer, and loads the resulting menu texture
on every update. It reloads each data link after the preceding callback. Its
metadata base is Node, while its storage and painter reuse PictureNode.
Bf2SinMoveEffect (`0x007CB5E0..0x007CB6E0`) retains SinMoveEffect's complete
21-slot interface, null initial expressions, and a separate descriptor counter.

BfButtonNode, BfNavigationButtonNode and BfSelectButtonNode
(`0x007D21F0..0x007D2E80`) use strict hover edges, their configured dimensions
rather than the supplied rectangle's dimensions, and type-1 zero-filled action
events. Navigation and select buttons preserve a complete unused BfButtonNode
block before their own button fields. Their data comparisons truncate to signed
integers except the navigation button's exact comparison before clearing the
mouseover index. The click handlers retain the index across data callbacks,
reload the data link afterward, and suppress the action only when the selected
index already matches and that link still exists. The select constructor leaves
its hover flag unset, and its selected update arm leaves that flag untouched.

BfTransformNodeSize (`0x007D32D0`/`0x007D34A0`) shares BfTransformNode's storage
and traversal methods, with TransformNode as its metadata base. Its visitor
streams X and Y as floats, Width and Height as data links, and then the child.
It samples all four optional data links only after successful streaming.

BfSliderNode (`0x007D3BB0..0x007D4BCD`) constructs a full SliderNode before
its duplicate slider block. It keeps its release timer but has no fixed-step
rounding. Bf2SliderNode (`0x007CDAD0..0x007CDD45`) adds a cloned name, starts
with zero minimum, maximum and visible span, and retains the retail destructor's
failure to release that name. Its data setter uses the existing native accessor
policy while Node's suffix remains untyped. Bf2NewListBoxNode's uniform border
setter (`0x007CDDF0`) writes right, left, bottom and top in that order.

LocaleStringData (`0x007D4BD0..0x007D4DD0`) retains StringData's storage before
its wide cache, integer ID and cache-valid flag. Its setter adds 0.5 before signed
truncation, including for negative values; the string setter converts with
`atof`, calls the virtual numeric setter and discards its result. Its property
visitor streams only the integer labeled `Int` and does not invalidate the cache.
The complete Data interface gains the attested no-argument invalidation slot at
`+0x70`. Cache-hit character reads retain the signed index comparison. Cache
fill marks the cache valid before calling `Ref2System::lookupString`
(`0x007AD790`), then assigns the returned wide string. An absent collaborator
returns an empty wide string; otherwise its first post-IBase slot receives the
integer ID. The imported empty constructor is `basic_string<unsigned short>`,
which establishes the wide result. Interface and member names are inferred.

These descriptors use the same `ClassTypeDescriptor<T, Base>` mechanism described
above. LocaleStringData's eager registration (`0x0086D2D0`) is restored after
recovering the lookup and validating cache fill and invalidation.
The other descriptors retain eager registration; their virtual bodies
and inherited paths contain no additional frontier stops.
The node classes add no Node virtual slots;
the inherited Node frontiers and native accessor retirement conditions remain.
`bf2_meme_menu_check` links their production bodies in the client configuration
and checks counters, factories, compiler-derived slot positions, callback
mutation, property refusal, filename truncation, hover edges, slider clamping,
and child traversal without game content. The slider cases also check the
release timer's missing-mouse branch and the unspilled far-edge comparison.
`bf2_meme_menu_compile_check` compiles
the list-box translation unit in that configuration. The runtime fixture also
checks LocaleStringData's eager descriptor lookup, locale-ID conversion,
invalidation, cached character reads and the complete Data suffix. The client
value-helper fixture checks the real Ref2System lookup with an absent collaborator
and an observing typed collaborator, including cache hits, refills and ID changes.
Rendering, physical input,
production menus and full client startup remain separate validation paths.

The BfLocaleData family (`0x007CA390..0x007CAB88`) is separate from
LocaleStringData. BfLocaleData streams only its Valid link; resetting it clears
the translated count and sets the previous count to -1 after notifying Valid.
BfLocaleNode publishes one after ten unchanged updates. A changed count does not
reset its stability counter. BfLocaleStringData streams Locale, Valid and String
Id, then counts its registration once. Its character reader samples Valid on
each call, uses the existing typed ILexicon lookup for nonempty narrow keys, and
counts each translated string once until Valid changes. A backslash followed by
n produces line feed, then carriage return on the next nonzero character index.
Numeric writes use the existing seven-digit formatter and retain both resets
before forwarding to String Id. The shipped wide-buffer mismatch is preserved:
4096 wide elements are reserved while 8192 is passed to the extractor. Negative
character indices are not rejected. The three descriptors use
ClassTypeDescriptor with eager registration (`0x0086B740`, `0x0086B780`,
`0x0086B7D0`).

The `locale-string-system-lookup` frontier is retired; the lookup and cache path
are recovered. Runtime menu content and external locale-provider lifetime remain
outside these device-free checks.
The minimap suffix entries at `0x007CE450`, `0x007CE8E0` and `0x007CF630`
remain absent until their signatures and complete native suffix contract are
established. The effects of `0x007CF6B0` have a native two-input accessor: it
requires a squad leader, request type one and the blink flag, reloads the squad
index before the palette copy, and adds two to each icon size component. The
original unread first stack word remains untyped; no retail +168 declaration or
new production caller is supplied. This is still a `bf2-picture-native-accessors`
boundary, and live minimap behaviour has not been validated.

QuadCorner interpolation (`0x00800A10`) writes position followed by colour and
leaves the final corner word untouched. Each component retains the x87
subtract/multiply/add sequence; y/z inputs precede the x store, and all four
colour results precede their stores. Its arithmetic check uses exact dyadic
inputs and includes an aliased destination.

`bf2_meme_actions_check` links the production timer, cull, variable-action,
movement, descriptor and shared base bodies. It checks callback mutations,
retained dispatch, ordered/unordered values, truncation, string-buffer limits,
timeout transitions, shifted clips, independent counters and compiler-derived
native slots for all the families above. Its unrelated HUD suffix collaborators
abort if reached. The sized painters receive a client-configuration compile
check and slot checks; their font and glyph rendering paths are not exercised
by this fixture.

`bf2_meme_components_compile_check` compiles all component translation units in
the client configuration without linking a client. `bf2_meme_logical_check`
links production logical-data, descriptor, rotation, and quad bodies. It checks
null operands, ordered/unordered values, callback receiver changes, independent
counters, runtime ownership helpers, rotation forwarding, and compiler-derived
native slot positions. Its formatting-warning collaborator aborts if reached.
It loads no game content and does not exercise fonts, node traversal, edit input,
or a production UI. The full native client, MSVC x86/x64 gates, and general native
vtable audit remain separate validation requirements.

BfListBoxNode (`0x007C31A0..0x007C331E`) is the eight-byte retail Node base
with its own descriptor, not BfNewListBoxNode. Its source path is attested by
the debug image's BfGameMenu/BfListBoxNode.cpp string. The new list-box selection
helper (`0x007C2E20`) stores the width before its data-null test and retains the
row callback's Boolean result while changing the first visible row. Cell readers
(`0x007C5090..0x007C5274`) use unsigned column and row tests. Missing cells leave
color outputs untouched and return false, zero, zero and one for image status,
image X, field064 and field068 respectively.

CullVariableNode (`0x007C9500`/`0x007C9560`) paints when either expression is
absent or both samples compare equal. It retains the second receiver across the
first callback, and unordered values cull the node. BfMultiplyColorEffect
(`0x007C9A30..0x007C9C03`) samples red, green, blue and alpha in order, replacing
each absent channel with one, then both assigns and multiplies the quad colors.
BfMultiplyColorEffect2 (`0x007C9C10..0x007C9CEC`) samples only optional alpha and
multiplies the existing quad colors. Both retain ColorEffect's 21-slot interface
and name ColorEffect as their metadata base.

BfAddSubEffectNode and BfAddSubNextEffectNode
(`0x007C9740..0x007CA38E`) retain EffectNode's storage and paint traversal while
streaming Node's next link before their data links. Both sample Go before Up,
even when Go is zero. Initialization samples the endpoint before the retained
current-value receiver, splits the difference, and computes rates without zero
guards. Delay is tested against double 0.01 before elapsed time advances. Both
Up branches add the increment. Completion captures the setter implementation
before sampling the endpoint and reloads its receiver afterward; unordered
duration comparisons also complete. The Next variant additionally dispatches a
zero-filled type-1 action event after clearing Go.

BfRectangle (`0x007C8FE0..0x007C94FE`) streams Thickness but its painter ignores
that value and the incoming clip. It submits seven texture-zero quads, including
the degenerate second shadow and final corner draw. Alpha is captured from the
input context before callbacks; borders are two units wide. Point containment
(`0x007C1B60`) accepts edges and unordered values and keeps its far-edge sums
unrounded until comparison. TranslateNode uses that helper at its original
`0x008333F1` call site.

BfEditNodeInt (`0x007AA9F0..0x007AC71A`) constructs a complete BfEditNode
before its separate integer-edit state. Its handlers operate on the latter;
the inherited BfEditData queues retain their original base-field accesses.
The property visitor bypasses BfEditNode's visitor. Character input accepts only
ASCII digits and retains the duplicate-character filter, four-character default
limit, ignored setter results and callback ordering. Numeric refresh truncates
to a signed integer, then applies the shipped minimum/maximum handling when not
focused. Cursor painting clips glyphs to the supplied bounds but leaves cursor
quads unclipped. Event 16 releases the integer focus through the existing native
Node routing seam; it adds no guessed suffix slots.

These concrete classes reuse ClassTypeDescriptor and their original eager
registrations. Individual source paths and helper names without debug-image
attestation remain marked inferred. The Node prefix and suffix limitations
above still apply.

`bf2_meme_client_helpers_check` links the production factories and bodies in
the client configuration. Content-free observers check independent counters,
factories, compiler-derived slot positions, retained receivers and setter
implementations, interpolation and unordered completion, stream refusal, locale
counts and newline state, integer edits, cell defaults, selection visibility,
texture forwarding and submitted quad geometry. Unrelated HUD suffix and
persistence collaborators abort if reached. The menu compile check also compiles
the changed map and HUD translation units; map helpers, real lexicon loading,
physical input, renderer consumption and production client startup require
separate validation. The general native vtable audit requires a configured full
client toolchain, including Clang and plugin compilation entries.
The SDK-free `bf2_native_vtable_check` and `bf2_meme_dispatch_check` targets are
also available with a dedicated-only Unix preset; they exercise native adapter
transport and saved implementation/receiver dispatch without starting an engine.
