"""[TEMP] Golden input capture and ELF unordered wheel/RPM stores."""
from fractions import Fraction as F
import unittest

import wheel_goldens as goldens


class GoldenInputTests(unittest.TestCase):
    def inputs(self):
        # ELF 836B4A0: upright driven wheel, zero translation/torque/resistance,
        # unit gear/differential/inertia/material/friction, NaN old wheel spin.
        return list(map(goldens.decoded, (
            0,0x3f800000,0, 0,0,0, 0,0,0x3f800000, 0x3f800000,0,0,
            0,0x43fa0000,0,0x3f800000,0x3f800000,0x3f800000,0,
            0x3e4ccccd,0,0x3f800000,0x3f800000,0x457a0000,0x7fc00000)))

    def test_unordered_wheel_speed_becomes_zero_before_finite_rpm_factor(self):
        # 836B3DF/3ED FUCOMI: unordered CF=PF=ZF=1; JA is not taken,
        # FCMOVBE selects zero sign. 836B40E/410 selects zero magnitude.
        # Both wheel-speed calls return zero. 836BCED sees |0| <= maxSpin;
        # 836BCFF keeps |0|. 836BD11 compares 0 with RPM 0, so JBE takes
        # 836BE88; 836BD25 stores wheel 0; 836BD2B/37 add/store RPM 0.
        v = self.inputs()
        self.assertEqual(goldens.wheel_step(goldens.X87(64),v[24],F(0),F(0),F(2),False),0)
        self.assertEqual(tuple(map(goldens.bits,goldens.driven(goldens.X87(64),v))),(0,)*5)

    def test_nan_gear_input_is_captured_before_creating_nan_spin_input(self):
        v = self.inputs()
        v[15],v[24] = v[24],F(1)
        output = goldens.driven(goldens.X87(64),v)
        row = goldens.golden_row(64,v,output)
        # The stored wheel is zero but 836BCC5/7 produce a NaN RPM factor.
        # 836BD11 is unordered, JBE accepts it, 836BD37 stores NaN RPM.
        self.assertEqual(tuple(map(goldens.bits,row[2])),(0,0x7fc00000,0,0,0))
        v[15],v[24] = F(1),v[15]
        output[1] = F(0)
        self.assertEqual(goldens.bits(row[1][15]),0x7fc00000)
        self.assertEqual(goldens.bits(row[1][24]),0x3f800000)
        self.assertEqual(goldens.bits(row[2][1]),0x7fc00000)
        goldens.check_rows({'Driven':[row]})

    def test_serialized_replay_rejects_stale_expectations(self):
        v = self.inputs()
        # Match the original defect: finite-gear/NaN-spin input with expectations
        # computed earlier from NaN gear/finite spin. Only ELF distinguishes the
        # outputs; both Windows images yield NaNs for either set of inputs.
        source = list(v)
        source[15],source[24] = v[24],F(1)
        stale = goldens.driven(goldens.X87(64),source)
        with self.assertRaisesRegex(AssertionError,'serialized input/output mismatch'):
            goldens.check_rows({'Driven':[(64,v,stale)]})


if __name__ == '__main__':
    unittest.main()
