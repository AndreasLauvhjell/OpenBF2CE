# x87 reference experiment

`[TEMP] [CHOSEN, not recovered]` Test code only. No engine target includes or
links this code. The software candidate rounds functions after the instruction's
argument reduction; it does not reproduce a processor's polynomial approximation. An owner decision
is still needed before choosing a production numeric policy.

Build the `x87_reference_probe` and `x87_candidate_check` targets in the already
configured build directory. For a plain x86 Linux environment with GCC and its
C++ standard library, these commands require no downloaded dependencies:

```sh
g++ -O2 -std=c++14 Code/Tests/x87_reference/{probe,host,corpus,candidate}.cpp -o "$BUILD/x87_reference_probe"
g++ -O2 -std=c++14 Code/Tests/x87_reference/{check,host,corpus,candidate}.cpp -o "$BUILD/x87_candidate_check"
"$BUILD/x87_candidate_check" 1000
```

MSVC can build the candidate and software self checks with C++14; the inline
instruction oracle requires GCC/Clang on x86. ARM64 and MSVC runs explicitly say
`host_comparison=unavailable` and evaluate the software corpus. They do not
pretend that a host reference was executed. No server, game content, socket,
audio, third-party arithmetic package, or host libm is used. Hardware runs set
the x87 control word to `0x037f` (64-bit precision, nearest/even, exceptions
masked) and restore its previous value on exit. Exception flags are cleared,
not preserved. No exception flags or errno equivalence is claimed.

## Recording and comparing

```sh
x87_reference_probe generate fsin sin.inputs 100000
x87_reference_probe run fsin sin.inputs sin.results
x87_reference_probe compare first.results second.results
```

Use the **same input file** on both processors; carry the result's `.meta` and
`.status` files with it. `generate` is integer-only with a fixed xorshift64 seed;
an optional final seed argument accepts decimal or `0x` notation. Corpus version
1 has fixed special/boundary cases followed by the requested random count.

An input record is two little-endian binary80 values, x then y, exactly 20 bytes
with no padding or header. Unary instructions ignore y. FPATAN computes
atan2(y,x); FYL2X computes y*log2(x); FYL2XP1 computes y*log2(1+x). The library
compositions first narrow their input arguments to binary32. In `atan2f` the
record still stores x then y, despite the C function's argument order.

