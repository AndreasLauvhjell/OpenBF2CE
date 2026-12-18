# Shape comparison measurements

This is a structural triage sieve. Compiled mutations measure sensitivity on a
selected sample; neither equal shapes nor a high score establish behavior.
The corrected ladder and EngineTemplate constructor controls remain false alarms.

## Inputs and inventory

Engine source: `802b69f0f4721ffd8ffa6420e2b2e7d54a3b3979`.
The dedicated baseline uses the `linux-x64` preset, GNU C/C++ 11.4.0,
`RelWithDebInfo` and symbols. Extraction used Python 3.14.6 and GNU binutils
2.46.1. Both restored and saved baseline executables have the same hash.

| Input | Architecture | SHA-256 |
| --- | --- | --- |
| Original bf2 | i386 | `375142257fd35ccef948701755ec133015251664eb8bdf8b5c1ef0b95379d675` |
| Baseline bf2 | x86-64 | `abce883f93426120e04028c02a92f98944e8bd2fb62670cdd5e2b95642abc2c2` |
| Mutation set A bf2 | x86-64 | `05dfef7c0929c63c25c10b06e0956f7e6f8e9d3e747531eb142692a3453b6c1e` |


There are 48,734 original text-symbol rows and 55,940 rebuilt text symbols.
After excluding unstable names, 18,343 rows have a selected counterpart:
14,872 exact-mangling pairs and 3,471 normalized-demangled pairs.
4,862 comparisons select at least one structural or ordinary fold.

The recorded feature-definition-1 inventory and the feature-definition-2
inventory use the same original and baseline binary hashes:

| Mechanical verdict | Definition 1 | Definition 2 |
| --- | --- | --- |
| different | 16460 | 11531 |
| equal | 7002 | 5497 |
| equal_after_folding | 54 | 1187 |
| incomplete | 123 | 128 |
| ambiguous | 7459 | 1355 |
| missing | 17636 | 7780 |
| unstable_name | 0 | 21256 |
| Total | 48734 | 48734 |


All 21,256 numbered anonymous console symbols are `unstable_name`, with score
zero and unavailable components. Their numbers cannot identify commands across
builds; registration-based pairing is not implemented. None remains `different`.
This also removes unstable names formerly counted equal, missing or ambiguous,
so verdict-count changes are not a direct measure of correctness.

Structural folding follows entry/thunk targets on either image, joins referenced
`.part.N`/`.cold` fragments, and tries concrete callees identified by unique
virtual-target guards. Raw wrapper pairs remain candidates. String calls compare
through literal sets rather than string ABI construction entry points; narrow
literal-result hypotheses discard construction-only noise. Limits and selection
rules are specified in [README.md](README.md). No hand finding changes a score.

The ledger's `done` subset now contains 9,534 different, 5,383 equal,
77 equal-after-folding, 119 incomplete, 1,485 missing and 21,226 unstable-name rows.
It has no remaining ambiguous rows. Ledger completion is not a comparison proof.

## Compiled mutation sensitivity

One mutation per named function was compiled in one set: 32 functions in 12
source files. Every specified baseline function compares equal. The mutation
specification is [mutations.json](mutations.json); all hashes, exact before/after
text, component results and ranks are in [mutation-results.csv](mutation-results.csv).
The mutation executable was extracted statically and never run as a server.

Detection requires the same original symbol to change from equal (or equal after
folding) to different. Rank counts only differing rows of the complete mutant
comparison, using the normal score ordering. A miss has no differing-row rank.

| Kind | Detected / sampled | Rate |
| --- | --- | --- |
| add_to_multiply | 1/1 | 100.00% |
| call_removed | 4/4 | 100.00% |
| compare_flip | 1/4 | 25.00% |
| constant | 8/8 | 100.00% |
| divide_to_multiply | 3/3 | 100.00% |
| ignored_argument | 1/4 | 25.00% |
| multiply_to_add | 4/4 | 100.00% |
| neighbour_store | 0/4 | 0.00% |
| Overall | 22/32 | 68.75% |


The missed fraction is 10/32 (31.25%). All four neighbouring-member writes are
missed because offsets are compared only by count. Three ignored-argument
setters are missed because argument dataflow is not modeled. The detected ignored
setter loses its tick multiplication/constant and coalesces two writes into one;
it is not evidence of argument tracking. Three compare flips are missed. The
fourth changes the emitted arithmetic path count, not a modeled predicate.

