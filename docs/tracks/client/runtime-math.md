# Client runtime math

The [call-site table](runtime-math-call-sites.csv) records static calls and tail transfers
to the requested MSVCR71 intrinsic helpers in the two client images. Import jumps are
resolved through each image's PE import table; `_ftol2` is linked locally and was identified
by its complete conversion body, at BF2.exe `0x0083D84C` and RendDX9.dll `0x101C45A4`.
The import jumps themselves are excluded from the call counts. BF2.exe's additional
`_CIsinh` call is included so it is not lost from the arithmetic work list.

| Helper | BF2.exe calls | RendDX9.dll calls |
| --- | ---: | ---: |
| `_CIacos` | 23 | 9 |
| `_CIasin` | 20 | 1 |
| `_CIpow` | 10 | 15 |
| `_CIfmod` | 20 | 13 |
| `_ftol2` | 56 | 123 |
| `_CIsinh` | 1 | 0 |

Neither image imports `_CIatan`, `_CIatan2`, `_CIcos`, `_CIsin`, `_CItan`, `_CIsqrt`,
`_CIexp`, `_CIlog`, `_CIlog10` or `_ftol`. Their inlined x87 instructions are different
sites and are not runtime helper calls. The table is a static inventory, not a claim
that every listed path executes in a frame. Rows marked pending are work for the client
arithmetic sweep. Unknown source identities remain explicit rather than assigning a
nearby function's name. Function labels beginning `FUN_` identify addresses, not recovered
source names. Ledger names and source identities are cross-references, not proof of an
arithmetic match.

All 130 BF2.exe sites match the live Ghidra xref sets to the import slots, their thunks
and the local conversion helper, with no missing or extra references. Live containing-body
lookup succeeds for 129 sites. The AntennaObject call at `0x005F36EF` retains its existing
ledger/source attribution because the live analysis does not assign it to a function.
There are 70 source counterparts not yet identified in the inventory; their call addresses
remain available for the arithmetic sweep.

The inventory is joined against the bodies ledger by image and containing-function address,
then checked against source address citations. This identifies DemoSpectatorCamera::updateLookAtMatrix,
VoipBandPassFilter::setup, Bf2MenuMapNode::getZoomScale, BfEditNode::paintSelf,
Ref2System::preUpdate, Bf2HoverNode::updateSelf and Style::positionGlyph (24 call sites).
The clamped-acos helper at `0x004EBD00` also has an inline counterpart in
Engine::updatePhysics; its other caller at `0x0051D266` has no matching acos in the tree.
The clamped-asin helper at `0x005C5B00` still has no counterpart: its caller at
`0x005D8FB0` is not reconstructed. The unnamed `0x00823430..0x00823D30` asin group
remains unidentified; dedicated twins and virtual entries do not establish source names.

Every identified row has a `consumed` entry checked against the original PE instructions.
It records float/double stores, whether a stored value also remains live into an operation,
or a live ST0 return. Integer helpers instead record the EDX:EAX result and its first
register consumer. This describes the retail call, not a claim that the counterpart
matches it. Rows marked `pending: client sweep; runtime ... sequence not adopted` use
native-library arithmetic or a different sequence and remain the client sweep's work list;
other pending rows still need a per-site comparison, including integer conversions.

Inspected original images (SHA-256):

| Image | SHA-256 |
| --- | --- |
| BF2.exe | `2f08d8fced27d8512fc0d0681c33a0eb066947af08d156b191744cc89f4ac257` |
| RendDX9.dll | `eba84194e6871109024a747831b7c4d8007787dd4c5257a1ba4bf88b83ea485c` |
| msvcr71.dll | `8094af5ee310714caebccaeee7769ffb08048503ba478b879edfef5f1a24fefe` |

The image identities and bounded instruction sequences were inspected in read-only
Ghidra imports and cross-checked with the original PE instructions. No retail image
was executed or modified to obtain this inventory.

## Arithmetic sequences

`R24`, `R53` and `R64` mean rounding an ordinary x87 arithmetic instruction to that
many significant bits, with its extended exponent range. `T` means the processor's
extended transcendental result. Loads, `FABS`, `FCHS` and stores do not obey precision
control: a float/double store rounds to its destination format. The tables assume
nearest rounding and masked exceptions on entry; each runtime wrapper restores the
caller's control word. This does not make FPATAN, FYL2X, F2XM1 or FSIN correctly rounded
mathematical functions on every processor.