Each result is exactly 10 little-endian bytes. The status sidecar contains one
little-endian 16-bit x87 status word per hardware result (for compositions it is
the carrier's status, not a reproduction of every intervening library compare).
Software status contains only the modeled trig C2 bit. Metadata records operation,
record count, input FNV-1a hash and control word. The comparator refuses
different metadata, partial records and count mismatches. FNV-1a checks corpus
identity accidentally mixed between runs; it is not a cryptographic checksum.

`generate-specified` filters finite F2XM1 inputs outside [-1,1], and FYL2XP1
inputs outside the conservative [-1/4,1/4] subset of its specified domain.
It also excludes F2XM1 infinities, whose instruction results are unspecified.
`run ... software` accepts that subset. Hardware `run` records every input,
including undefined-domain observations; those observations do not establish
an instruction contract. Unnormal encodings are recorded too; pseudo-denormals
are normalized as on FLD. This is class/boundary coverage, not exhaustive
coverage of every NaN payload or every representable input.

The comparator reports identical extended encodings, one-ULP and larger finite
differences, special-value differences, signed-zero differences and the exact
maximum finite encoding distance. Adjacent values across binade and subnormal
boundaries are distance one. It also reports direct nearest/even binary32 and
binary64 conversion differences, with binary32 distance categories. NaN payload
differences remain visible and are counted separately from finite differences.
Status-word differences are descriptive: only trig C2 is modeled in software.

The scalar operations `sin`, `cos`, `tan`, `acos`, and `log` use binary64
arguments. `expf` uses binary32. Their generated corpora include scalar neighbours
of the trigonometric instruction's range limit, repeated FPREM1 continuation up
to the largest binary64 argument, inverse-cosine endpoints, the logarithm's
near-one branch, and the exponential's stored-float range transitions. The
hardware carrier executes the selected instruction compositions directly; it
does not call the host's libm. These measure the chosen library policy, not the
identity of the original deployment's libm.

Generate the inputs once, then copy the inputs and the probe to each x86
processor. Use the same procedure on both processors, changing only `PROCESSOR`
(`intel` or `amd`) and the local executable path:

```sh
for op in sin cos tan acos log expf; do
    "$PROBE" generate "$op" "$BUILD/$op.inputs" 100000
done
for op in sin cos tan acos log expf; do
    "$PROBE" run "$op" "$BUILD/$op.inputs" "$BUILD/$op.$PROCESSOR"
done
```

Keep every `.meta` and `.status` sidecar. Once both recordings are together,
record the independent software oracle and compare all three:

```sh
for op in sin cos tan acos log expf; do
    "$PROBE" run "$op" "$BUILD/$op.inputs" "$BUILD/$op.oracle" software
    "$PROBE" compare "$BUILD/$op.intel" "$BUILD/$op.amd"
    python3 Code/Tests/x87_reference/compare_candidate.py \
        "$BUILD/$op.inputs" "$BUILD/$op.oracle" "$BUILD/$op.intel" "$BUILD/$op.amd"
done
```

Corpus hashes, counts and `cw=037f` must agree. Check the stored binary32
results for `expf` and binary64 results for the double compositions; any stored
disagreement needs its input index and encodings retained before claiming
processor agreement. Extended one-ULP differences are measured separately and
are not automatically failures of the chosen deterministic policy. NaN payloads,
signed zeros and nonfinite differences remain explicit. Scalar continuations
must finish with C2 clear, unlike raw out-of-range trigonometric instructions.

To extract the tested-domain rows from an existing input/recording set, without
generating inputs or running a processor again:

```sh
python3 Code/Tests/x87_reference/specified_subset.py inputs selected a.results b.results
```

This writes `selected.inputs`, `selected.a`, `selected.b` with matching sidecars,
and `selected.excluded.json` listing every original index and excluded input.
Recordings are selected byte for byte. Original files remain unchanged. This
operation applies only to F2XM1 and FYL2XP1; an unsupported/unspecified domain
is an exclusion, never a fabricated candidate result.

For a candidate and two saved processor recordings of the same corpus:

```sh
python3 Code/Tests/x87_reference/compare_candidate.py inputs candidate.results a.results b.results
```

This reports both pairwise comparisons and four disjoint extended-encoding match
counts: both, A only, B only, neither. It also reports those counts restricted to
inputs where the processors disagree, and lists every binary32 disagreement with
its input index and encodings. It verifies the actual input hash against all three
metadata files and checks result/status counts and C2. Counts include special-value
encodings; they do not silently equate different NaN payloads or zero signs.

Build `x87_candidate_cost` and `x87_power_trace` for these diagnostics:

```sh
"$BUILD/x87_candidate_cost" fsin inputs
"$BUILD/x87_power_trace" power.inputs 1234 recorded.results
```

The cost tool uses up to the last 256 ordinary finite inputs in the existing
corpus, warms both paths, and reports the median of five batches. Software runs
each input once per batch; hardware repeats the identical set 100 times. The
timings include the complete public carriers and their input/output conversion,
exclude file I/O and corpus generation, and are wall-clock costs on the executing
host. They are not isolated processor instruction latencies. Unreduced angles,
tiny inputs and exceptional value paths are excluded explicitly: all operations
use x exponents from -100 through 62 and finite nonzero outputs.

The power trace accepts a positive finite base and a non-integral finite exponent
whose logarithmic product is in range. It prints log, product, FRNDINT, fraction,
F2XM1, add-one and scale checkpoints, verifies the final checkpoints against both
public carriers, and substitutes the candidate log and adjacent host log values
to measure amplification. Arithmetic between transcendental checkpoints is exact
integer arithmetic rounded to binary80. A substituted log that reproduces a saved
processor result is sensitivity evidence, not an observation of that processor's
internal checkpoint.

The check target compares all specified-domain cases with hardware, then prints
random-only and small-angle subsets. Its success means that self checks passed
and all specified candidate evaluations terminated with a certified rounding
decision; **hardware disagreement is a measurement, not a failing assertion**.
Precision exhaustion, malformed inputs and self-check failures return nonzero.

An independent standard-library Decimal calculation can check the eight raw
operations without using host libm. It repeats at 120 and 170 decimal digits
and requires both results to round to the candidate's bits:

```sh
python3 Code/Tests/x87_reference/decimal_check.py "$BUILD/x87_reference_probe" "$BUILD" 32
python3 Code/Tests/x87_reference/probe_check.py "$BUILD/x87_reference_probe" "$BUILD"
```

Pass the actual probe path when a CMake build puts it in a target subdirectory.
Scratch files are created under the supplied existing build directory and
removed automatically. This is independent numerical evidence, not a rigorous
Decimal error enclosure. Signed-zero and nonfinite comparisons are left to the
explicit class tests and hardware measurements.
Tiny atan ratios at exact subnormal midpoints use separate exact Fraction
checks and atan(r)<r; their cubic correction is below those Decimal precisions.

## Methods and error bounds

The result path uses only standard integer arithmetic: sign/magnitude integers
with 32-bit limbs and 64-bit products. There is no `long double`, compiler wide
integer, floating-point arithmetic or libm call in `candidate.cpp`, `integer.h`,
`extended.h` or `interval.h`. Floating arithmetic in the reporter computes a
display percentage only. Directed integer divisions enclose every fixed-point
operation. Roots use integer Newton iteration and an exact square comparison.

Every interval endpoint is an integer times 2^-P. Evaluation starts at at least
P=192, includes every arithmetic truncation in its enclosure, and doubles P
whenever the endpoints do not round to the same binary80 encoding. It refuses
to return an ambiguous answer after the configured precision ceiling (65536
bits; the doubling sequence need not land exactly on the ceiling). There is no
midpoint guess or host fallback. The test exercises interval refusal, actual
retry cases, exact midpoint rounding, normalization and gradual underflow.

The following are mathematical enclosure arguments, not a machine-checked
formal proof or a proof of termination for every binary80 input. Conditional on
the integer/enclosure implementation, every returned finite primitive result
is correctly rounded nearest/even to a 64-bit significand for its defined reduced
function: at most 0.5 ULP
error, including 0.5*2^-16445 absolute error in the subnormal range. There is
no merely faithful-rounded fallback. Special values use explicit chosen rules;
NaN selection/payload and floating exception behavior are not proved equivalent
to a CPU. Overflow is rounded to infinity as appropriate.
Binary operations select a quiet NaN before a signaling one, then the larger
significand, with positive sign on a payload tie. Selection happens before
quieting binary80 inputs, as in the measured FLDT/instruction paths. Composition
argument narrowing quiets NaNs first; the power composition retains its explicit
library branch policy. The existing signed quiet/signaling pairs exercise these
selection rules; this does not cover every payload or exception mode.

| Function | Reduction, series and tail bound |
| --- | --- |
| sine, cosine | Reduce by the exact 66-bit dyadic Pi/2 below. Choose the nearest multiple only when the interval certifies the quadrant. Evaluate mathematical sine/cosine Taylor series on the reduced interval (normally within Pi/4; the implementation verifies magnitude <=1), then apply the quadrant. The first omitted term bounds the alternating tail. |
| tangent | Divide the independently enclosed sine and cosine; retry if the cosine interval contains zero or the quotient cannot be rounded uniquely. |
| atan2 | Use signs, zero/infinity quadrants and a ratio <=1. For ratios >1/2, use atan(z)=pi/4+atan((z-1)/(z+1)); the resulting series argument has magnitude <=1/3. The alternating tail is bounded by the first omitted term. |
| y log2(x) | Normalize x=m*2^e with 1<=m<2. Evaluate ln(m)=2 atanh((m-1)/(m+1)) and ln(2) by their positive series. Here |z|<=1/3 and the omitted tail is bounded conservatively by 3 times the last included term before doubling the sum. Divide the enclosures, add e and multiply by normalized y. Powers of two use an exact integer product to resolve exact midpoint cases. |
| y log2(1+x) | On the specified tested subset, evaluate the atanh series directly at 1+x without first rounding that sum to binary80. This preserves tiny x. Normalize y separately. |
| 2^x-1 | Evaluate exp(x ln2)-1 using its series starting with the linear term, avoiding subtraction of 1. For |x|<=1, the omitted tail is less than twice the last included term. Endpoints -1, 0 and 1 are exact. |
| sqrt | Normalize the exponent to an even integer, then enclose sqrt(n*2^P) by adjacent integer square roots. Exact squares stay exact. |

Trigonometric reduction uses **Pi = `0x3.243f6a8885a308d3p+0`**, exactly
`0x3243f6a8885a308d3 * 2^-64` (66 significant bits). This is the value in
[Intel's Basic Architecture manual, section 8.3.8](https://www.intel.com/content/dam/support/us/en/documents/processors/pentium4/sb/25366521.pdf#page=242).
At the binary80 value nearest pi, `x = 0x4000c90fdaa22168c235`, the recorded
sine residual is `-2^-64`. Hence Pi is `x - 2^-64`; the sine's cubic correction
is far below the residual's binary80 rounding threshold. The corresponding
cosine residual at half that input is `-2^-65`. These measurements identify the
two low bits missing from the 64-bit FLDPI value; the pi-neighbour self checks
exercise them independently of the literal's representation.

FPATAN still uses mathematical pi, computed as `16 atan(1/5) - 4 atan(1/239)`
with its enclosure and rounding error. It does not use the reduction constant.
At |x|<2^63, the initial 192-bit fixed point represents the reduction constant
exactly. The propagated interval decides whether the series bounds suffice;
near a zero or rounding midpoint, the precision increases.
At |x|>=2^63 the instruction
carrier returns x unchanged with C2 set, matching x87's unreduced-input case;
this is not an implementation of mathematical sine for arbitrarily large x.

Tiny sine/tangent inputs (exponent below -100) round back to x and cosine to 1:
the cubic/quadratic remainder is far below half an extended ULP. Tiny atan
ratios use a normalized ratio and a relative cubic-error enclosure. Tiny expm1
uses |exp(t)-1-t|<=t^2 for |t|<1/2, and tiny log1p uses its analogous quadratic
bound. The implementation propagates conservative scaled bounds of 8, 4 and
16 times the appropriate power of two. This avoids allocating a huge fixed
point just to represent an extended subnormal argument.
Exact subnormal midpoints of a tiny atan ratio are detected by rational integer
division: atan(r)<r for positive r chooses the lower magnitude, including when
the midpoint's even neighbour is above it. This also preserves negative zero.

The hardware's approximation is not necessarily correctly rounded even after
the same reduction. A match at binary32 across a measured corpus does not prove
exhaustive binary32 agreement, extended-result equality, or a mathematical sine
error bound relative to exact pi. The candidate's error bound is relative to
the stated reduced function, not mathematical sine/cosine/tangent of the input.

## Period-library compositions and evidence limits

The source reference is **glibc-2.3.2's i386 assembly**, read directly at the
links below. It is an explicit assumption about the period's library, not an
identification of the original server's installed libm. The original ia-32
server ELF imports libm functions; an import does not prove the implementation
of the externally installed library. No production behavior is claimed recovered
from these sources.

The period scalar [sinf](https://github.com/bminor/glibc/blob/glibc-2.3.2/sysdeps/i386/fpu/s_sinf.S),
[cosf](https://github.com/bminor/glibc/blob/glibc-2.3.2/sysdeps/i386/fpu/s_cosf.S) and
[tanf](https://github.com/bminor/glibc/blob/glibc-2.3.2/sysdeps/i386/fpu/s_tanf.S)
entries use FSIN, FCOS and FPTAN respectively. FSINCOS belongs to the separate
`sincosf` entry, which is neither imported by the inspected server ELF nor used
by the selected compositions. The raw trigonometric measurements keep the
instruction's C2/unchanged-operand behavior; they do not model the scalar
library's additional FPREM1 fallback for unreduced inputs.

| Composition | Modeled value path and source |
| --- | --- |
| acosf / asinf | Binary32 argument, separately rounded x*x, 1-x*x, FSQRT, then FPATAN with operands (sqrt,x) or (x,sqrt). [acos source](https://github.com/bminor/glibc/blob/glibc-2.3.2/sysdeps/i386/fpu/e_acosf.S), [asin source](https://github.com/bminor/glibc/blob/glibc-2.3.2/sysdeps/i386/fpu/e_asinf.S). |
| atanf / atan2f | Binary32 inputs, then FPATAN against 1 or the second argument. [atan source](https://github.com/bminor/glibc/blob/glibc-2.3.2/sysdeps/i386/fpu/s_atanf.S), [atan2 source](https://github.com/bminor/glibc/blob/glibc-2.3.2/sysdeps/i386/fpu/e_atan2f.S). |
| logf / log10f | FLDLN2 / FLDLG2 constants at nearest/even, and FYL2XP1 for |x-1|<=the binary64 constant 0.29, otherwise FYL2X. The constant is rounded before the transcendental. [log source](https://github.com/bminor/glibc/blob/glibc-2.3.2/sysdeps/i386/fpu/e_logf.S), [log10 source](https://github.com/bminor/glibc/blob/glibc-2.3.2/sysdeps/i386/fpu/e_log10f.S). |
| powf | Zero/NaN/infinity value paths; exact signed-int32 exponent detection, reciprocal first for negative exponents and repeated squaring/multiplication in the instruction order. Other inputs compute log2(x) with factor 1 via FYL2XP1/FYL2X, separately FMUL y, FRNDINT, subtract the integer, F2XM1, add 1, FSCALE. This is deliberately not one fused y*log2(x). [pow source](https://github.com/bminor/glibc/blob/glibc-2.3.2/sysdeps/i386/fpu/e_powf.S). |

These are independently written test compositions, with separate software and
hardware carriers. No assembly source is copied. Their primitive software
steps have the stated rounding bound; the composition is not claimed to be
correctly rounded as a whole. Its accumulated difference from the host depends
on the instruction approximations and the subsequent operations. Error/errno
wrappers, unmeasured NaN payload cases, exception flags, alternate x87
control words and the final C ABI wrapper are outside this experiment.

The corpus covers signed zeros, infinities, quiet/signaling NaNs, subnormals,
normal-range limits, +/-1 neighbors, pi/2 and pi neighbors, large/unreducible
angles, acos-form FPATAN operands and general atan2 operands. Random-only counts
do not establish exhaustive binary32 agreement. The selected production value
policy and fixed-integer implementation are now documented in
[the evaluator guide](fast.md) and [architecture](../../../docs/architecture.md).
That policy explicitly assumes these period-library compositions; it does not
identify the deployed library. Scalar continuation, expf and double acos/log have
separate oracle checks, without corresponding processor recordings. Wider
cross-processor measurements and execution on the remaining toolchains are still
required for those stronger compatibility claims.