All sampled numeric-operation and constant changes are detected, as are the four
removed calls. Many cases share the seconds-to-ticks idiom; the four removed calls
share one callee. This is a selected simple-function sample, not a population
accuracy estimate. A literal `2*x` to `x*x` change and swapping two calls were not
separately compiled. Other field/argument associations, compare predicates,
signedness, NaN behavior, exception behavior and runtime reach remain blind spots.

`A` = arithmetic; `F` = floating constants; `W` = written-field count;
`C` = call multiset and call order. File basenames below are expanded in the CSV.

| Function | File | Mutation | Result | Component | Rank |
| --- | --- | --- | --- | --- | --- |
| `AmmoCompTemplate::setReloadTime()` | AmmoComp.cpp | seconds * 30.0f → seconds + 30.0f | detected | A | 3233 |
| `AmmoCompTemplate::setExtraReloadTimeFirst()` | AmmoComp.cpp | seconds * 30.0f → seconds + 30.0f | detected | A | 3230 |
| `AmmoCompTemplate::setExtraReloadTimeLast()` | AmmoComp.cpp | seconds * 30.0f → seconds + 30.0f | detected | A | 3231 |
| `AmmoCompTemplate::setMinimumTimeToReload()` | AmmoComp.cpp | seconds * 30.0f → seconds + 30.0f | detected | A | 3232 |
| `AmmoComp::getAcceptDelay()` | AmmoComp.cpp | getMinimumTimeUntilReload() + m_template → getMinimumTimeUntilReload() * m_template | detected | A | 772 |
| `BoneAnimation::setLength()` | BoneAnimation.cpp | 1.0f / length_ → 1.0f * length_ | detected | F,A | 35 |
| `ReplenishingAmmoCompTemplate::setAbilityDrain()` | ReplenishingAmmoComp.cpp | value / 30.0f → value * 30.0f | detected | A | 792 |
| `ReplenishingAmmoCompTemplate::setAbilityStrength()` | ReplenishingAmmoComp.cpp | value / 30.0f → value * 30.0f | detected | A | 793 |
| `DefaultZoomCompTemplate::setZoomDelay()` | DefaultZoomComp.cpp | value * 30.0f → value * 60.0f | detected | F | 1968 |
| `DefaultZoomCompTemplate::setChangeFovDelay()` | DefaultZoomComp.cpp | value * 30.0f → value * 60.0f | detected | F | 1967 |
| `ThrownFireCompTemplate::setFireLaunchDelaySoft()` | ThrownFireComp.cpp | value * 30.0f → value * 60.0f | detected | F | 2069 |
| `ThrownFireCompTemplate::setShowWeaponAfterReloadDelay()` | ThrownFireComp.cpp | value * 30.0f → value * 60.0f | detected | F | 2071 |
| `ThrownFireCompTemplate::setPullbackTime()` | ThrownFireComp.cpp | value * 30.0f → value * 60.0f | detected | F | 2070 |
| `ThrownFireCompTemplate::setTimeToReachMaxStrengthSlow()` | ThrownFireComp.cpp | value * 30.0f → value * 60.0f | detected | F | 4923 |
| `LPFireCompTemplate::setRadioMessageDelay()` | LPFireComp.cpp | seconds * 30.0f → seconds * 60.0f | detected | F | 2022 |
| `SeekClosestTargetCompTemplate::setMaxAngleLock()` | SeekClosestTargetComp.cpp | degrees * 0.01745329238474369049f → degrees * 0.03490658476948738098f | detected | F | 2051 |
| `EngineTemplate::setMaxAngleOfAttack()` | EngineTemplate.cpp | m_maxAngleOfAttack = v → m_defaultAngleOfAttack = v | missed | — | — |
| `EngineTemplate::setDefaultAngleOfAttack()` | EngineTemplate.cpp | m_defaultAngleOfAttack = v → m_maxAngleOfAttack = v | missed | — | — |
| `EngineTemplate::setHorizontalSpeedMagnifier()` | EngineTemplate.cpp | m_horizontalSpeedMagnifier = v → m_maxAngleOfAttack = v | missed | — | — |
| `EngineTemplate::setPureRotational()` | EngineTemplate.cpp | m_pureRotational = v → m_accumulate = v | missed | — | — |
| `EngineTemplate::setPropRotAxis()` | EngineTemplate.cpp | m_propRotAxis = v → m_propRotAxis = 0 | missed | — | — |
| `Vote::setMajority()` | Vote.cpp | m_majority = majority → m_majority = 0.0f | missed | — | — |
| `SingleFireCompTemplate::setShowWeaponAfterReloadDelay()` | SingleFireComp.cpp | WAShow, value → WAShow, 0.0f | missed | — | — |
| `LPTargetCompTemplate::setUpdateInterval()` | LPTargetComp.cpp | m_updateInterval = seconds;     m_updateIntervalTicks = static_cast<int>(seconds * 30.0f); → m_updateInterval = 0.0f;     m_updateIntervalTicks = 0; | detected | F,A,W | 29 |
| `EngineTemplate::setEngineType()` | EngineTemplate.cpp | <= 0xC3u → > 0xC3u | missed | — | — |
| `Vote::voteInProgress()` | Vote.cpp | m_endTime > now → m_endTime < now | missed | — | — |
| `ThrownFireComp::getAcceptDelay()` | ThrownFireComp.cpp | delay <= m_thrownTemplate → delay > m_thrownTemplate | detected | A | 5243 |
| `GenericProjectileTemplate::getMinDamage()` | GenericProjectileTemplate.cpp | m_minDamage == -1.0f → m_minDamage != -1.0f | missed | — | — |
| `SingleFireCompTemplate::setDropWeaponAfterFiringDelay()` | SingleFireComp.cpp | remove addWeaponTimeEvent call | detected | C | 6267 |
| `SingleFireCompTemplate::setHideWeaponAfterFiringDelay()` | SingleFireComp.cpp | remove addWeaponTimeEvent call | detected | C | 6269 |
| `SingleFireCompTemplate::setHideWeaponAfterReloadDelay()` | SingleFireComp.cpp | remove addWeaponTimeEvent call | detected | C | 6270 |
| `SingleFireCompTemplate::setDropWeaponAfterReloadDelay()` | SingleFireComp.cpp | remove addWeaponTimeEvent call | detected | C | 6268 |


