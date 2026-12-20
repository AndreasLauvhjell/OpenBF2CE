# List linkage and deque positions

This review uses the original ia-32 Linux `bf2` and `libaidll.so` instructions.
The generated insertion/removal tables distinguish retail position evidence from
typed source pairing. An unknown source alias, hidden helper or unmapped call
site remains unresolved. A matching direction alone is insufficient.

[Every changed verdict](list-pairing-verdict-changes.csv) is recorded against the
committed insertion audit at `5655056d` (unchanged in the starting `74843bc1`
tree): 418 insertion rows and 117 erasure rows. These are reductions in what the
source comparison proves, not newly discovered wrong-end operations. The
generated tables retain the unchanged retail position evidence.

Insertion totals are 2,495 agree, 431 unresolved, zero disagreements, 57 with no
list operation in the tree and 65 functions absent from the tree. Erasure totals
are 19 agree, 121 unresolved, zero disagreements, three with no list operation
and 27 functions absent. Pairing uses the owner's fields and enclosing globals,
respects local/parameter shadowing, and checks that reviewed lines belong to the
selected function. The linkage inventory has 18 transfer candidates, three
reverse candidates, five ordinary sort callers and one predicate-sort caller.

`list-linkage-inventory.csv` adds six-store `_M_transfer` motifs, two-store
reverse motifs and named list sort callers, including `sort<Pred>`. The scan is
bounded to functions with list symbols in their name or calls, and motifs remain
candidates until reviewed. It does not establish coverage of arbitrary optimized
link manipulations without such a symbol.

| Retail site | Source operation | Conclusion |
| --- | --- | --- |
| libaidll `1CCD41..1CCD7A`, `PrettyPrinter::getLinesRecursive` | `PrettyPrinter.cpp:263`, `lines.splice(lines.end(), childLines)` | The six stores detach the child's full range and link it before the destination header: append. No allocation. |
| `PrettyPrinter::getDepthsRecursive` and `getSpecialInfosRecursive` | `PrettyPrinter.cpp:282/301`, corresponding splice at end | The same six-store motif inventories these separately. |
| libaidll `32B0A0..32B0AE`, `SAI::categoryDistributeDefence` | `SAI.cpp:2419`, `squares.reverse()` | Swap next/prev on every node including the header, then follow the old next link. |
| libaidll `32B196..32B1A4`, same function | `SAI.cpp:2447`, `squares.reverse()` | The second reverse uses the same loop. |
| bf2 `8326F10`, `PortalManager::update(float)` | Predicate list sort | Calls `list<PortalCollision*>::sort<PortalCollisionPred>`, not the no-predicate specialization. The inventory records the full callee symbol. |
| libaidll `19AF03`, `19AF4D`, `BotSenses::updateSeeing` | `BotSenses.cpp`, erase and insert at end | Retail erases current, constructs `(now, object)`, then inserts at the header. The tree now does the same. `19AF7A..19B021` updates the iterator via map `operator[]`; only discard/forget arms erase the key. The termination comparison retains the saved node identity without reading an invalidated C++ iterator. |

The `GameEventManager::transmit` calls at `808EE92` and `808F17C` append to the
fresh/resend batch at source lines 241/280. Calls `808EFFC` and `808F2A3` instead
copy `EventSaveQueueEntry::events` inside `m_inFlightBlocks.push_back(entry)` at
257/293. The analogous `808F63D` is the implicit list copy inside the resend
deque entry. Fingerprinted reviews name these copies explicitly.

The BotSenses sight list now has a per-list LIFO node allocator. This is a
`[CHOSEN, not recovered]` native-library choice that preserves the original
erase/insert calls and saved-node test. GCC 3.3's default size-class allocator
reuses the last freed node. The MSVC list in AIDLL.dll uses the same stop test
at `10109DA4`, erases through `100B6790 -> 10023B90 -> Memory.dll::bf_free`,
and allocates 24 bytes through `10105810 -> 10023B50 -> bf_malloc`.
Memory.dll's `bf_malloc` (`10001F10`) pools main-thread requests through 88 bytes.
Free (`10001940`) pushes onto the block's own 1 MB chunk; `10001987` promotes that
chunk only when it was full. Allocation (`10001D00`) pops from the head chunk.
A freed block in a non-head, non-full chunk therefore need not be reused: Windows'
stop test depends on heap state. The native allocator matches the ELF and Windows'
immediate-reuse case; it does not reproduce all Windows heap states.
Pass 14 also changed `m_hearingMemCheckQueue` from the default-allocator list to
`HearingList`, sharing the sensing allocator type but owning an independent pool.
Hearing is bounded by the count saved at entry (`updateHearing`, ELF `19BE60`),
so its termination does not depend on node identity or immediate reuse.
Rebound allocators share that list's storage; copied lists get independent pools.
Cached nodes are released when their owning pool is destroyed.