| Helper and MSVCR71 entry | Sequence with PC24 on entry |
| --- | --- |
| `_CIacos`, `0x7C343931` | Setup `0x7C345828` loads `(savedCW & 0x300) \| 0x7f`, retaining PC24. For `abs(x)<1`: `a=R24(1+x)`, `b=R24(1-x)`, `p=R24(a*b)`, `s=R24(FSQRT(p))`, `FPATAN(s,x)` returns `T`. Exactly `+1` loads zero; exactly `-1` loads `FLDPI`. Other finite out-of-domain values and infinities load negative indefinite. NaNs go through `0x7C34583F`: quiet NaNs propagate; signaling NaNs are quieted through the runtime's add and error path. |
| `_CIasin`, `0x7C3439FC` | Same PC24 setup and four rounded operations as acos, followed by `FPATAN(x,s)`, with no rounding before return. Exactly `±1` loads the signed extended pi/2 constant at `0x7C39013A`. The domain/NaN path is shared with acos. Negative zero is preserved. |
| `_CIatan`, `0x7C343B06` | SSE2 dispatch described below. The x87 arm sets CW `0x027f`, loads one and executes `FPATAN(x,1)`; FPATAN ignores that PC53 setting. Infinities return signed pi/2; NaNs use the shared classification/error path. |
| `_CIatan2`, `0x7C343BE4` | Descriptor `0x7C390160`, shared two-input classification at `0x7C345CC9`, CW `0x133f` (PC64, nearest). Finite kernel `0x7C345C76`: take both absolute values, `a=FPATAN(abs(y),abs(x))`; if x was negative, `a=R64(FLDPI-a)`; apply y's sign. Zeros/infinities use descriptor-selected signed zero, pi/2 or pi paths. This differs from a bare FPATAN's quadrant sequence. |
| `_CIcos`, `0x7C343BEE` | Sets CW `0x027f`; `FCOS(x)` returns `T`. If C2 is set, reduce with repeated `FPREM1` against extended constant `0x7C38255A` (2^62*pi, extended word `403e:c90fdaa22168c235`), discard divisor, retry `FCOS`. Infinities load indefinite; NaNs use the shared classification/error path. |
| `_CIsin`, `0x7C3442B8` | Same control word and C2 reduction as cos, using `FSIN`. |
| `_CItan`, `0x7C344420` | Same control word and C2 reduction, using `FPTAN`, then discard the pushed one. The returned tangent stays `T`. |
| `_CIsqrt`, `0x7C344366` | Uses `(savedCW & 0x300) \| 0x7f`; nonnegative input is `R24(FSQRT(x))`. Negative zero is returned unchanged; negative nonzero values and negative infinity load indefinite. Positive infinity survives; NaNs use the shared error path. |
| `_CIpow`, `0x7C34406F` | SSE2 dispatch described below. The x87 finite positive-base arm retains PC24 through `0x7C345828`: `z=FYL2X(y,x)` is `T`; `n=FRNDINT(z)`, `f=R24(z-n)`, `u=F2XM1(f)` is `T`, `v=R24(u+1)`, then `FSCALE(v,n)`. Negative bases first require an integral exponent and retain its odd/even sign; zero, infinite and NaN operands have separate classification paths in `0x7C344162..0x7C3442B7`. Replacing this arm with binary64 pow is not a recovered equivalence. |
| `_CIexp`, `0x7C343D13` | SSE2 dispatch described below. The x87 descriptor arm uses CW `0x133f`: `z=R64(x*FLDL2E)`, `n=FRNDINT(z)`, `f=R64(z-n)`, `u=F2XM1(abs(f))`, `v=R64(1+u)`; for negative f take `R64(1/v)`; `FSCALE(v,n)`. The range/classification paths are in `0x7C3462E7..0x7C3463C2`. |
| `_CIlog`, `0x7C343DD3` | SSE2 dispatch described below. The x87 positive-input arm sets CW `0x027f`, then `FLDLN2; FXCH; FYL2X`, returning `T`; zero loads negative infinity, negative inputs load indefinite, positive infinity survives, NaNs use the shared error path. |
| `_CIlog10`, `0x7C343F21` | Same dispatch/classification as log; x87 kernel uses `FLDLG2; FXCH; FYL2X`, returning `T`. |
| `_CIfmod`, `0x7C343D6C` | Shared two-input classification, CW `0x133f`. Kernel `0x7C343D76`: exchange numerator/divisor into FPREM order; repeat `FPREM` until C2 clears; discard divisor. FPREM ignores PC. `_adj_fprem` is selected only by the old-processor divide-workaround flag at `0x7C38C940`. |
| `_ftol`, `0x7C34525D` | Save CW, set RC to chop with `OR AH,0x0c`, `FISTP qword`, restore CW, return EDX:EAX. Invalid conversion returns the signed-qword indefinite. PC does not round the incoming value first. |
| `_ftol2`, local to each image | Duplicate ST0; save its sign through a float store; `FISTP qword` at the active rounding mode; reload that integer with `FILD qword`; subtract the original value; correct EDX:EAX by one toward zero according to the original sign and residual. The zero/high-word-zero branch drops both temporaries without correction. It returns a signed 64-bit truncation, with each caller deciding how many low bits to retain. |