The build completed with exit 0. Its executable was copied before restoration.
Each of the 12 files was restored with scoped `git checkout -- <files>` using a
private index, then checked against its pre-mutation SHA-256. The normal shared
index was read-only in this environment. A build after restoration returned 0
and reproduced the baseline binary hash exactly. `git diff --exit-code -- Code`
returns 0. Final short status contains only:

```text
?? docs/tracks/bf2/function-shapes.csv
?? tools/shape/
```

## Corrected-function controls

Six historical source assertions pass: ladder step+step replaces the step square;
EngineTemplate uses propeller default 100 rather than 500 and inertia literal
`0x4144051F`. No historical objects were built; the compiled mutation measurement
above supplies the sensitivity sample instead.

| Function | ELF | Verdict | Score | Rank |
| --- | --- | --- | --- | --- |
| LadderContainer::updateClimbAnimation() | 0x0818bde0 | different | 25.6602 | 1384 |
| EngineTemplate::EngineTemplate() | 0x082a4130 | different | 17.6727 | 4085 |
| EngineTemplate::EngineTemplate() | 0x082a3ce0 | different | 17.6727 | 4086 |


The ladder's large `.part.0` is now folded. GCC's intrinsic floor expansion,
FP-bit materialization and call/branch differences still flag it. Both
EngineTemplate variants retain constructor/OverTimeDistribution inlining,
exception cleanup, packed stores, typed-versus-candidate FP bits and uncertain
receiver-field counts. The source corrections are retained; no function-specific
whitelist masks these false alarms. `check_known.py --require-acceptance` returns
1; source assertions pass, current-control acceptance fails (3/3 rows flagged).

## Instruction and source observations

The 60 highest-scored differing rows outside the 60 retained observations were
read against source and bounded original/rebuilt disassembly. The original 60
CSV records are preserved byte for byte, with 60 appended records. All 120
observations match both binary hashes. Constructor/thunk aliases remain separate
symbol rows and are not independent examples.

The added sample has 54 build artifacts (90%), six real-difference symbol rows
(10%) and zero undetermined rows. Two of those differences are intentional
bone-staging diagnostics, and the reload-percent method appears with its thunk.
Residual compiler/STL noise therefore still dominates this ranked sample.

