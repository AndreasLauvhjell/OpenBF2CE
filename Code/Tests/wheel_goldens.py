#!/usr/bin/env python3
"""[TEMP] Exact x87 instruction arithmetic for device-free golden vectors.

No production numeric helpers are imported. Registers are rational numbers rounded
to 24 (client), 53 (Windows dedicated), or 64 (ELF) significand bits after each
arithmetic instruction. FST m32 rounds a copy; it never changes the live register.
FSQRT uses integer square roots and an exact squared-midpoint comparison.
Finite vectors stay in the normal binary32 range. Quiet NaN propagates through
arithmetic and drives the listing's unordered branches; payloads, zero signs and
exception flags are outside this emulator. The fixture checks signed zero separately.
Run with --check to verify the checked-in header, or --write to regenerate it.
"""
import argparse
from fractions import Fraction as F
from math import isqrt, isnan
from pathlib import Path
import random
import struct


def pow2(n):
    return F(2 ** n) if n >= 0 else F(1, 2 ** -n)


def exponent(x):
    e = x.numerator.bit_length() - x.denominator.bit_length()
    return e - (x < pow2(e))


def nearest(x):
    q, r = divmod(x.numerator, x.denominator)
    return q + (r * 2 > x.denominator or (r * 2 == x.denominator and q & 1))


def rounded(x, p):
    if isinstance(x, float) and isnan(x):
        return x
    x = F(x)
    if not x:
        return x
    quantum = pow2(max(exponent(abs(x)) - p + 1, -149) if p == 24 else exponent(abs(x)) - p + 1)
    return (-1 if x < 0 else 1) * nearest(abs(x) / quantum) * quantum


def f32(x):
    return rounded(x, 24)


def bits(x):
    if isinstance(x, float) and isnan(x):
        return 0x7fc00000
    if isinstance(x, float) and x == 0:
        return struct.unpack('<I', struct.pack('<f', x))[0]
    return struct.unpack('<I', struct.pack('<f', float(f32(x))))[0]


def decoded(word):
    value = struct.unpack('<f', struct.pack('<I', word))[0]
    return value if isnan(value) else F(value)


def golden_row(precision, inputs, outputs):
    # Capture the inputs when the expectations are computed. In particular, the
    # NaN-gear vector is later edited to construct the separate NaN-spin vector.
    return precision, tuple(inputs), tuple(outputs)


def literal(x):
    return F(struct.unpack('<f', struct.pack('<f', float(x)))[0])