SSE2 dispatch is conditional, even with PC24. `_CIatan`, `_CIexp`, `_CIlog`,
`_CIlog10` and `_CIpow` test the runtime's SSE2-enable flag `0x7C38B300`,
`MXCSR & 0x1f80 == 0x1f80`, and `CW & 0x7f == 0x7f`; **precision-control bits
are not tested**. Runtime initialization enables this flag on a processor that
passes its SSE2 probe; `_set_SSE2_enable` can change it. The SIMD arms store the
input operand(s) to binary64, evaluate their binary64 table/polynomial algorithm,
and load the binary64 result back into ST0. They are not PC24 x87 approximations.

| Helper | SSE2 adapter | Numeric kernel |
| --- | --- | --- |
| atan | `0x7C34598B` | `0x7C3459A9..0x7C345C75` |
| exp | `0x7C34604A` | `0x7C346068..0x7C3462E6` |
| log | `0x7C3463C3` | `0x7C3463E1..0x7C34662E` |
| log10 | `0x7C34662F` | `0x7C34664D..0x7C3468B2` |
| pow | `0x7C3468B3` | `0x7C3468CC..0x7C3473F8` |

The [instruction table](runtime-math-instructions.csv) retains the concrete
instructions and literal operand bytes for these kernels and the shared x87 setup,
so the SIMD algorithms are not summarized as an unqualified call to modern libm.
The tree's existing double `std::pow` calls remain native-library approximations;
bit equivalence with either MSVCR71 pow dispatch has not been established.

The decal consumers at `0x101AD41E` and `0x101ADEF1` compare T without a spill
(`FCOMPP` at `0x101AD42C` / `0x101ADEFF`). The top angle at `0x101BA926`
is duplicated, stored as float at `0x101BA937`, and retained for `FSUB m32`
at `0x101BA93C`. MSVC x86 therefore uses fused clamped-acos consumers rather
than the binary64 `Operand` carrier. Numeric fixtures distinguish both from a
premature double spill, including an extended FLDPI endpoint comparison.

## Device-free checks

`bf2_render_arithmetic_check` checks both literal PC24 replay words and independent
x87 oracles where available. Its inverse-trig degree oracle multiplies before
storing T. Endpoint constants are compared as binary64 words; these catch a
float-constant substitute but cannot tell FLDPI or the extended pi/2 from the double
constants, which are their exact binary64 stores. The x86 fused consumers additionally
distinguish live extended values from double spills, for acos(-1) through FLDPI. The
extended pi/2 has no live check: the two asin consumers (BF2.exe `0x006D9BC5`,
RendDX9 `0x10077FD5`, which 1.50 never calls) branch away unless `-1 < x < 1` (a NaN
branches away too), and the degree
multiply would round both constants to the same word.

On Windows, build `bf2_terrain_pair_d3dx_check` and pass a read-only extracted shader
root containing `mods/bf2/Shaders` and `mods/xpack/Shaders`. It loads `d3dx9_25.dll`
and compiles both `TerrainShader.fx` effects with D3DXCreateEffectCompiler and
CompileEffect, without creating a device.