| Rank | Function | Original ELF | Verdict | Observation |
| --- | --- | --- | --- | --- |
| 23 | `maya::AwPoint::cartesianSub()` | 0x08359620 | build artifact | Source copies/cartesianizes both operands then subtracts xyz, as ELF 0x0835964E/0x08359687/0x08359697..A0. Native inlines cartesianize; NDEBUG removes its assert(w != 0). |
| 24 | `SquadManager::SquadManager()` | 0x0811c140 | build artifact | Same 15/10/20 delays and ten squad names, creating team 1 then team 2 for each. Native string construction, embedded map sentinel and packed stores differ; constructor variants alias. |
| 25 | `SquadManager::SquadManager()` | 0x0811c070 | build artifact | Same 15/10/20 delays and ten squad names, creating team 1 then team 2 for each. Native string construction, embedded map sentinel and packed stores differ; constructor variants alias. |
| 26 | `maya::AwPoint::cartesianize()` | 0x083597a0 | build artifact | Same w != 1 reciprocal and xyz products. ELF calls __assert_fail for w == 0 at 0x08359812; native NDEBUG removes the source assertion. Precision and exception behavior were not executed. |
| 27 | `ModuleGame::getSingletonList()` | 0x087ab1c0 | build artifact | Dedicated image registers only ModInfo with priority 2 on both sides. Native vector/string insertion differs from the retail STL; client-only registrations are compiled out. |
| 28 | `TrueRandom::random()` | 0x083af640 | build artifact | Same loop between(0,255) per byte. Native inlines between, random and lazy init, exposing rand/time/srand, scale constants and multiplication; ordinary folding is only one level. |
| 29 | `ai::BFTerrain::getPrimaryWorldMaxX()` | 0x0840c4a0 | build artifact | Same primary-heightmap high X lookup, ceil and integer conversion. Native expands ceil into SSE masks, comparisons and arithmetic; retail calls libm. |
| 30 | `ai::BFTerrain::getPrimaryWorldMaxZ()` | 0x0840c4e0 | build artifact | Same primary-heightmap high Z lookup, ceil and integer conversion. Native expands ceil into SSE masks, comparisons and arithmetic; retail calls libm. |
| 31 | `ai::BFTerrain::getPrimaryWorldMinX()` | 0x0840c420 | build artifact | Same primary-heightmap low X lookup, floor and integer conversion. Native expands floor into SSE masks, comparisons and arithmetic; retail calls libm. |
| 32 | `ai::BFTerrain::getPrimaryWorldMinZ()` | 0x0840c460 | build artifact | Same primary-heightmap low Z lookup, floor and integer conversion. Native expands floor into SSE masks, comparisons and arithmetic; retail calls libm. |
| 33 | `SideTrigger::update()` | 0x08354220 | build artifact | Same movement/rate X selection, optional fabs and virtual range gate before Trigger::update. Native guards and inlines MovementTrigger::isWithinRange; fabs uses a mask. |
| 34 | `ThrownFireComp::disable()` | 0x0826f710 | build artifact | Same virtual reset call; native speculatively inlines ThrownFireComp::reset and retains the fallback. Interface-slot numbering and field-count provenance differ; ELF thunk forwards to 0x0826F710. |
| 35 | `non-virtual thunk to ThrownFireComp::disable()` | 0x08270b40 | build artifact | Same virtual reset call; native speculatively inlines ThrownFireComp::reset and retains the fallback. Interface-slot numbering and field-count provenance differ; ELF thunk forwards to 0x0826F710. |
| 36 | `BF2Engine::loadAI()` | 0x08139d70 | build artifact | Same UseAI boolGet(false) gate then BF2EngineSetup::initAI. Native SSO string construction and stack protection change calls, constants and field provenance. |
| 37 | `Soldier::getLowestVisiblePosition()` | 0x081b7d10 | build artifact | Same ragdoll dispatch or absolute-position fallback with Y minus 1. Native uses aggregate return registers and subtraction instead of x87 add(-1); source is in SoldierAnimation.cpp. |
| 38 | `GrapplingHookRope::applyForces()` | 0x081786a0 | real difference | ELF 0x081786D6..DF only adds m_gravity.y to force.y. Source also adds +0 to force.x/z; native 0x640A5B/0x640A77 emits ADDSS. Negative zero in X/Z becomes positive zero under round-to-nearest instead of remaining unchanged. Gameplay reach was not exercised. |
| 39 | `Zipline::Zipline()` | 0x081cde90 | build artifact | Same Zipline defaults, 2.0 height and updateFlags(0x1900,0). Retail list allocation/environment/mutex paths disappear with the native embedded sentinel; native stores coalesce. |
| 40 | `GenericFireArm::busyExcept()` | 0x08252df0 | build artifact | Same deploy gate, ordered ammo/fire/zoom/animation busy tests excluding the argument, then heat query only without an excluded component. Native speculatively inlines getHasHeat/getHeat across two levels. |
| 41 | `ai::AIObjectPhysical::getSmallestRadius()` | 0x0841a250 | build artifact | Same local-box dirty test, calcRadius and radius-from-centre result. Native inlines the large radius calculation; ordinary folding cannot reproduce its optimized receiver/branch counts. |
| 42 | `SoldierResponsePhysics::checkVsTerrain()` | 0x08379f10 | build artifact | Same internal_checkVsTerrain(dt,1) wrapper. Native exposes enabled/virtual-state gates and tails into the large internal .part.0; its parent is a different function, outside same-parent outline expansion. |
| 43 | `CombatAreaManager::CombatAreaManager()` | 0x08124920 | build artifact | Same 10-second/20-damage defaults, timer entries (0,10)/(2,10), and first-instance publication. Native map sentinels, emplace and packed fields replace retail allocations/inserts. |
| 44 | `MapList::isCurrentEntryPlasma()` | 0x08063290 | build artifact | Same entry/null checks, ModInfo lookup and plasma-byte result. Native inlines map entry/accessor logic; string and deque implementations change the shape. |
| 45 | `ServerVoteManager::calcVotesNeeded()` | 0x08129830 | build artifact | Same voter count times majority then ceil/int result. Native expands ceil into SSE and uses binary64 evaluation; precision-boundary behavior was not exercised. |
| 46 | `Bundle::adjustLength()` | 0x0833adc0 | build artifact | Same maximum loaded-animation end/event time and empty-animation early return. Native MAXSS replaces x87 compare/conditional move; this coarse histogram does not model MAXSS. |
| 47 | `ThrownFireComp::exit()` | 0x0826f670 | build artifact | Same owner-player gate, fire-state > 2 test and virtual reset. Native reset inlining and native interface-slot numbering change the shape; ELF thunk forwards to 0x0826F670. |
| 48 | `BF2Engine::getAverageFPS()` | 0x08137ae0 | build artifact | Same float accumulation, size division, epsilon fallback and floor(1/average+0.5). Native inlines accumulation/floor and size conversion; numerical boundary cases were not exercised. |
| 49 | `ai::AITemplatePhysical::initFromObject()` | 0x0841a9c0 | build artifact | Same precache/initialized gates, ancestor armor, mass/radius lookups, fixed volume 1 and usedByAi flag. Native eliminates unused local box-size subtraction; source retains it. Virtual-slot/type provenance also differs. |
| 50 | `ThrownFireComp::fireComplete()` | 0x0826f7a0 | build artifact | Same FireComp::fireComplete then virtual reset. Native speculatively inlines reset and retains fallback; native interface slots and receiver-adjusting thunk differ. |
| 51 | `non-virtual thunk to ThrownFireComp::fireComplete()` | 0x08270b60 | build artifact | Same FireComp::fireComplete then virtual reset. Native speculatively inlines reset and retains fallback; native interface slots and receiver-adjusting thunk differ. |
| 52 | `BundleTemplate::TemplateInfo::TemplateInfo()` | 0x081d7b00 | build artifact | Same template-name copy, null weak target, input -1, identity transform and false flag. Native packed stores/string implementation remove the scalar identity loop; constructor variants alias. |
| 53 | `BundleTemplate::TemplateInfo::TemplateInfo()` | 0x081d7a90 | build artifact | Same template-name copy, null weak target, input -1, identity transform and false flag. Native packed stores/string implementation remove the scalar identity loop; constructor variants alias. |
| 55 | `PreDestinedFollowComp::followTarget()` | 0x08298120 | build artifact | Source retains the ELF ballistic locals and virtual calls, but locals are discarded in the dedicated image and native optimization removes their arithmetic. Debug-point list internals and getter-vs-global access also differ; no gameplay equivalence is claimed. |
| 56 | `io::ControlMap::ControlMap()` | 0x08490780 | build artifact | Same input sensitivities, four axis scales, empty remap maps/vector and intentionally uninitialized ID. Native embedded sentinels and packed stores replace retail allocator/reset paths; constructor variants alias. |
| 57 | `LocalBoundingBox::getMajorAxis()` | 0x083b31f0 | build artifact | Same dirty calcRadius then largest-size-axis selection. Native inlines the large radius body and duplicates the small axis tail; ordinary folding cannot match optimized counts. |
| 58 | `GrapplingHookRope::GrapplingHookRope()` | 0x081775d0 | build artifact | Same rope defaults and updateFlags(0x3000,0). Native embedded list sentinel, coalesced scalar/packed stores and cleanup differ from retail allocation/stores. |
| 59 | `io::ControlMap::ControlMap()` | 0x084909b0 | build artifact | Same input sensitivities, four axis scales, empty remap maps/vector and intentionally uninitialized ID. Native embedded sentinels and packed stores replace retail allocator/reset paths; constructor variants alias. |
| 60 | `ai::AIPlayer::AIPlayer()` | 0x083fbfd0 | build artifact | Same unattached player fields and lazy shared identity matrix with repeated diagonal stores. Native jumps to a helper named for the pointer-taking constructor, coalescing identity initialization; it is not a same-parent clone. |
| 61 | `ai::AIPlayer::AIPlayer()` | 0x083fbe00 | build artifact | Same unattached player fields and lazy shared identity matrix with repeated diagonal stores. Native jumps to a helper named for the pointer-taking constructor, coalescing identity initialization; it is not a same-parent clone. |
| 62 | `AmmoComp::getTotalReloadTimeLeftInPercent()` | 0x08257c80 | real difference | ELF 0x08257C96 computes the ratio before the auto-reload test, zero-extends tick differences and each denominator operand for x87 conversion, then reads the tick again and uses unsigned FCMOVNB at 0x08257CFB. Source gates first, compares signed endTick, sums denominator integers before conversion and reads ticks in reversed roles; native uses JGE/ADD/CVTSI2SS. Signed/wrap and large-sum behavior differs; gameplay significance is untested. |
| 63 | `non-virtual thunk to AmmoComp::getTotalReloadTimeLeftInPercent()` | 0x08258e50 | real difference | ELF 0x08257C96 computes the ratio before the auto-reload test, zero-extends tick differences and each denominator operand for x87 conversion, then reads the tick again and uses unsigned FCMOVNB at 0x08257CFB. Source gates first, compares signed endTick, sums denominator integers before conversion and reads ticks in reversed roles; native uses JGE/ADD/CVTSI2SS. Signed/wrap and large-sum behavior differs; gameplay significance is untested. ELF thunk forwards to 0x08257C80; native thunk contains the changed body. |
| 64 | `MMCell::MMCell()` | 0x0810da70 | build artifact | Same three empty maps and -1 damage modifier. Native embedded sentinels and packed stores replace retail allocations; complete-object constructor variant of 0x0810D8F0. |
| 65 | `EventManager::EventManager()` | 0x083c35b0 | build artifact | Same event defaults, twelve empty category maps and null handlers. Native embedded sentinels replace retail allocator loop; constructor variant of 0x083C3450. |
| 67 | `Skeleton::applySimpleAnimationStage()` | 0x0834df10 | real difference | Native adds the documented bone-staging-index diagnostic for bone IDs above 255 before indexing staging storage; ELF indexes without that guard. The source marks its aborting boundary [TEMP] with RETIRE-WHEN bone-staging-index. Native also lowers stage shifting to memmove; no new accidental regression is inferred from the intentional diagnostic. |
| 68 | `LightSource::getProjectorMask()` | 0x082b17f0 | build artifact | Same root armor/template-mask selection, 10.0 hit-point thresholds and Vec4 result. Native speculatively inlines template getters and returns aggregate registers instead of a hidden output pointer. |
| 69 | `Skeleton::applyBlendedAnimationStage()` | 0x0834dcd0 | real difference | Native adds the documented bone-staging-index diagnostic for bone IDs above 255 before indexing staging storage; ELF indexes without that guard. The source marks its aborting boundary [TEMP] with RETIRE-WHEN bone-staging-index. Native also lowers stage shifting to memmove; no new accidental regression is inferred from the intentional diagnostic. |
| 70 | `gcd_init()` | 0x084bd5c0 | build artifact | Supplied GameSpy source keeps availability/socket guards, startup/bind/getsockname, default hostname and common init. Native specializes get_sockaddrin, inlines socket setup and local string copy, and tail-calls common init. No third-party implementation was recovered. |
| 71 | `Skeleton::applyAnimation()` | 0x0834de10 | build artifact | Same positive-weight gate, clamp at 1 and appended animation stage. Native vector push/reallocation and packed stage stores replace retail resize/fill-insert plus field writes. Unread single-stage fields are zeroed in source; NaN/exception behavior is untested. |
| 72 | `ArmorGLComp::addColObject()` | 0x0821bc20 | real difference | ELF subtracts each old weight from 1, clamps at zero (0x0821BC52..58), and advances head if incremented tail reaches head (0x0821BC6B..7C). Source computes 1-sum without clamp and never advances head. With head 0/tail 15, inserting sets both to 0 and makes the reconstructed list appear empty; retail advances head to 1. No fix was made. |
| 73 | `ai::WeaponTemplate::WeaponTemplate()` | 0x08423740 | build artifact | Same weapon defaults, checked strength-array allocation and zero initialization. Native outlines checkPointer, packs fields, adds compiler array-size checks and uses memset; constructor variants alias. |
| 74 | `ai::WeaponTemplate::WeaponTemplate()` | 0x08423570 | build artifact | Same weapon defaults, checked strength-array allocation and zero initialization. Native outlines checkPointer, packs fields, adds compiler array-size checks and uses memset; constructor variants alias. |
| 75 | `MaterialManager::MaterialManager()` | 0x0810e540 | build artifact | Same material IDs 10001, damage scales and 10000 null hash buckets. Native embedded map sentinel and memset replace retail sentinel allocation and zero loop; bucket width changes with pointers. |
| 76 | `MaterialManager::MaterialManager()` | 0x0810e480 | build artifact | Same material IDs 10001, damage scales and 10000 null hash buckets. Native embedded map sentinel and memset replace retail sentinel allocation and zero loop; bucket width changes with pointers. |
| 77 | `Skeleton::applyAnimations()` | 0x0834dbd0 | build artifact | Same positive-weight gate, clamp at 1 and appended animation stage. Native vector push/reallocation and packed stage stores replace retail resize/fill-insert plus field writes. Unread single-stage fields are zeroed in source; NaN/exception behavior is untested. |
| 78 | `io::FileChangeManager::create()` | 0x084fd820 | build artifact | Same aggregation refusal, allocation/constructor, queryInterface and release-on-failure. Native inlines the constructor/interface tests, exposing map initialization and 0.1 delay; retail calls them. No allocation behavior was recovered. |
| 79 | `operator<< <float>(running_average<float>)` | 0x08146490 | build artifact | Same name/mean/min/max output format. ELF accumulate helper at 0x0813A8E0 uses an unspilled x87 sum; source explicitly preserves a native extended sum. Native inlines the loops and uses modern ostream insertion entry points. Floating environment and formatting boundaries were not exercised. |
| 80 | `ObjectManager::addChildrenRend()` | 0x08316320 | build artifact | Same initial bounds gate, root append, collision-box expansion and flagged child recursion. Native calls named bounds helpers where retail inlines them, and uses modern vector reallocation/stack protection; original tests collision LOD equal to 1 while native bool lowering tests nonzero. Noncanonical bool results are unverified. |
| 81 | `BspV8::copyCollidingFaces()` | 0x083959c0 | build artifact | Same query-stamp skip, ordered xyz facing dot product/filter, result append and stamp update. Native vector insertion, stack protection and pointer-width indexing change calls, branches and candidate fields; numerical boundary cases are untested. |
| 82 | `ThrownFireComp::ThrownFireComp()` | 0x0826ef40 | build artifact | Same FireComp base, strength 1, zero state/ticks, identity origin and template pointer. Native copies Mat4::getIdentity using packed stores rather than the retail scalar identity loop; constructor variants alias. |
| 83 | `ThrownFireComp::ThrownFireComp()` | 0x0826ee80 | build artifact | Same FireComp base, strength 1, zero state/ticks, identity origin and template pointer. Native copies Mat4::getIdentity using packed stores rather than the retail scalar identity loop; constructor variants alias. |
| 84 | `Kit::Kit()` | 0x08183bb0 | build artifact | Same Item base, empty maps, ability-restore sentinel and geometry/template defaults. Native embedded map sentinels and packed stores remove retail allocator/environment/mutex branches. NaN sentinel selection is retained. |


