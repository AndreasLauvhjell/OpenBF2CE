"""[CHOSEN, not recovered] Check oracle relocation refusal and private argument slots."""
from pathlib import Path
import struct
import unittest
from unittest.mock import patch
import ai_control_oracles as oracle


class OracleTests(unittest.TestCase):
    def image(self):
        image = bytearray(88)
        image[:6] = b"\x7fELF\x01\x01"
        struct.pack_into("<H", image, 18, 3)
        struct.pack_into("<I", image, 28, 52)
        struct.pack_into("<H", image, 44, 1)
        struct.pack_into("<8I", image, 52, 1, 84, 0x49cb2c, 0, 4, 4, 4, 4)
        struct.pack_into("<f", image, 84, 1.0)
        return bytes(image)

    def test_stack_argument_copy_is_private(self):
        with patch.object(Path, "read_bytes", return_value=self.image()), patch.object(oracle.subprocess, "check_output", return_value=" 2b1a00: fst dword ptr [ebp + 0x1c]\n 2b1a01: retl\n"):
            text = oracle.generate(Path("unused"))
        self.assertIn("std::memcpy(args, input, sizeof args)", text)
        self.assertIn("fst dword ptr [rdi + 20]", text)

    def test_unadmitted_calls_and_architecture_refuse(self):
        with patch.object(Path, "read_bytes", return_value=self.image()), patch.object(oracle.subprocess, "check_output", return_value=" 2b0c30: call 0x8000 <unknown>\n"):
            with self.assertRaisesRegex(ValueError, "unadmitted call"):
                oracle.generate(Path("unused"))
        with patch.object(Path, "read_bytes", return_value=b"not ELF"):
            with self.assertRaisesRegex(ValueError, "ia-32"):
                oracle.generate(Path("unused"))


if __name__ == "__main__":
    unittest.main()