`bf2_bot_senses_list_0_check` and `_1_check` use the production list type.
Lists of 2, 3, 7 and 31 kept records, starting at `begin()`, visit every record
exactly once and terminate without a time limit. They also check immediate
node reuse, independent copied-list pools and clear/reuse. These are scheduling
checks, not executions of sight rays or the full AI update. Retail saves the
cursor before wrapping (`19A323..19A38A`): a multi-record initial end cursor and
a live singleton cursor remain dependent on the time slice. A singleton starting
at end stops after its single record. Starting partway through a list can stop
when the moved start node is encountered before every original record is visited.
The allocator does not change those observed edge cases.

The [18 transfer candidates](list-node-reuse-audit.csv) were inspected individually.
Fifteen are list sort/merge transfers in five specializations;
the remaining three splice PrettyPrinter child lists. None erases a node and
uses its saved address after a new allocation. The related callers use end
sentinels, separate child-container iterators or numeric indices. BotSenses
hearing uses an initial count. No second dependency of this kind was found in
this transfer inventory; it did not audit the erase-plus-insert functions and does not establish an exhaustive optimized
link-manipulation scan.

GCC 3.3 `list::sort` allocates temporary list headers (for example libaidll
`1AD156` and `1AD178`). The transfers themselves neither free nor reallocate
payload nodes; describing the entire sort as allocation-free was incorrect.

The [erase-plus-insert audit](list-erase-insert-audit.csv) scans direct calls that
erase and insert the same list element type in one libaidll engine function. It
finds 31 functions including the already known sight loop, hence 30 other
candidates. Each row records exact call sites and the limits of its review.
Count bounds, distinct lists and insertion before erasure explain many cases;
call-window agreement does not establish a whole-function alias proof.
`GTSDataOptimiser::threeToTwoMerge` (`2F7650`),
`AIStrategicArea::getDistances` (`33AAC0`), `Opening::spot` (`367AA0`) and
`Opening::spotAll` (`367EE0`) retain explicit unresolved whole-function verdicts.

`BotManager::action` (`3DD580`) has a different dependency: `3DD8D7` loads the
saved scheduling iterator, `3DD8DA` reads its payload at +8 even when it denotes
end, and `3DD8DD` compares payload values. Insertion at `3DD91E` precedes erasure
at `3DD951`, so immediate reuse of that erased node is not the issue. The retail
header has an uninitialized payload; dereferencing native `std::list::end()` is
undefined. A native compatibility contract remains open. This review changes
neither that loop nor the sentinel value and supplies no fabricated replacement.

The box-mesh topology helper is `appendBoxTopology`: its twelve face appends
operate on `Mesh::faces`, a list of triples; the caller's vertex appends operate
on a vector. Behaviour-pattern helpers similarly delegate through `newVariable`
and `BAPContext::addVariable`, or through `burstFinished`. Their unresolved rows
name the helpers instead of claiming that a different container proves agreement.

`OldConsole::handleCommand` at bf2 `84403B8` has no corresponding list operation
in the tree. Its `vector<BranchState>` stack cannot account for retail's
while-loop line recording. The console recovery itself is outside this change.

## MapList deque arithmetic

The three inspected insertion positions agree with `Game/MapList.cpp`; no source
change is needed. The ELF's deque element is 12 bytes and its block holds 42
elements. The reciprocal multiply after dividing a pointer difference by four
computes division by three, hence an element index. Crossing a block uses signed
floor division by 42, then rebases the cursor at the new block plus 12 times the
remaining element offset.

| Function | Index evidence | Insert / removal |
| --- | --- | --- |
| `moveDown`, `8062A30` | `8062ABE` computes `index + 2`; `8062AE1..8062AF8` adds the starting block offset | `8062B36` inserts at `begin + index + 2`; `8062B49` removes `index` with override false. |
| `moveUp`, `8062BB0` | `8062C04` computes `index - 1`; `8062C0D..8062C2B` forms that iterator | `8062C64` inserts there; `8062C6E..8062C7C` removes `index + 1` with override false. |
| `insertEntry`, `8062830` | `80628E5..806290C` uses the supplied `idx` without a ±1 adjustment | `8062972` inserts at `begin + idx`; `806299C..80629A5` advances the selection when `idx <= current`. |

The move paths insert before calling `removeEntry`, preserve its permission and
dirty-notification behavior, and return true without testing its result. This
review does not replace that sequence with a swap or change boundary guards.
