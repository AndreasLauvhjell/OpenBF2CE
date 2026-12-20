#!/usr/bin/env python3
"""[TEMP] [CHOSEN, not recovered] Independent standard-library Decimal cross-check.

Usage: python3 decimal_check.py PROBE EXISTING_BUILD_DIRECTORY [RANDOM_COUNT=32]
Scratch files are removed. Uses 120 decimal digits, then repeats at 170 digits.
Agreement is numerical evidence, not a rigorous Decimal error enclosure.
"""
import decimal
from decimal import Decimal as D
from fractions import Fraction
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def decode(b):
    s, e = struct.unpack('<QH', b)
    power = ((e & 32767) or 1) - 16383 - 63
    return (-D(s) if e & 32768 else D(s)) * D(2) ** power


def finite(b):
    s, e = struct.unpack('<QH', b)
    return (e & 32767) != 32767 and (not (e & 32767) or s >> 63)


def exact(b):
    s, e = struct.unpack('<QH', b)
    power = ((e & 32767) or 1) - 16383 - 63
    n = -s if e & 32768 else s
    return Fraction(n << power, 1) if power >= 0 else Fraction(n, 1 << -power)


def series(z, alternating):
    term = total = z
    square = z*z * (-1 if alternating else 1)
    for k in range(1, 10000):
        term *= square
        updated = total + term / (2*k+1)
        if updated == total:
            return total
        total = updated
    raise ArithmeticError('Decimal series did not converge')


def pi():
    return 16*series(D(1)/5, True) - 4*series(D(1)/239, True)


def atan(z, p):
    if z < 0:
        return -atan(-z, p)
    if z > 1:
        return p/2 - atan(1/z, p)
    if z > D('0.5'):
        return p/4 + series((z-1)/(z+1), True)
    return series(z, True)


def evaluate(op, x, y, p):
    if op in ('fsin', 'fcos', 'fptan'):
        if abs(x) >= D(2)**63:
            return x
        reduction_pi = D(int('3243f6a8885a308d3', 16))*D(2)**-64
        q = (x/(reduction_pi/2)).to_integral_value(rounding=decimal.ROUND_HALF_EVEN)
        z = x-q*(reduction_pi/2)
        values = []
        for cosine in (False, True):
            term = total = D(1) if cosine else z
            for k in range(1, 10000):
                a = 2*k-1 if cosine else 2*k
                term *= -z*z / (a*(a+1))
                updated = total+term
                if updated == total:
                    break
                total = updated
            else:
                raise ArithmeticError('Decimal trig did not converge')
            values.append(total)
        s, c = values
        s, c = ((s, c), (c, -s), (-s, -c), (-c, s))[int(q) % 4]
        return s if op == 'fsin' else c if op == 'fcos' else s/c
    if op == 'fpatan':
        if not x:
            return p/2 if y > 0 else -p/2 if y < 0 else D(0)
        a = atan(y/x, p)
        if x < 0:
            a += p if y >= 0 else -p
        return a
    if op == 'fyl2x':
        return y*x.ln()/D(2).ln()
    if op == 'fyl2xp1':
        return y*2*series(x/(2+x), False)/D(2).ln()
    if op == 'fsqrt':
        return x.sqrt()
    if op == 'f2xm1':
        z = x*D(2).ln()
        term = total = z
        for k in range(2, 10000):
            term *= z/k
            updated = total+term
            if updated == total:
                return total
            total = updated
    raise ValueError(op)


def rounded80(value):
    negative = value < 0
    f = Fraction(abs(value))
    if not f:
        return 0, 0
    n, d = f.numerator, f.denominator
    e = n.bit_length()-d.bit_length()
    if ((n < d << e) if e >= 0 else (n << -e < d)):
        e -= 1
    power = max(e-63, -16445)
    if power < 0:
        n <<= -power
    else:
        d <<= power
    q, r = divmod(n, d)
    if 2*r > d or (2*r == d and q & 1):
        q += 1
    if q.bit_length() > 64:
        q >>= 1
        power += 1
    exponent = power+63+16383 if q >> 63 else 0
    if exponent >= 32767:
        q, exponent = 1 << 63, 32767
    return q, exponent | (32768 if negative else 0)


def main():
    probe, build = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
    count = int(sys.argv[3]) if len(sys.argv) > 3 else 32
    checks = analytic = 0
    with tempfile.TemporaryDirectory(prefix='x87-decimal-', dir=build) as tmp:
        for op in ('fsin', 'fcos', 'fptan', 'fpatan', 'fyl2x', 'fyl2xp1', 'fsqrt', 'f2xm1'):
            inp, out = Path(tmp)/'input', Path(tmp)/'result'
            subprocess.run([str(probe), 'generate-specified', op, str(inp), str(count)], check=True, stdout=subprocess.DEVNULL)
            subprocess.run([str(probe), 'run', op, str(inp), str(out), 'software'], check=True, stdout=subprocess.DEVNULL)
            inputs, outputs = inp.read_bytes(), out.read_bytes()
            for offset in range(0, len(inputs), 20):
                a, b = inputs[offset:offset+10], inputs[offset+10:offset+20]
                actual = outputs[offset//2:offset//2+10]
                if not finite(a) or not finite(b) or not finite(actual):
                    continue
                if op == 'fpatan' and exact(a) > 0 and exact(b):
                    ratio = abs(exact(b)/exact(a))
                    units = ratio*(1 << 16445)
                    if ratio < Fraction(1, 1 << 100) and units.denominator == 2:
                        # The cubic correction is below the Decimal precision.
                        # Exact rational arithmetic and atan(r)<r decide this
                        # midpoint independently of the Decimal calculation.
                        q = units.numerator//2
                        if q.bit_length() <= 64:
                            expected = (q, (1 if q >> 63 else 0) | (32768 if exact(b) < 0 else 0))
                            if struct.unpack('<QH', actual) != expected:
                                raise AssertionError(('analytic atan midpoint', a.hex(), b.hex()))
                            analytic += 1
                            continue
                # Signed-zero quadrant/payload behavior is tested separately.
                with decimal.localcontext() as ctx:
                    ctx.prec = 170
                    if not decode(a) or not decode(actual) or (op == 'fpatan' and not decode(b)):
                        continue
                results = []
                for digits in (120, 170):
                    with decimal.localcontext() as ctx:
                        ctx.prec = digits
                        result = evaluate(op, decode(a), decode(b), pi())
                        results.append(rounded80(result))
                expected = struct.unpack('<QH', actual)
                if results[0] != results[1] or expected != results[1]:
                    raise AssertionError((op, offset//20, a.hex(), b.hex(), expected, results))
                checks += 1
    print(f'PASS: {checks} independent Decimal comparisons at 120 and 170 digits; {analytic} exact rational atan midpoint checks')


if __name__ == '__main__':
    main()