class X87:
    def __init__(self, p):
        self.p = p

    def add(self, a, b):
        return rounded(a + b, self.p)

    def sub(self, a, b):
        return rounded(a - b, self.p)

    def mul(self, a, b):
        return rounded(a * b, self.p)

    def div(self, a, b):
        return rounded(a / b, self.p)

    def sqrt(self, a):
        if isinstance(a,float) and isnan(a):
            return a
        q = pow2(exponent(a) // 2 - self.p + 1)
        v = a / (q * q)
        lo = isqrt(v.numerator // v.denominator)
        mid = F(2 * lo + 1, 2)
        return (lo + (v > mid * mid or (v == mid * mid and lo & 1))) * q

    def dot(self, a, b, order):
        v = [self.mul(x, y) for x, y in zip(a, b)]
        i, j, k = order
        return self.add(self.add(v[i], v[j]), v[k])


def projection(x, v, n, pe, old_nan=False):
    # BF2.exe 5CA2DE..5CA32B: FLD nx; FMUL nx; FLD ny; FMUL ny;
    # FADDP; FLD nz; FMUL nz; FADDP. Dot is (vx*nx+vz*nz)+vy*ny.
    # ELF 836B57A..836B58A / 836C380..836C396: same nn, dot (vy*ny+vx*nx)+vz*nz.
    nn = x.dot(n, n, (0, 1, 2))
    test = abs(f32(nn) if not pe else nn)
    if (not test > pow2(-23)) if old_nan else test <= pow2(-23):
        return [F(0)] * 3
    k = x.div(x.dot(v, n, (0, 2, 1) if pe else (1, 0, 2)), nn)
    return [f32(x.mul(t, k)) for t in n]


def curve(x, slip, pe):
    # BF2.exe 6E3BB0 / PE 6987E0 / ELF 836B090, default curve parameters.
    peak, floor = literal('.1'), literal('.7')
    a = abs(slip)
    if a <= peak:
        value = x.div(a, peak)
    else:
        value = x.add(x.mul(x.div(x.sub(F(1), floor), x.sub(peak, F(1))), x.sub(a, F(1))), floor)
        if value < floor if pe else not value > floor:
            value = floor
    return x.mul(value, F(1 if slip > 0 else -1 if slip < 0 else 0))


def friction(x, slip, n, forward, right, material, pe, drive, spill_drive=False):
    # BF2.exe 6E3C40..6E3E09 / PE 698870..698A39 / ELF 836B130..836B3BB.
    power = n[1]
    for _ in range(3):
        power = x.mul(power, n[1])
        if not pe:
            power = f32(power)
    power = f32(power)
    lf = f32(curve(x, f32(x.mul(x.dot(forward, slip, (2, 1, 0) if pe else (1, 0, 2)), literal('.1'))), pe))
    lat = x.mul(curve(x, f32(x.mul(x.dot(slip, right, (1, 2, 0) if pe else (0, 1, 2)), literal('.1'))), pe), F(2))
    if drive:
        # PE 69899A FMUL longDriveMod; no FST until 698A1F.
        # ELF 836B2AC..836B2C2 FMUL; FSTP m32; FLD m32.
        lf = x.mul(lf, literal('1.5'))
        if not pe or spill_drive:
            lf = f32(lf)
        lat = x.mul(lat, literal('.5'))
    scale = x.mul(material, power) if pe else x.mul(power, material)
    out = []
    for i in range(3):
        a, b = x.mul(forward[i], lf), x.mul(right[i], lat)
        if pe and i:
            a = f32(a)
        if pe and i == 2:
            b = f32(b)
        s = x.add(a, b)
        if pe and i != 1:
            s = f32(s)
        # Rational zero has no sign. In these vectors only zero-axis products
        # can produce -0: FADD of two negative zero products preserves that sign.
        out.append(-0.0 if not forward[i] and not right[i] and lf < 0 and lat < 0
                   else f32(x.mul(s, scale)))
    return out


def head(x, speed, n, g, pe, spill_y=False, gravity_division=False):
    # ELF 836B536 FDIV 30; 836B54A FADD sy; 836B562/568 FST m32
    # leave ST0 live for 836C380. Tangent's FSUBR operands at 836B5E2..5F2
    # reload the stored speed. Client/PE spill before alongNormal.
    y = x.add(x.mul(g, literal(1 / 30)) if pe and not gravity_division else x.div(g, F(30)), speed[1])
    stored = [speed[0], f32(y), speed[2]]
    live = [speed[0], f32(y) if pe or spill_y else y, speed[2]]
    part = projection(x, live, n, pe)
    slip = [f32(x.sub(a, b)) for a, b in zip(stored, part)]
    force = friction(x, [-a for a in slip], n, [F(0), F(0), F(1)],
                     [F(1), F(0), F(0)], F(1), pe, False)
    return [a if isinstance(a, float) and a == 0 else f32(x.mul(a, F(30))) for a in force]


def contact(x, speed, n, w, other, coefficient, elasticity, pe, old_weight=False, spill_yz=False):
    # First contact: PE 69B29A keeps reciprocal; ELF 8365D17 reloads its FST.
    total = x.add(w, other)
    if not pe:
        total = f32(total)
    inv = x.div(F(1), total)
    if not pe:
        inv = f32(inv)
    velocity = [x.mul(x.mul(a, w), inv) for a in speed]
    if pe:
        velocity[2] = x.mul(f32(x.mul(speed[2], w)), inv)
        velocity = list(map(f32, velocity))
    # PE 69B2F7 FMUL ST,ST1; 69B2F9 FMUL [normalSpeed]; 69B2FC FSTP m32.
    # BF2.exe 6E714B FMUL [normalSpeed]; 6E714E FMUL ST,ST1; FSTP m32.
    s = x.mul(x.mul(w, inv), w) if x.p == 53 and not old_weight else x.mul(x.mul(w, w), inv)
    if pe:
        s = f32(s)
    t = []
    for i in range(3):
        part = x.mul(n[i], s)
        if pe and i == 2:
            part = f32(part)
        t.append(x.sub(velocity[i], part))
    if pe:
        t[0] = f32(t[0])
    nn = x.dot(t, t, (2, 1, 0)) if pe else x.add(x.mul(t[2], t[2]), x.add(x.mul(t[1], t[1]), x.mul(t[0], t[0])))
    tangent = list(map(f32, t))
    if nn > literal('.001'):
        inv_t = x.div(F(1), x.sqrt(nn))
        # PE 69B36F reloads tx; 69B377/37E scale live ty/tz; ELF loads stores.
        tangent = [f32(x.mul(t[i] if pe and i and not spill_yz else tangent[i], inv_t)) for i in range(3)]
        v = list(map(f32, velocity))
        vv = x.dot(v, v, (0, 1, 2))
        if pe:
            vv = f32(vv)
        if abs(vv - 1) >= pow2(-23):
            v = [f32(x.mul(a, x.div(F(1), x.sqrt(vv)))) for a in v]
        d = x.dot(n, v, (2, 1, 0) if pe else (0, 1, 2))
        coefficient = f32(x.mul(x.sub(F(1), x.mul(x.mul(d, d), d)), coefficient))
    else:
        tangent = [F(0)] * 3
    scale = x.mul(x.add(elasticity, F(1)), s)
    impulse = [x.add(x.mul(coefficient, tangent[i]), n[i]) for i in range(3)]
    if pe:
        impulse[0] = f32(impulse[0])
        impulse[2] = f32(x.add(f32(x.mul(coefficient, tangent[2])), n[2]))
    return [f32(x.mul(a, scale)) for a in impulse]


def gear(x, pe, a, b):
    # ELF 82A5ED5 FDIV; FMUL 100; FST m32 for index, fraction uses live ST0.
    # PE 60A380 stores 2/7 as the sampler's m32 argument first.
    q = x.div(F(2), F(7))
    if pe:
        q = f32(q)
    f = x.sub(x.mul(q, F(100)), F(28))
    return x.add(x.mul(x.sub(F(1), f), a), x.mul(f, b))


def wheel_step(x, speed, torque, resistance, inertia, pe):
    # BF2.exe 6E3E10 / PE 698A40: FDIVR 1, FST reciprocal copy;
    # drive uses ST0, resistance reloads m32; next speed is spilled.
    # ELF 836B3C0: two FDIVs and no spill of next speed before subtraction.
    inverse = x.div(F(1), inertia)
    v = x.add(x.mul(x.mul(inverse, torque) if pe else x.div(torque, inertia), literal(1/30)), speed)
    sign = F(1 if v > 0 else -1 if (f32(v) if pe else v) < 0 else 0)
    if pe:
        v = f32(v)
    m = x.sub(abs(v), x.mul(x.mul(f32(inverse), resistance) if pe else x.div(resistance, inertia), literal(1/30)))
    if m < 0 if pe else not m > 0:
        m = F(0)
    return x.mul(m, sign)


def driven(x, v, mutation=None, trace=None):
    # BF2.exe 6E4DE2..6E52AA / PE 6998D2..699E1A / ELF 836B536..836BD4D.
    # Instruction stages: gravity; normal projection; direction normalization;
    # drive and slope; CALL wheel speed; three FMUL/FSTs; CALL friction;
    # scaled force (ELF FST copies keep registers); three feedback products;
    # y+x then z; feedback torque; CALL wheel speed; RPM clamp and feedback FST.
    pe = x.p != 64
    n, speed, forward, right = [v[i:i+3] for i in (0,3,6,9)]
    g, mass, torque, ratio, diff, inertia, resistance, feedback, slope_mod, friction_mod, material, max_rpm, spin = v[12:25]
    # Optional control words match the fixture's explicit wheel/engine inputs.
    controls = v[25:] or [F(1,2),F(0),F(1),F(0),F(0),F(0),F(2)]
    radius, accumulator, throttle, brake, engine_brake, brake_torque, gear_index = controls
    # ELF 836BA16 FUCOMIP followed by JNE/JP skips the addition for NaN.
    # 836BA26/2C and 836BA41/47 each store before the next addition.
    if throttle == 0:
        resistance = f32(x.add(resistance, engine_brake))
    if brake:
        resistance = f32(x.add(resistance, brake_torque))
    if gear_index == 1:
        slope_mod = f32(x.mul(slope_mod,F(0))) # first-gear modifier defaults to zero
    y = x.add(x.mul(g, literal(1/30)) if pe else x.div(g,F(30)),speed[1])
    stored = [speed[0],f32(y),speed[2]]
    part = projection(x,[speed[0],f32(y) if pe else y,speed[2]],n,pe)
    tangent = [f32(a-b) for a,b in zip(stored,part)]
    projected = projection(x,forward,n,pe)
    projected = [F(0) if abs(a)<literal('.001') else a for a in projected]
    delta = [x.sub(a,b) for a,b in zip(forward,projected)]
    direction = [F(0) if abs(f32(a) if pe else a)<literal('.001') else f32(a) for a in delta]
    nn = x.dot(direction,direction,(0,1,2))
    if pe:
        nn = f32(nn)
    if not abs(x.sub(nn,F(1))) < pow2(-23):
        if abs(nn) < pow2(-23):
            direction = [F(0)]*3
        else:
            inverse = x.div(F(1),x.sqrt(nn))
            direction = [f32(x.mul(a,inverse)) for a in direction]
    if pe and mutation != 'drive_order':
        drive = f32(x.mul(x.mul(x.mul(torque,ratio),diff),F(7,4)))
    else:
        drive = f32(x.mul(x.mul(torque,f32(x.mul(x.mul(F(7,2),diff),ratio))),F(1,2)))
    # Slope helper: PEs spill -nx*along, ny*along, nz*along; ELF keeps them.
    gm = x.mul(g,f32(mass/F(4)))
    along = x.dot([F(0),gm,F(0)],n,(2,1,0) if pe else (1,0,2))
    a = [-x.mul(n[0],along),x.mul(n[1],along),-x.mul(n[2],along)]
    if pe:
        a = list(map(f32,a))
    a[1] = x.sub(gm,a[1])
    slope = x.mul(x.mul(x.dot(a,forward,(2,1,0) if pe else (1,0,2)),radius),slope_mod)
    slope_stored = f32(slope)
    first = wheel_step(x,spin,f32(x.add(slope if pe else slope_stored,drive)),resistance,f32(inertia+inertia),pe)
    if mutation == 'first_wheel_return':
        first = f32(first)
    angular = [f32(x.mul(d,first)) for d in direction]
    rolling = [x.mul(a,radius) for a in angular]
    if pe:
        rolling[:2] = list(map(f32,rolling[:2]))
    slip = [f32(x.sub(a,b)) for a,b in zip(rolling,tangent)]
    force = friction(x,slip,n,forward,right,material,pe,True)
    scaled = [x.mul(a,friction_mod) for a in force]
    force = list(map(f32,scaled))
    if pe or mutation == 'scaled_friction_spills':
        scaled = force
    products = [x.mul(a,b) for a,b in zip(scaled,forward)]
    order = (2,1,0) if mutation == 'feedback_order' else (1,0,2)
    i,j,k = order
    dot = x.add(x.add(products[i],products[j]),products[k])
    if trace is not None:
        trace.update(products=products, exact_products=[a*b for a,b in zip(scaled,forward)], dot=dot)
    if pe and mutation != 'feedback_chain':
        second = f32(x.add(x.add(x.mul(x.mul(x.mul(x.mul(dot,radius),feedback),f32(mass/F(4))),F(-30)),slope_stored),drive))
    else:
        feed = f32(x.mul(x.mul(x.mul(-feedback,dot),F(30)),f32(mass/F(4))))
        second = f32(x.add(f32(x.add(x.mul(radius,feed),slope_stored)),drive))
    next_spin = f32(wheel_step(x,spin,second,resistance,f32(inertia+inertia),pe))
    factor = x.mul(x.mul(x.mul(ratio,diff),F(7,2)),literal('9.5492964')) if pe and mutation != 'rpm_order' else x.mul(x.mul(x.mul(F(7,2),diff),ratio),literal('9.5492964'))
    if pe:
        factor = f32(factor)
    maximum = x.div(max_rpm,factor)
    if pe:
        maximum = f32(maximum)
    sign = F(1 if next_spin > 0 else -1 if next_spin < 0 else 0)
    magnitude = abs(next_spin)
    if mutation in ('rpm_nan_rules','rpm_magnitude'):
        if not magnitude <= maximum:
            magnitude = maximum
    elif maximum < magnitude:
        magnitude = maximum
    if mutation == 'rpm_nan_rules':
        sign = F(0 if next_spin >= 0 else -1) if next_spin <= 0 else F(1)
    kept = x.mul(sign,magnitude)
    rpm = x.mul(factor,kept)
    agrees = rpm <= 0 if gear_index <= 0 else rpm >= 0
    if mutation not in ('rpm_nan_rules','rpm_agreement'):
        agrees = not rpm > 0 if gear_index <= 0 else not rpm < 0
    if not agrees:
        kept, rpm = F(0), F(0)
    # ELF 836BD2B adds the non-zero accumulator to live RPM; PEs store first.
    rpm = f32(rpm) if pe else rpm
    return [f32(kept),f32(x.add(rpm,accumulator))] + [f32(a*30) for a in force]


def lateral(x, v, mutation=None):
    # ELF 836BF10..836C366 / BF2.exe 6E52C0..6E54D0:
    # project node right off the normal, then tangent onto that lateral vector.
    pe = x.p != 64
    n, speed, forward, right = [v[i:i+3] for i in (0,3,6,9)]
    gravity, radius, mode = v[12:]
    y = x.add(x.mul(gravity,literal(1/30)) if pe else x.div(gravity,F(30)),speed[1])
    stored = [speed[0],f32(y),speed[2]]
    part = projection(x,[speed[0],f32(y) if pe else y,speed[2]],n,pe)
    tangent = [f32(x.sub(a,b)) for a,b in zip(stored,part)]
    np = projection(x,right,n,pe)
    direction = [x.sub(a,b) for a,b in zip(right,np)]
    if pe:
        part = projection(x,list(tangent),list(map(f32,direction)),pe)
    else:
        # 836C181/18D: stored |z*z+(y*y+x*x)|, JB includes unordered.
        a,b,c = [x.mul(a,a) for a in direction]
        ll = x.add(c,x.add(b,a))
        test = abs(f32(ll))
        if (not test > pow2(-23)) if mutation == 'lateral_nan' else test <= pow2(-23):
            part = [F(0)]*3
        else:
            k = x.div(x.dot(tangent,direction,(1,0,2)),ll)
            part = [f32(x.mul(a,k)) for a in direction]
    force = [f32(x.sub(a,b)) for a,b in zip(tangent,part)]
    # Along is stored before FDIV radius, then wheel spin is stored.
    spin = f32(x.div(f32(x.dot(forward,force,(0,1,2))),radius))
    friction_force = friction(x,[-a for a in part],n,forward,right,F(1),pe,False) if mode == 4 else [F(0)]*3
    return [spin]+[f32(x.mul(a,F(30))) for a in friction_force]


def spring_projection(x, v, mutation=None):
    # BF2.exe 6E6D14..6E6E4E / PE 69AF74..69B0AE / ELF 836664E..8366814:
    # nn=(ny*ny+nx*nx)+nz*nz; PEs store nn; FSQRT/FDIVR; normalized
    # components FSTP. P=(y+z)+x on PE, (y+x)+z on ELF; R=(x+y)+z on ELF.
    n, pa, ra = v[:3],v[3:6],v[6:9]
    pe = x.p != 64
    nn = x.dot(n,n,(1,0,2))
    if pe:
        nn = f32(nn)
    difference = x.sub(nn,F(1))
    if not pe:
        difference = f32(difference)
    unit = n
    normalize = abs(difference) >= pow2(-23) if mutation=='spring_nan' else not abs(difference) < pow2(-23)
    if normalize:
        if abs(nn) < pow2(-23):
            unit = [F(0)]*3
        else:
            inverse = x.div(F(1),x.sqrt(nn))
            unit = [f32(x.mul(a,inverse)) for a in n]
    p = x.dot(pa,unit,(1,2,0) if pe and mutation!='spring_order' else (1,0,2))
    r = x.dot(ra,unit,(1,2,0) if pe else (0,1,2))
    t = x.sub(p,r)
    if mutation == 'spring_precision':
        t = f32(t)
    if not F(1)>t:
        t = F(1)
    if t<0:
        t = F(0)
    return [f32(x.mul(a,t)) for a in unit]


def upshift(x, velocity, forward, mutation=None):
    # Called with the input, gear and clutch preconditions already satisfied.
    # 6821AB / 62C2C0 / 829FEFC: unordered velocity skips both shift blocks.
    order = (1,0,2) if x.p==64 else (2,1,0)
    if mutation == 'upshift_order':
        order = (0,1,2)
    dot = x.dot(velocity,forward,order)
    request = not dot>0 if mutation=='upshift_nan' else dot<=0
    return [F(forward[1]<literal('.174') or request)]


def torque_index(x, rpm, mutation=None):
    # 651EF4 / 60A3E6 / 82A5F94 clamp before sampling. FIST/CVTT on
    # NaN gives the indefinite integer; normal test vectors stay in range.
    value = abs(rpm)
    if value>=1 if mutation=='torque_nan' else not value<1:
        value = F(1)
    offset = x.mul(value,F(100))
    if x.p==64:
        offset = f32(offset)
    return [F(-2**31 if isinstance(offset,float) and isnan(offset) else int(offset))]


def getter(x, mode, v, mutation=None):
    # Torque sampler BF2.exe 651EE0 / PE 60A3D0 / ELF 82A5F50:
    # FLD abs(rpm); clamp; FMUL 100; FIST(index); FISUB index;
    # (1-frac)*sample[index]+frac*sample[index+1]; FMUL torque; RET ST0.
    # Gear sampler: 651E90 / 60A380 / 82A5EB0; quotient is m32 on PEs.
    a,b,throttle,clutch = v
    pe = x.p != 64
    if mode in (0,1):
        frac = x.sub(x.mul(literal('.371'),F(100)),F(37))
        out = x.mul(x.add(x.mul(x.sub(F(1),frac),a),x.mul(frac,b)),F(180))
        if mutation == 'template_torque_return':
            out = f32(out)
        if mode == 1:
            # CarEngine 68272D / 62C809: two FMULs; ELF 82A062A stores
            # throttle*clutch before CALL, then FMUL returned torque.
            out = x.mul(x.mul(out,clutch),throttle) if pe else x.mul(out,f32(x.mul(throttle,clutch)))
            if mutation in ('torque_return','pe_torque_return'):
                out = f32(out)
    elif mode == 2:
        out = gear(x,pe,a,b)
        if mutation == 'gear_ratio_return':
            out = f32(out)
    elif mode == 3:
        # Reverse: CALL template gear(1), FMUL m32 1.2, RET ST0.
        # 68279D / 62C86F / 82A072C; index 14, fractional part kept.
        q = x.div(F(1),F(7))
        if pe:
            q = f32(q)
        frac = x.sub(x.mul(q,F(100)),F(14))
        out = x.mul(x.add(x.mul(x.sub(F(1),frac),a),x.mul(frac,b)),literal('1.2'))
        if mutation == 'reverse_ratio_return':
            out = f32(out)
    else:
        # Zero root velocity: turn=1.5; positive-side differential RPM:
        # FLD turn; FMUL steer; FSUBR 1; FMUL input; RET ST0.
        # PE 6293A8..62941C / ELF 82A39EF..82A3A45, inside the clamps.
        out = x.mul(x.sub(F(1),x.mul(literal('1.5'),a)),b)
        if mutation == 'differential_return':
            out = f32(out)
    return out


def tick(x, v, mutation=None):
    # Clutch: PE 62C174 FDIV dt/T, FADD ST0; ELF 829FFA9 FADD dt,
    # FDIV T. FADD old; FSTP. Light 829FE21..33 / PE 62C3F1:
    # FABS; FMUL .9; FADD .1; FSTP.
    dt,time,old,rpm,dampen,input_value,fx,fy,fz = v
    pe = x.p != 64
    half = x.div(dt,time)
    step = x.add(half,half) if pe else x.div(x.add(dt,dt),time)
    if mutation == 'clutch_step':
        step = f32(step)
    clutch = f32(x.add(old,step))
    light = x.mul(abs(rpm),literal('.9'))
    if mutation == 'light_product':
        light = f32(light)
    light = f32(x.add(light,literal('.1')))
    # Sprint: FDIVR 12; PEs pass m32 to scale helper; ELF holds ST0
    # (829FBB2); each vector scale stores all components. Last-gear input
    # subtraction kept only in ELF (829FD34..7E). Bounds FADD/FSUB kept.
    scale = x.div(F(12),dampen)
    if pe or mutation == 'sprint_divisor':
        scale = f32(scale)
    force = [f32(x.mul(f32(x.mul(a,scale)),literal('.731917'))) for a in (fx,fy,fz)]
    if mutation == 'sprint_nan' and isinstance(input_value,float) and isnan(input_value):
        input_value = F(0)
    if pe and isinstance(input_value,float) and isnan(input_value):
        input_value = F(0)
    if input_value < 0:
        input_value = F(0)
    if input_value > 1:
        input_value = F(1)
    factor = x.sub(F(1),input_value)
    if pe or mutation == 'sprint_factor':
        factor = f32(factor)
    force = [f32(x.mul(a,factor)) for a in force]
    height = x.add(pow2(-26),F(2))
    if mutation == 'sprint_height':
        height = f32(height)
    height = x.sub(height,F(1))
    if mutation == 'sprint_height':
        height = f32(height)
    modifier = literal('.31917') if height > 1 else F(1)
    return [clutch,light]+force+[f32(x.mul(a,modifier)) for a in force]


def engine_outputs(x, v, mutation=None):
    a,b,diff,scale = v
    pe = x.p != 64
    g = gear(x,pe,a,b)
    if mutation == 'current_ratio_return':
        g = f32(g)
    r = x.div(f32(x.mul(F(7,2),diff)),g)
    if x.p == 24 or mutation == 'current_ratio_return':
        r = f32(r)
    torque = x.mul(literal('.7319'),F(180))
    feedback = f32(x.div(f32(x.mul(f32(r) if mutation=='engine_feedback_returns' else r,scale)),
                         f32(torque) if mutation=='engine_feedback_returns' else torque))
    count,old = literal('.371'),literal('.7319')
    smooth = f32(x.div(x.mul(x.add(x.mul(old,count),feedback),literal('.99000001')),x.add(count,F(1))))
    drive = x.mul(r,literal('1.1'))
    if mutation == 'engine_drive_scale':
        drive = f32(drive)
    return [f32(x.mul(r,scale)),feedback,smooth]+[f32(x.mul(literal(t),drive)) for t in ('.31917','.731917','-.51917')]


def tracked(x, v):
    a,b,diff,steer,throttle,clutch = v
    pe = x.p != 64
    # ELF 82A39EF..82A3A45 keeps differential RPM in ST0. ELF 836D6F8
    # stores ratio, then 836D721 multiplies live RPM; PE 69A32E/69A338
    # stores RPM before multiplying live ratio.
    rpm = x.mul(x.sub(F(1),x.mul(literal('1.5'),steer)),throttle)
    ratio = x.div(f32(x.mul(F(7,2),diff)),gear(x,pe,a,b))
    rpm = f32(x.mul(ratio,f32(rpm))) if pe else x.mul(f32(ratio),rpm)
    k = x.sub(F(1),x.mul(clutch,literal('.5')))
    if pe:
        k = f32(k)
    return [f32(x.mul(rpm,k))]


def replay_row(name, precision, inputs):
    """Recompute a row from exactly the input words consumed by the C++ fixture."""
    x = X87(precision)
    pe = precision != 64
    v = [decoded(bits(a)) for a in inputs]
    if name == 'Head':
        return head(x,v[:3],v[3:6],v[6],pe)
    if name == 'Drive':
        return friction(x,v[:3],v[3:6],v[6:9],v[9:12],v[12],pe,True)
    if name == 'Contact':
        return contact(x,v[:3],v[3:6],*v[6:10],pe)
    return {'Engine':engine_outputs,'Tracked':tracked,'Driven':driven,'Lateral':lateral,
            'Travel':spring_projection,'Tick':tick}[name](x,v)


def check_rows(rows):
    # This must inspect the captured rows, not the caller's current local input.
    # It catches aliasing and values rounded/changed during header serialization.
    for name, values in rows.items():
        for index, (precision, inputs, outputs) in enumerate(values):
            actual = tuple(map(bits,replay_row(name,precision,inputs)))
            expected = tuple(map(bits,outputs))
            assert actual == expected, (name,index,precision,'serialized input/output mismatch',actual,expected)


def generate():
    from wheel_mutations import ARMS
    # Two binary32 significands (24 bits each) and 3.5 = 7*2^-1
    # need at most 51 bits before the common final RPM multiply. This
    # certifies that rpm_order is an identity at PC53 for finite operands.
    assert (((1<<24)-1)**2*7).bit_length()==51
    arms = {24:'client',53:'pe',64:'native'}
    witnesses = {(p,n):0 for p,arm in arms.items() for n in ARMS if arm in ARMS[n]}
    def prove(p, name, original, mutated):
        if (p,name) in witnesses and list(map(bits,original)) != list(map(bits,mutated)):
            witnesses[p,name] += 1
    def append(name, p, inputs, function, mutations):
        if name == 'Driven' and len(inputs) == 25:
            inputs = inputs + [F(1,2),F(0),F(1),F(0),F(0),F(0),F(2)]
        if name == 'Drive' and len(inputs) == 12:
            inputs = inputs + [F(1)]
        baseline = function(None)
        rows[name].append(golden_row(p, inputs, baseline))
        for mutation in mutations:
            if (p,mutation) in witnesses:
                prove(p,mutation,baseline,function(mutation))
    rng = random.Random(0x836C380)
    def sample(lo, hi):
        return literal(lo + (hi - lo) * rng.random())
    rows = {name: [] for name in ('Head', 'Drive', 'Contact', 'Engine', 'Tracked', 'Driven', 'Travel', 'Tick', 'Lateral')}
    getters = []
    for p in (24, 53, 64):
        x, pe = X87(p), p != 64
        for _ in range(16):
            speed = [sample(-2, 2) for _ in range(3)]
            n = [sample(-.4, .4), sample(.3, .9), sample(-.4, .4)]
            g = sample(-15, -5)
            append('Head',p,speed+n+[g],lambda m:head(x,speed,n,g,pe,spill_y=m=='head_y_store',gravity_division=m=='gravity_division'),
                   ('head_y_store','gravity_division'))
            slip = [sample(-3, 3) for _ in range(3)]
            forward, right = [sample(-1, 1) for _ in range(3)], [sample(-1, 1) for _ in range(3)]
            append('Drive',p,slip+n+forward+right,lambda m:friction(x,slip,n,forward,right,F(1),pe,True,spill_drive=m=='drive_force_store'),('drive_force_store',))
        # Exact half-way s values expose the PE's multiply association after FST m32.
        selected = []
        for _ in range(2000):
            k, j = rng.randrange(4097, 5791, 2), rng.randrange(2901, 3301, 2)
            if k * j >= 2**24 or 2 * j <= k:
                continue
            w, other = F(k * j, 2**23), F(2*j*j-k*j, 2**23)
            speed = [sample(-3, 3) for _ in range(3)]
            n = [sample(.1, .4), sample(.7, .9), sample(.1, .4)]
            coeff, elastic = literal('.719137'), literal('.319173')
            args = speed, n, w, other, coeff, elastic, pe
            out = contact(x, *args)
            changed = p == 53 and (list(map(bits, out)) != list(map(bits, contact(x, *args, old_weight=True))) or
                                   list(map(bits, out)) != list(map(bits, contact(x, *args, spill_yz=True))))
            if p != 53 or changed:
                selected.append(golden_row(p, speed+n+[w,other,coeff,elastic], out))
                if len(selected) == 16:
                    break
        assert len(selected) == 16
        rows['Contact'] += selected
        if p == 53:
            for _, v, original in selected:
                args = v[:3],v[3:6],*v[6:10],True
                prove(p,'contact_weight_order',original,contact(x,*args,old_weight=True))
                prove(p,'contact_tangent_store',original,contact(x,*args,spill_yz=True))
        for _ in range(16):
            a, b, diff, scale = [sample(.1, 3) for _ in range(4)]
            # ELF 82A269C / PE 62A357 returns live. Probe consumes it with FMUL
            # before its FST, so a float-return regression is observable.
            # feedbackLoop 62AC23..4A / 82A153F..68: live ratio*along; FSTP;
            # live torque; FDIVR stored numerator; FSTP.
            # PE 62ACF9..62AD22 / ELF 82A1662..82A1686 retain n+1 despite FST.
            # updatePhysics PE 62B44C / ELF 82A2556: ratio*stored scalar stays
            # in ST0 through all three forward products, each followed by FSTP m32.
            v = [a,b,diff,scale]
            append('Engine',p,v,lambda m:engine_outputs(x,v,m),('current_ratio_return','engine_feedback_returns','engine_drive_scale'))
            steer, throttle, clutch = [sample(.1, .4) for _ in range(3)]
            v = [a,b,diff,steer,throttle,clutch]
            rows['Tracked'].append(golden_row(p,v,tracked(x,v)))
        saved_rng = rng.getstate()
        # These return checks compare the complete retained significand, not a
        # float copy. A 64-bit integer plus an exact power of two encodes ST0.
        for mode, mutations in ((0,('template_torque_return',)),(1,('torque_return','pe_torque_return')),
                                (2,('gear_ratio_return',)),(3,('reverse_ratio_return',)),(4,('differential_return',))):
            v = list(map(literal,('.1234567','1.234567','.819137','.731917'))) if mode<2 else list(map(literal,('.231917','.431917','.819137','.731917')))
            value = getter(x,mode,v)
            e = exponent(abs(value))-p+1
            significand = int(value/pow2(e))
            getters.append((p,mode,tuple(v),significand,e))
            for mutation in mutations:
                if (p,mutation) in witnesses:
                    assert getter(x,mode,v,mutation) != value, (p,mutation,'no retained-return witness')
                    witnesses[p,mutation] += 1
        for i in range(64):
            v = [sample(-.4,.4),sample(.3,.9),sample(-.4,.4)]+[sample(-3,3) for _ in range(3)]+[sample(-1,1) for _ in range(6)]
            v += [sample(-15,-5),F(500),sample(10,2000),sample(.1,5),sample(.1,5),sample(.5,40),sample(0,50),sample(.01,5),sample(0,1),sample(.3,2),sample(.1,2),F(4000),sample(.1,20)]
            append('Driven',p,v,lambda m:driven(x,v,m),('drive_order','feedback_chain','rpm_order','feedback_order','first_wheel_return','scaled_friction_spills'))
            v = list(map(literal,('.173917','.819137','.391731')))+[sample(.4,.8),sample(.3,.6),sample(-.2,.1)]+list(map(literal,('.19317','.27139','-.0817')))
            append('Travel',p,v,lambda m:spring_projection(x,v,m),('spring_order','spring_precision'))
            v = [sample(.0001,.02),literal('.719137'),literal('.731917'),sample(0,.9),sample(.7,1),sample(.01,.1)]+list(map(literal,('.3','.8','.4')))
            append('Tick',p,v,lambda m:tick(x,v,m),('clutch_step','light_product','sprint_divisor','sprint_factor','sprint_height'))
        # Cancellation exposes the feedback addition order at the *register*
        # width. Equal/opposite x/y products have 72 significant input bits;
        # z is too small to survive addition to y, but survives (y+x)+z.
        a,b,c = literal('1.731917'),literal('-7.31917e-22'),literal('.731917')
        v = [F(0),F(1),F(0),b,F(0),-a,a,a,b,a,-a,c]
        v += [F(0),F(500),F(0),F(1),F(1),F(1),F(0),literal('.231917'),F(0),literal('.819137'),F(1),F(4000),F(0)]
        append('Driven',p,v,lambda m:driven(x,v,m),('feedback_order','scaled_friction_spills'))
        if p == 64:
            trace = {}
            driven(x,v,trace=trace)
            assert all(a != b for a,b in zip(trace['products'],trace['exact_products'])), 'feedback witness must round all three FMULs'
            px,py,pz = trace['products']
            assert trace['dot'] != x.add(x.add(pz,py),px)
        v = [F(1)]*3+[-pow2(80),pow2(80),F(1,2)]+[F(0)]*3
        append('Travel',p,v,lambda m:spring_projection(x,v,m),('spring_order',))
        # Choose FST half-way cases; random ordinary clutch steps often round
        # identically before and after adding the old clutch value.
        for _ in range(8192):
            if (p,'clutch_step') not in witnesses or witnesses[p,'clutch_step']:
                break
            v = [sample(.0001,.02),literal('.719137'),literal('.731917'),literal('.5'),literal('.71917'),literal('.03')]+list(map(literal,('.3','.8','.4')))
            if list(map(bits,tick(x,v))) != list(map(bits,tick(x,v,'clutch_step'))):
                append('Tick',p,v,lambda m:tick(x,v,m),('clutch_step',))
        for _ in range(512):
            if (p,'gravity_division') not in witnesses or witnesses[p,'gravity_division']:
                break
            speed = [sample(-2,2) for _ in range(3)]
            n = [sample(-.4,.4),sample(.3,.9),sample(-.4,.4)]
            g = sample(-15,-5)
            if list(map(bits,head(x,speed,n,g,pe))) != list(map(bits,head(x,speed,n,g,pe,gravity_division=True))):
                append('Head',p,speed+n+[g],lambda m:head(x,speed,n,g,pe,gravity_division=m=='gravity_division'),('gravity_division',))
        # The runtime's existing NaN cases exercise these exact compare flags.
        # FUCOM unordered: C0=C2=C3=1 (CF=PF=ZF=1 after FUCOMI).
        nan = float('nan')
        v = [F(0),F(1),F(0)]+[F(0)]*3+[F(0),F(0),F(1),F(1),F(0),F(0)]
        v += [F(0),F(500),F(0),nan,F(1),F(1),F(0),literal('.2'),F(0),F(1),F(1),F(4000),F(1)]
        append('Driven',p,v,lambda m:driven(x,v,m),('rpm_nan_rules','rpm_magnitude','rpm_agreement'))
        # With NaN gear and old spin 1, the ELF wheel becomes zero only because
        # 836B92E..836B963 also propagates the NaN gear into drive torque. A
        # finite torque would keep spin 1 through computeWheelSpeed instead.
        # NaN spin with finite gear is also needed for the PE magnitude rule.
        v[15],v[24] = F(1),nan
        append('Driven',p,v,lambda m:driven(x,v,m),('rpm_nan_rules','rpm_magnitude','rpm_agreement'))
        v = list(map(literal,('.001','.719137','.731917','.5','.71917')))+[nan]+list(map(literal,('.3','.8','.4')))
        append('Tick',p,v,lambda m:tick(x,v,m),('sprint_nan',))
        # BF2.exe 5CA300 TEST AH,41 / JP, ELF UCOMISS / JB: project NaN.
        # The runtime's normal-NaN cases store NaN spin rather than finite.
        # This projection witness does not establish lateral-arm coverage.
        axes, normal = [F(1),F(2),F(3)],[nan,F(1),F(0)]
        prove(p,'projection_nan',projection(x,axes,normal,pe),projection(x,axes,normal,pe,old_nan=True))
        # BF2.exe 4639EB JNP / ELF 83666A4 JA do not skip NaN normalization:
        # dividing all axes by sqrt(NaN) gives NaN in the initially finite axes.
        v = [nan,literal('.7'),literal('.2')]+[F(0)]*6
        prove(p,'spring_nan',spring_projection(x,v),spring_projection(x,v,'spring_nan'))
        # 6821AB / 62C2C0 / 829FEFC skip unordered velocity. The fixture has
        # forward.y=.8 (slope gate false), so shift must remain zero.
        v,forward = [nan,F(0),F(0)],list(map(literal,('.3','.8','.4')))
        prove(p,'upshift_nan',upshift(x,v,forward),upshift(x,v,forward,'upshift_nan'))
        # 68218F / 62C2A4 sums z+y+x; the mutated helper sums x+y+z.
        velocity = [pow2(100),-pow2(100),F(1)]
        prove(p,'upshift_order',upshift(x,velocity,[F(1)]*3),upshift(x,velocity,[F(1)]*3,'upshift_order'))
        # 651EF4 / 60A3E6 / 82A5F94 clamp unordered RPM to 1 before
        # indexing. Without that branch CVTT/FIST yields the invalid index.
        prove(p,'torque_nan',torque_index(x,nan),torque_index(x,nan,'torque_nan'))
        # Engineered cancellation: at PC53/64, 2^80+1 loses the one while
        # 2^80-2^80+1 retains it. Normal (1,1,1) makes nn=3 exactly.
        # Head expectations follow 836C380's y,x,z dot (PE 5CA317 x,z,y),
        # FDIV nn, three FSTs, tangent subtraction, friction and *30 stores.
        speed,n,g = [pow2(80),-pow2(80),F(1)],[F(1)]*3,F(0)
        append('Head',p,speed+n+[g],lambda m:head(x,speed,n,g,pe),())
        # nn = epsilon + 2^-52: ELF's m32 test rounds to epsilon and refuses
        # projection (836B58C/5A8); testing the live nn would project instead.
        speed,n = [F(1)]*3,[pow2(-12),pow2(-12),pow2(-26)]
        append('Head',p,speed+n+[g],lambda m:head(x,speed,n,g,pe),())
        # Long and lateral cancellation separately expose each dot association
        # at 6988F4..698970 / 836B1DA..836B28A, then the curve/store sequence.
        slip = [F(1),pow2(80),-pow2(80)] if pe else [pow2(80),-pow2(80),F(1)]
        for f,r in (([F(1)]*3,[F(0)]*3),([F(0)]*3,[F(1)]*3)):
            v = slip+[F(0),F(1),F(0)]+f+r+[literal('.719137')]
            append('Drive',p,v,lambda m:friction(x,slip,v[3:6],f,r,v[12],pe,True),())
        # ELF 836B114 FCMOVBE selects the finite floor on unordered slip;
        # multiplying by the zero sign gives zero. PEs retain NaN.
        slip,n,f,r = [nan,F(1),F(0)],[F(0),F(1),F(0)],[F(1),F(0),F(0)],[F(0),F(0),F(1)]
        append('Drive',p,slip+n+f+r,lambda m:friction(x,slip,n,f,r,F(1),pe,True),())
        # 836C0E7..836C31A keeps lateral differences through ll and dot;
        # 836C18D's unordered JB must project NaN. Both grip selectors use
        # the same spin write, while permanent grip omits friction.
        if p == 64:
            # Normal-NaN projection with finite identity axes. UCOMISS sets CF=1
            # at 836B5A5/836C0A5, so both JB sites (836B5A8/836C0A8) project;
            # 836C18D also projects the resulting unordered lateral length. The
            # subtractions, dot and FDIV propagate NaN to the spin FSTP at 836C2C5.
            # Permanent grip 0x80 with grip 0 skips computeFriction at 836C250:
            # FLDZ 836B627 and FSTs 836B67F/68F/695 leave all friction words +0;
            # 836BD6F/73/77 multiply each by +30 before their stores.
            # If the two normal projections instead refuse NaN, tangent=(1,2,3),
            # lateral=(1,0,0), force=(0,2,3), and spin=3/0.5=6 (0x40c00000).
            rows['Lateral'].append(golden_row(p,
                [nan,F(1),F(0), F(1),F(2),F(3), F(0),F(0),F(1), F(1),F(0),F(0),
                 F(0),F(1,2),F(128)], [nan,F(0),F(0),F(0)]))
        for mode in (4,128):
            for right in ([literal('.719137'),literal('.231917'),literal('-.319173')],
                          [nan,F(0),F(1)]):
                v = list(map(literal,('.173917','.819137','.391731','.731917','-.319173','1.719137',
                                     '.19317','.27139','.819137')))+right+[literal('-9.82'),literal('.731917'),F(mode)]
                append('Lateral',p,v,lambda m:lateral(x,v,m),('lateral_nan',))
        # Non-power-of-two radius drives each slope/rolling/feedback FMUL.
        # Resistance additions each FST m32 (836BA26..47); first-gear slope
        # multiplies the modifier before slopeTorque (836BEA7). Every expected
        # word below is obtained by the instruction stages in driven(), with
        # the control words serialized as part of the row.
        v = list(map(literal,('.173917','.819137','.391731','.731917','-.319173','1.719137',
            '.19317','.27139','.819137','.719137','.231917','-.319173',
            '-9.82','500','173.917','.731917','1.31917','17.1931','.731917','.231917',
            '.319173','.819137','.719137','4000','1.719137')))
        controls = list(map(literal,('.731917','0','1','0','3.71917','7.31917','2')))
        for throttle,brake,gear_index in ((1,0,2),(0,0,2),(0,1,2),(1,1,2),(1,0,1)):
            q = v+list(controls)
            q[27],q[28],q[31] = F(throttle),F(brake),F(gear_index)
            append('Driven',p,q,lambda m:driven(x,q,m),())
        # Non-zero accumulation: 836BD2B uses live RPM, while each PE FSTs
        # it first. Cancel the rounded RPM with its own float negative to expose
        # the ELF residual deterministically, rather than chance at a half-ulp.
        q = v+list(controls)
        q[26] = -driven(x,q)[1]
        append('Driven',p,q,lambda m:driven(x,q,m),())
        # Cancel a stored radius product with itself. ELF 836BAEE/BAF1 uses
        # FST then FSUB on the live product (x); PE 6E50CE keeps z live too.
        # Prematurely storing either product makes the residual force zero.
        for axis in (0,2):
            spin,radius = literal('.731917'),literal('.719137')
            f,r,speed = [F(0)]*3,[F(0)]*3,[F(0)]*3
            f[axis],r[2-axis],speed[axis] = F(1),F(1),f32(spin*radius)
            q = [F(0),F(1),F(0)]+speed+f+r
            q += [F(0),F(500),F(0),F(1),F(1),F(1),F(0),F(0),F(0),F(1),F(1),F(4000),spin]
            q += [radius,F(0),F(1),F(0),F(0),F(0),F(2)]
            append('Driven',p,q,lambda m:driven(x,q,m),())
        rng.setstate(saved_rng)
    for name in check_spring():
        witnesses[64,name] += 1
    missing = [(arms[p],name) for (p,name),count in witnesses.items() if not count]
    assert not missing, 'no distinguishing arithmetic witness: ' + str(missing)
    check_rows(rows)
    for p,mode,v,significand,e in getters:
        actual = getter(X87(p),mode,[decoded(bits(a)) for a in v])
        assert actual == significand*pow2(e), (p,mode,'serialized getter mismatch')
    out = ['// [TEMP] Generated by wheel_goldens.py; instruction-derived binary32 stores.',
           '// Precision: client 24, Windows dedicated 53, native dedicated 64.',
           '#ifndef BF2_TESTS_WHEEL_GOLDENS_H', '#define BF2_TESTS_WHEEL_GOLDENS_H',
           'namespace wheel_goldens {']
    for name, values in rows.items():
        ni, no = len(values[0][1]), len(values[0][2])
        out += [f'struct {name} {{ unsigned precision; unsigned input[{ni}], output[{no}]; }};',
                f'static const {name} {name.lower()}[] = {{']
        for p, inputs, outputs in values:
            encode = lambda v: ','.join(f'0x{bits(a):08x}u' for a in v)
            out.append(f'    {{{p}, {{{encode(inputs)}}}, {{{encode(outputs)}}}}},')
        out.append('};')
    out += ['struct Getter { unsigned precision, mode; unsigned input[4]; unsigned long long significand; int exponent; };',
            'static const Getter getters[] = {']
    for p,mode,v,s,e in getters:
        encode = ','.join(f'0x{bits(a):08x}u' for a in v)
        out.append(f'    {{{p}, {mode}, {{{encode}}}, 0x{s:x}ull, {e}}},')
    out.append('};')
    out += ['} // namespace wheel_goldens', '#endif', '']
    return '\n'.join(out),witnesses,sum(map(len,rows.values()))+len(getters)


def check_spring():
    # Independent ELF controls: 82AADC3 FDIVR numerator; FSTP ratio;
    # 82AADE6 CALL RPM; FMUL ratio; 82AAE04 FMUL clutch; FSUBR 1;
    # FMUL oldSpin; FADDP; FST copy for epsilon (ST0 retained);
    # 82AAE47 FLD dt; FMUL 30; FSUB oldSpin; FMUL inertia; FMULP;
    # FADD oldSpin; FSTP wheelSpin. Root velocity is zero, so turn is 1.5.
    x, c = X87(64), X87(24)
    diff = literal(struct.unpack('<f',struct.pack('<I',0x3f0bc6a8))[0])
    verified = []
    for i, expected, variant, changed in ((28,0x3efca87f,'gear',0x3efca880),
                                          (57,0x3efce67f,'rpm',0x3efce67e)):
        throttle = c.add(literal('.31917'),c.mul(F(i),literal('.001731')))
        steer = c.add(literal('.21739'),c.mul(F(i),literal('.000719')))
        gear_value = x.mul(c.add(literal('.731917'),c.mul(F(i),literal('.001917'))),literal('1.2'))
        rpm = x.mul(x.sub(F(1),x.mul(literal('1.5'),steer)),throttle)
        for mode, golden in (('live',expected),(variant,changed)):
            ratio = f32(x.div(f32(x.mul(F(7,2),diff)),f32(gear_value) if mode=='gear' else gear_value))
            driven = x.mul(f32(rpm) if mode=='rpm' else rpm,ratio)
            old = f32(x.mul(literal('.99'),F(1,2)))
            blend = x.mul(x.mul(literal(1/30),F(30)),literal('.1'))
            assert bits(x.add(x.mul(x.sub(driven,old),blend),old)) == golden
        assert expected != changed
        verified.append('spring_' + variant + '_return')
    return verified


if __name__ == '__main__':
    from wheel_mutations import SYNTHETIC_PROOFS
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--write', action='store_true')
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    path = Path(__file__).with_suffix('.h')
    generated,witnesses,count = generate()
    if args.write:
        path.write_text(generated)
    else:
        assert path.read_text() == generated, 'golden header needs regeneration'
    for p,arm in ((24,'client'),(53,'pe'),(64,'native')):
        for (precision,name),total in witnesses.items():
            if precision==p:
                kind = 'synthetic call(s)' if name in SYNTHETIC_PROOFS else 'golden(s)'
                print(f'{name}: {total} distinguishing {kind} ({arm})')
        print(f'{arm}: {sum(precision==p for precision,name in witnesses)} mutation proofs passed')
    print(f'wheel instruction goldens: {count} vectors, exact rounding and serialized inputs verified')
