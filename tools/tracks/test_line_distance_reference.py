"""[TEMP] [CHOSEN, not recovered] Image-independent oracle-data checks."""
import hashlib
import unittest
import line_distance_reference as reference


class LineDistanceReferenceTests(unittest.TestCase):
    def test_committed_program_and_constants(self):
        self.assertEqual(hashlib.sha256(reference.OUTPUT.read_bytes()).hexdigest(),
                         "1e1406b2e4ff54114af2dce7472710ae6bf972810ef369427c2898283b6f5557")
        self.assertEqual(hashlib.sha256(reference.CAPSULE_OUTPUT.read_bytes()).hexdigest(),
                         "f5b3cca587a54b2b82e4b06dfd014671cc3a8c0ecc9d41bd5c108e2753f9f9fd")
        self.assertEqual(hashlib.sha256(reference.BASIS_OUTPUT.read_bytes()).hexdigest(),
                         "84b4f0056ffc057871d1f8b3b50e7f54e5c59c63435f6d3ea1d67508e4c376c7")
        self.assertEqual(hashlib.sha256(reference.LOOK_OUTPUT.read_bytes()).hexdigest(),
                         "44402ec86e9da6b90f66de54ed687e52ca31548df09284631cdd2f84a6b90c2d")

    def test_capsule_indexed_store_and_integer_count(self):
        self.assertEqual(reference.classify("fstps", "(%eax,%ebx,4)"), ("StoreFloatPop",4,1,(0,0)))
        self.assertEqual(reference.classify("cmpl", "$0x2, %ebx"), ("CompareInteger",1,0,(-1,2)))
        self.assertEqual(reference.classify("movl", "%eax, 0x8(%esp)"), ("StoreRegister",0,0,(5,8)))
        self.assertEqual(reference.classify("ucomiss", "%xmm0, %xmm0"), ("CompareRegisters",6,6,(-1,0)))
        self.assertEqual(reference.classify("movl", "$0x0, (%esi)"), ("StoreImmediate",0,0,(8,0)))

    def test_memory_offsets_and_float_store(self):
        self.assertEqual(reference.classify("fstps", "-0x5c(%ebp)"), ("StoreFloatPop", 0, 0, (4, -92)))
        self.assertEqual(reference.memory("0x888ca8c"), (-1, 0x0888CA8C))

    def test_reverse_pop_spellings(self):
        self.assertEqual(reference.classify("fsubp", "%st, %st(2)")[:3], ("ReverseSubtractPop", 2, 0))
        self.assertEqual(reference.classify("fdivrp", "%st, %st(1)")[:3], ("DividePop", 1, 0))

    def test_unexpected_call_and_branch_refused(self):
        with self.assertRaises(ValueError):
            reference.classify("calll", "0x12345678")
        with self.assertRaises(ValueError):
            reference.classify("jmp", "0x083AAE40")

    def test_unknown_instruction_refused(self):
        with self.assertRaises(ValueError):
            reference.classify("fscale", "")


if __name__ == "__main__":
    unittest.main()
