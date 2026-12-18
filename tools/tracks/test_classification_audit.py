"""Synthetic boundary and negative-evidence checks for classification auditing."""
import unittest
import struct

import classification_audit as a
from test_client_classify import ins


class Image:
    data = b'\xB8\x01\x00\x00\x00\xC3'
    imports = {}

    def off(self, address):
        return address - 16

    def section(self, address):
        return '.text'


class ClassificationAudit(unittest.TestCase):
    def test_long_instruction_bytes_and_aliases(self):
        decoded = a.decode_listing('  401000: c7 05 01 00 00 00 00 00 00 00\tmov\tdword ptr [1], 0\n')
        self.assertEqual(decoded[0x401000][0], bytes.fromhex('c7 05 01 00 00 00 00 00 00 00'))
        for left, right in (('JC', 'JB'), ('SETC', 'SETB'), ('JNC', 'JAE'), ('JNZ', 'JNE')):
            self.assertEqual(a.mnemonic(left), a.mnemonic(right))

    def test_entry_requires_size_instruction_boundary_and_actual_image_bytes(self):
        metadata, ranges = {16: {'size': '6'}}, {16: [(16, 6)]}
        funcs = {16: [ins('MOV', 'EAX', '0x1', address=16), ins('RET', address=21)]}
        raw = {16: (Image.data[:5], 'MOV', 'eax, 1'), 21: (b'\xC3', 'RET', '')}
        def check(size=6, md=metadata, rg=ranges, decoded=raw):
            return a.entry_error(16, size, md, rg, funcs, Image(), decoded)
        self.assertEqual(check(), '')
        self.assertIn('not an exported', check(md={}))
        self.assertIn('zero-size', check(size=0))
        self.assertIn('recorded size', check(size=5))
        self.assertIn('recorded size', check(rg={16: [(16, 5)]}))
        self.assertIn('not a raw', check(decoded={16: raw[16]}))
        self.assertIn('bytes differ', check(decoded={**raw, 21: (b'\x90', 'RET', '')}))
        self.assertIn('mnemonic mismatch', check(decoded={**raw, 21: (b'\xC3', 'NOP', '')}))

    def test_internal_jump_is_not_a_library_call(self):
        body = [ins('JMP', '0x14', address=16), ins('RET', address=20)]
        self.assertFalse(a.calls(body, Image(), {16: body}))
        body[0] = ins('CALL', '0x14', address=16)
        self.assertEqual(a.calls(body, Image(), {16: body}), [(20, '')])

    def test_interior_switch_block_is_not_a_generated_function(self):
        row = dict(class_name='compiler', member='switch/shared-tail fragment')
        proof, error = a.generated_shape(row, [ins('RET')], Image(), {}, {})
        self.assertFalse(proof)
        self.assertIn('interior', error)

    def test_descriptor_name_cannot_classify_arbitrary_getter(self):
        row = dict(class_name='descriptor', member='getInstanceCount')
        proof, _ = a.generated_shape(row, [ins('MOV', 'EAX', '0x1'), ins('RET')], Image(), {}, {})
        self.assertFalse(proof)  # A counter requires writable static storage.

    def test_upstream_name_without_binary_operation_is_not_evidence(self):
        row = dict(member='codec')
        definitions = {'codec': [('Speex', 'fixture.c', 'return otherCodec();')]}
        self.assertEqual(a.source_proof(row, [ins('RET')], Image(), {}, definitions, {}), ('', ''))
        body = [ins('CALL', '0x20'), ins('RET')]
        self.assertEqual(a.source_proof(row, body, Image(), {}, definitions, {32: 'otherCodec'})[0], 'Speex')

    def test_crc_getter_requires_entire_polynomial_table(self):
        class CrcImage(Image):
            def section(self, address):
                return '.rdata'
        table = []
        for n in range(256):
            crc = n
            for _ in range(8):
                crc = crc >> 1 ^ (0xEDB88320 if crc & 1 else 0)
            table.append(crc)
        pe = CrcImage()
        pe.data = struct.pack('<256I', *table)
        body = [ins('MOV', 'EAX', '0x10'), ins('RET')]
        row = {'member': 'get_crc_table'}
        self.assertEqual(a.source_proof(row, body, pe, {}, {}, {})[0], 'zlib')
        pe.data = pe.data[:-1] + bytes([pe.data[-1] ^ 1])
        self.assertEqual(a.source_proof(row, body, pe, {}, {}, {}), ('', ''))


if __name__ == '__main__':
    unittest.main()