The retained concrete findings remain listed in [reviews.csv](reviews.csv):

- DestroyableObjectNetworkable::init, `0x08232540`: ELF `0x082325C7` converts
  ceil to integer and `0x082325CB` stores integer bits; source stores float ceil.
  For 100 HP the words differ: `0x00000064` versus `0x42C80000`.
- AreaObject::addAbsolutePoint, `0x0816B0C0`: ELF `0x0816B0EF`/`0x0816B0F4`
  subtract coordinates from +0; source unary minus flips sign bits. Positive-zero
  input differs under round-to-nearest.
- GhostManager::processReceivedPacket, `0x08098780`: the dedicated build refuses
  client ghost blocks instead of decoding/applying them. This is the documented
  intentional [retail fix](../../docs/retail-fixes.md#the-dedicated-server-rejects-ghost-updates-sent-by-a-client).
- DeviationComp constructors, `0x0825C2B0`/`0x0825C340`: explicit ELF +0 after
  Random::getNormal is absent from source; significance on reachable generator
  outputs remains undetermined. The excluded collision binding remains undetermined.

The added accidental differences are the X/Z zero additions in rope force,
reload-percent signedness/evaluation order, and ArmorGLComp's missing clamp/head
advance. No engine fix was made. Reachability/gameplay significance and relevant
numeric boundary inputs require separate validation. The existing
`bone-staging-index` diagnostic boundary remains in place; no engine frontier
was resolved, introduced or retired.

## Commands and outcomes

Build helper requests were serialized and their `.done` files read:

```text
shape-mut-a.req:       build bf2 bf2_ragdoll_debug_0_check
                      exit 0; compiled mutation set, executable saved
shape-restored-a.req:  build bf2 bf2_ragdoll_debug_0_check
                      exit 0; no work, still mutation state; not restoration proof
shape-restored-b.req:  build bf2 bf2_ragdoll_debug_0_check
                      exit 0; after restoration, baseline hash reproduced
shape-client-check-a.req:
  run out/build/linux-x64/Code/Tests/ragdoll_debug/bf2_ragdoll_debug_0_check
  exit 0; ragdoll debug DEDICATED=0: 0 failures
```

The source mutations were applied with `python3 tools/shape/mutate.py apply`.
Restoration used `python3 tools/shape/mutate.py restore` with a private Git index.
See [README.md](README.md#sensitivity-measurements) for the complete copy/build/
restore sequence and prerequisites. Reproduction/check commands are:

```sh
python3 -m unittest discover -s tools/shape
python3 tools/shape/shape.py --original <original> --rebuilt <rebuilt>
python3 tools/shape/shape.py --original <original> --rebuilt <rebuilt> --check
python3 tools/shape/measure.py --original <original> --baseline out/shape/mutants/baseline/bf2 --mutant out/shape/mutants/set-a/bf2
python3 tools/shape/check_known.py --require-acceptance
python3 tools/shape/shape.py --original <original> --rebuilt <original> --reviews out/shape/no-observations.csv --output out/shape/self-v2.csv
python3 tools/macos/raw_slot_scan.py
```

35 unit tests pass. `shape.py --check` returns 0. The original-versus-original
run returns 0 with zero differences: 21,448 equal, 2,524 incomplete,
3,506 ambiguous and 21,256 unstable-name rows. The raw-slot scan reports 150
sites and 0 errors. Python syntax compilation also passes for the CLI
scripts. The known-control acceptance exit 1 is the documented exception above.

Extraction executes these command forms, never either image:

```text
nm -n -S --defined-only IMAGE
c++filt
objdump -d -w -C -Mintel --no-show-raw-insn IMAGE
objdump -d -w -C -Mintel --no-show-raw-insn --start-address=START --stop-address=END IMAGE
```

`c++filt` receives mangled names on stdin. START/END are symbol extents; the
observation table identifies the original entries. Additional reads include
`0x0813A8E0..0x0813A910`, the unspilled accumulation helper. Corrected Ghidra
exports from the exact ia-32 server were read with `fn.sh` at `08257c80`,
`081786a0`, `0818bde0`, `0821bc20`, `0834de10` and `0834dbd0`. No REA image
was imported, and no original project or image was changed.

No production server was run. Networking, game content, joins, map changes,
shutdown/rebind, Windows/macOS builds and Windows binary contracts are unverified.
No image placement, build manifest, engine header or binding was changed.
Memory tracking, FalconDevice, PunkBuster, the collision binding, input-map parser,
frame-interpolator members and stopped gameplay functions were excluded from
recovery and left untouched. Supplied third-party source was used as reference;
no third-party implementation was reconstructed. All lasting files are under
`tools/shape/` or the generated `docs/tracks/bf2/function-shapes.csv`.

CSV readers should set `csv.field_size_limit(32 * 1024 * 1024)` for large JSON cells.