Production code in the check: `ShaderIncludeHandler` (Open/Close forwarding),
`ShaderSourceParents` (preparation, parent records and parent kind),
`TerrainShaderPairCache`, `decodeShaderSource`, `terrainHeightFile`, the static
`kShaderDefines` table and `terrainQualityDefines`, the function `updateShaderDefines`
also uses for the terrain-quality pair. The check's own copies: the read, prepare and
release callbacks (filesystem IO and a mod-prefix strip in place of `smReadInclude`,
`prepareShaderSource` and `releaseShaderSource`; FileManager's mounted archive is
replaced by the extraction), the static table values for the nine entries
`updateShaderDefines` computes from the device, one fixed filter, shader-model and
A2M profile in place of the values computed from VideoOptions and device caps, and
D3DXCreateEffectCompiler plus CompileEffect where production calls D3DXCreateEffect
with a device. It therefore checks the production preparation and pair decision under
the production terrain-quality defines, not the complete production macro table.

The stock archive script mounts the active mod's shader archive
once; extraction does not imply that the base archive is also mounted. Both members
of each shipped pair exist in that mod's archive. Both the include callback and the
paired read strip shader mod prefixes as FileManager does, then use that same archive.

The check tests terrain quality 1, 2 and 3 with the production static vocabulary
and the production terrain-quality defines, plus its linear-filter profile. The static
table alone leaves `HIGHTERRAIN` and `MIDTERRAIN` undefined, selecting Low and never
opening Hi. That was the cause of the earlier Windows result: zero corrections on
both architectures. An independent post-compile check mistook absent Hi for an
inconsistent pair, including on Special Forces. It did not establish a production
failure. Production appends the runtime defines in `updateShaderDefines`: base Hi
is corrected for medium/high quality, Low never needs that correction, and the
consistent Special Forces pair is preserved at every quality.

Each include logs its logical name, resolved archive member, decoded and prepared
lengths, parent kind, the production pair decision, preservation/rewrite reason and
assignment count. Paired reads also log their resolved file. Effect summaries count
rewritten buffers separately from rewritten assignments and opened Hi/Shared buffers.
Base reports `pair=inconsistent`, with `corrections=0 assignments=0 hi=0 shared=1`
for Low and `corrections=1 assignments=2 hi=1 shared=1` for medium/high. Special
Forces reports `pair=consistent corrections=0 assignments=0` for all three qualities.
The final line is `TERRAIN-PAIR PASS`.
`parent` reports foreign if any callback used an unowned pointer, otherwise own if
any used an owned pointer, otherwise null. The corrected Windows compiler check
still requires execution on x86 and x64. The content-free `bf2_terrain_shader_source_check` exercises the same
Open/Close handler with null, owned and foreign parents, plus failure propagation.

The separate Windows x64 `bf2_d3dx_perspective_compare` measurement and its SINCOS
sweep are recorded in [Native client numerics](../../native-client-numerics.md#windows-light-perspective-library).

CTest registers the real compiler check on Windows x86/x64 (set
`BF2_TERRAIN_SHADER_ROOT`), the perspective measurement on Windows x64 (set
`BF2_D3DX_PERSPECTIVE_DLL`), and the shipped-source archive check wherever Python
is available (set `BF2_BASE_SHADER_ARCHIVE` and `BF2_SPECIAL_FORCES_SHADER_ARCHIVE`).
These content/library-dependent checks skip with code 77 when their inputs are
unset. The source, arithmetic, degree, codec and numeric-policy checks run without
content on their configured platforms; MSVC excludes software-extended fixtures.

## Validation and boundaries

`bf2_render_arithmetic_check` compares the corrected acos/asin sequences with an
independent instruction oracle and checks a slerp case where binary64 acos produces
`0x3e723643` instead of `0x3e723641`. Its retained-sine negative control differs by
one step (`0x3f4c38c6` versus `0x3f4c38c7`). MSVC x64 uses test-only MASM for the
transcendental oracle, with exact word comparisons; it does not accept an ULP window.
MSVC x86 runs the same fixture with PC24 and its own inline instruction oracle.

The binary32 native policy carries unstored transcendentals in binary64. That is
an existing port approximation to extended ST0, not a claim about the complete CRT,
its errno/matherr callbacks or its extended exponent range. Windows x64 and x86
arithmetic fixtures passed 242 and 246 checks respectively; the content-free
shader source check passed 295 checks on both. Both Windows clients linked strictly
before the library-call change. The revised checks and client still need Windows
validation; other processor families and arm64 execution remain unverified here.
