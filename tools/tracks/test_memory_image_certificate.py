"""Synthetic PE32 certificates and adversarial controls; no retail admissions."""
from pathlib import Path
import struct
import tempfile
import unittest
import copy
import os

from memory_image_certificate import AddressMap, Certificate, certify
from memory_library_pair import exports, certificate_extents, MODULES
from pe_ledger import Image


def provider(string_offset=0):
    data = bytearray(0x1200)
    struct.pack_into('<I', data, 0x3c, 0x80)
    struct.pack_into('<HH', data, 0x84, 0x14c, 4)
    struct.pack_into('<H', data, 0x94, 224)
    opt = 0x98
    struct.pack_into('<H', data, opt, 0x10b)
    struct.pack_into('<I', data, opt+16, 0x1000)
    struct.pack_into('<I', data, opt+28, 0x10000000)
    struct.pack_into('<I', data, opt+92, 16)
    struct.pack_into('<II', data, opt+96, 0x2100, 0x80)
    struct.pack_into('<II', data, opt+96+5*8, 0x4000, 36)
    for i, (name, rva, size, raw, flags) in enumerate((
            (b'.text', 0x1000, 32, 0x400, 0x60000020),
            (b'.rdata', 0x2000, 0x200, 0x600, 0x40000040),
            (b'.data', 0x3000, 0x1000, 0x800, 0xc0000040),
            (b'.reloc', 0x4000, 0x100, 0xa00, 0x42000040))):
        header = opt+224+i*40
        data[header:header+len(name)] = name
        struct.pack_into('<IIII', data, header+8, size, rva, 0x200, raw)
        struct.pack_into('<I', data, header+36, flags)
    code = b'\x68'+(0x10002000+string_offset).to_bytes(4, 'little')
    code += b'\x68'+(0x10002020).to_bytes(4, 'little')+b'\xc3'
    data[0x400:0x400+len(code)] = code
    data[0x600+string_offset:0x606+string_offset] = b'hello\0'
    struct.pack_into('<I', data, 0x620, 0x10001000)
    struct.pack_into('<I', data, 0x800, 0x10002000+string_offset)
    # One named export; the module name is irrelevant to export identity.
    struct.pack_into('<IIHHIIIIIII', data, 0x700, 0, 0, 0, 0, 0x2140, 1, 1, 1, 0x712, 0x714, 0x716)
    # Keep arrays away from the directory header.
    struct.pack_into('<III', data, 0x700+28, 0x2180, 0x2184, 0x2188)
    struct.pack_into('<I', data, 0x780, 0x1000)
    struct.pack_into('<I', data, 0x784, 0x2150)
    struct.pack_into('<H', data, 0x788, 0)
    data[0x740:0x749] = b'API.dll\0\0'
    data[0x750:0x756] = b'entry\0'
    struct.pack_into('<IIHH', data, 0xa00, 0x1000, 12, 0x3001, 0x3006)
    struct.pack_into('<IIHH', data, 0xa0c, 0x2000, 12, 0x3020, 0)
    struct.pack_into('<IIHH', data, 0xa18, 0x3000, 12, 0x3000, 0)
    return data


class ProviderCertificate(unittest.TestCase):
    @unittest.skipUnless(os.environ.get('BF2_RETAIL_GAME_DIR'), 'retail images not configured')
    def test_provider_extent_controls_bind_consumers_references_and_all_literal_bytes(self):
        game = Path(os.environ['BF2_RETAIL_GAME_DIR'])
        originals = [Image(game / name) for name in MODULES]
        contracts = certificate_extents(originals)
        self.assertEqual(len(contracts[0]), 9)
        self.assertEqual(contracts[0][0x10005280]['extent'], 72)
        self.assertEqual(contracts[1][0x100052a4]['extent'], 68)
        for address in (0x100012b3, 0x10001ef6, 0x10002268, 0x10003267,
                        0x100056f8+17, 0x100053b0+3, 0x100053b8+3):
            images = [originals[0], copy.copy(originals[1])]
            pe = images[1]
            pe.data = bytearray(pe.data)
            pe.data[pe.off(address)] ^= 1
            with self.subTest(address=hex(address)), self.assertRaisesRegex(ValueError, 'consumer changed'):
                certificate_extents(images)
        images = [originals[0], copy.copy(originals[1])]
        pe = images[1]
        pe.data = bytearray(pe.data)
        struct.pack_into('<I', pe.data, pe.off(0x10007000), 0x10005164)
        pe.relocations = sorted(pe.relocations+[0x10007000])
        with self.assertRaisesRegex(ValueError, 'additional or missing reference'):
            certificate_extents(images)
        images = [originals[0], copy.copy(originals[1])]
        pe = images[1]
        pe.data = bytearray(pe.data)
        struct.pack_into('<I', pe.data, pe.off(0x10005714), 0x10003e5a)
        with self.assertRaisesRegex(ValueError, 'table bound changed'):
            certificate_extents(images)

    def images(self, left=None, right=None):
        with tempfile.TemporaryDirectory() as temporary:
            result = []
            for i, raw in enumerate((left or provider(), right or provider())):
                path = Path(temporary) / str(i)
                path.write_bytes(raw)
                result.append(Image(path))
            return result

    def test_complete_image_and_moved_terminated_string_are_equal(self):
        # Scaffolding for an independently established narrow-string consumer.
        # Production contracts come from LibraryState's complete API-use census.
        result = certify(self.images(right=provider(8)), exports,
                         cstring_contracts=[{0x10002000: 6}, {0x10002008: 6}])
        self.assertEqual(result['result'], 'equal')
        self.assertEqual(result['exports'], 1)
        self.assertEqual(result['relocation_pairs'], 4)
        self.assertIn('terminated string', {r['role'] for r in result['objects']})

    def test_one_byte_outside_relocation_refuses(self):
        for offset in (0x40a, 0x43f, 0x5ff):
            data = provider()
            data[offset] ^= 1
            with self.subTest(offset=offset), self.assertRaisesRegex(ValueError, 'outside relocation'):
                certify(self.images(right=data), exports)

    def test_moved_relocation_or_changed_type_refuses(self):
        for value in (0x3002, 0x2001):
            data = provider()
            struct.pack_into('<H', data, 0xa08, value)
            with self.subTest(value=value), self.assertRaises(ValueError):
                certify(self.images(right=data), exports)

    def test_changed_target_and_last_string_character_refuse(self):
        for index in (0, 4):
            data = provider(8)
            data[0x608+index] ^= 1
            with self.subTest(index=index), self.assertRaisesRegex(ValueError, 'string target'):
                certify(self.images(right=data), exports,
                        cstring_contracts=[{0x10002000: 6}, {0x10002008: 6}])

    def test_printable_prefix_with_zero_is_not_a_string_extent_certificate(self):
        left, right = provider(), provider()
        left[0x600:0x608] = b'a\0b\0c\0\0\0'
        right[0x600:0x608] = b'a\0b\0d\0\0\0'
        with self.assertRaisesRegex(ValueError, 'outside relocation'):
            certify(self.images(left=left, right=right), exports)
        with self.assertRaisesRegex(ValueError, 'string target'):
            certify(self.images(right=provider(8)), exports,
                    cstring_contracts=[{0x10002000: 6}, {0x10002008: 7}])

    def test_extra_missing_or_changed_export_refuses(self):
        for field, value in ((24, 0), (24, 2), (16, 0x2141)):
            data = provider()
            struct.pack_into('<I', data, 0x700+field, value)
            with self.subTest(field=field, value=value), self.assertRaises(ValueError):
                certify(self.images(right=data), exports)
        data = provider()
        struct.pack_into('<I', data, 0x700+20, 2)
        struct.pack_into('<I', data, 0x700+28, 0x21a0)
        struct.pack_into('<II', data, 0x7a0, 0x1000, 0x1000)
        with self.assertRaisesRegex(ValueError, 'export count'):
            certify(self.images(right=data), exports)
        data = provider()
        struct.pack_into('<I', data, 0x780, 0)
        with self.assertRaisesRegex(ValueError, 'zero EAT entry'):
            certify(self.images(right=data), exports)
        images = self.images()
        def changed(pe):
            rows = exports(pe)
            return rows if pe is images[0] else rows+[dict(rows[0], symbol='extra', ordinal=2)]
        with self.assertRaisesRegex(ValueError, 'export count'):
            certify(images, changed)

    def test_writable_initial_byte_and_conflicting_mapping_refuse(self):
        data = provider()
        data[0x804] = 1
        with self.assertRaisesRegex(ValueError, 'outside relocation: .data'):
            certify(self.images(right=data), exports)
        data = provider(8)
        # Two uses of the same left literal propose different right addresses.
        struct.pack_into('<I', data, 0x800, 0x10002000)
        with self.assertRaisesRegex(ValueError, 'conflicting address map'):
            certify(self.images(right=data), exports)

    def test_interior_overlap_conflicts_refuse_in_either_order(self):
        for reverse in (False, True):
            mapping = AddressMap()
            if reverse:
                mapping.add(11, 21)
                with self.assertRaises(ValueError):
                    mapping.span(10, 30, 8)
            else:
                mapping.span(10, 30, 8)
                with self.assertRaises(ValueError):
                    mapping.add(11, 21)
        mapping = AddressMap()
        mapping.span(10, 30, 8)
        with self.assertRaises(ValueError):
            mapping.span(12, 50, 8)

    def test_unreferenced_readonly_relocation_is_not_silently_ignored(self):
        images = self.images()
        # Redirect both code operands away from the callback table. The table
        # still contains a relocation. The larger next-target object covers it,
        # so its target must still participate in the certificate.
        for image in images:
            data = bytearray(image.data)
            struct.pack_into('<I', data, 0x406, 0x10002000)
            image.data = bytes(data)
        result = certify(images, exports)
        self.assertEqual(result['relocation_map']['0x10002020'], '0x10002020')
        data = bytearray(images[1].data)
        struct.pack_into('<I', data, 0x620, 0x10001004)
        images[1].data = bytes(data)
        with self.assertRaisesRegex(ValueError, 'conflicting'):
            certify(images, exports)

    def test_detached_relocation_needs_an_explicit_complete_root_and_consistent_targets(self):
        images = self.images()
        # A separated relocation after the export directory is not reached by
        # the ordinary table's next-directory extent. It cannot be omitted.
        for pe in images:
            pe.data = bytearray(pe.data)
            struct.pack_into('<I', pe.data, pe.off(0x100021f0), 0x10001000)
            # Use the parsed relocation census, not pe.relocations. Grow the
            # readonly block and move the final writable block by two bytes.
            struct.pack_into('<II', pe.data, 0xa00, 0x1000, 12)
            struct.pack_into('<HH', pe.data, 0xa08, 0x3001, 0x3006)
            struct.pack_into('<IIHH', pe.data, 0xa0c, 0x2000, 14, 0x3020, 0x31f0)
            struct.pack_into('<H', pe.data, 0xa18, 0)
            struct.pack_into('<IIHH', pe.data, 0xa1a, 0x3000, 12, 0x3000, 0)
            struct.pack_into('<I', pe.data, 0x98+96+5*8+4, 38)
        with self.assertRaisesRegex(ValueError, 'unmapped relocation sites'):
            certify(images, exports)
        root = (0x100021f0, 0x100021f0, 4, 'detached pointer fixture')
        self.assertEqual(Certificate(images, exports, auxiliary_spans=[root]).run()['relocation_pairs'], 5)
        struct.pack_into('<I', images[1].data, images[1].off(0x100021f0), 0x10001001)
        with self.assertRaisesRegex(ValueError, 'conflicting'):
            Certificate(images, exports, auxiliary_spans=[root]).run()

    def test_loader_directory_presence_size_and_unhandled_exception_schema_refuse(self):
        for index, rva, size in ((9, 0x2000, 24), (10, 0x2000, 72), (3, 0x2000, 12)):
            data = provider()
            struct.pack_into('<II', data, 0x98+96+index*8, rva, size)
            with self.subTest(index=index), self.assertRaisesRegex(ValueError, 'loader directory'):
                certify(self.images(right=data), exports)
        data = provider()
        struct.pack_into('<II', data, 0x98+96+3*8, 0x2000, 12)
        with self.assertRaisesRegex(ValueError, 'exception directory needs RVA schema'):
            certify(self.images(left=data, right=data), exports)

    def test_import_sets_require_the_same_provider_and_symbol(self):
        def importing(module=b'API.dll', symbol=b'entry'):
            data = provider()
            struct.pack_into('<II', data, 0x98+96+8, 0x2040, 40)
            struct.pack_into('<II', data, 0x98+96+12*8, 0x20a0, 8)
            struct.pack_into('<5I', data, 0x640, 0x2090, 0, 0, 0x2080, 0x20a0)
            data[0x680:0x680+len(module)+1] = module+b'\0'
            struct.pack_into('<I', data, 0x690, 0x20b0)
            struct.pack_into('<I', data, 0x6a0, 0x20b0)
            data[0x6b2:0x6b2+len(symbol)+1] = symbol+b'\0'
            return data
        self.assertEqual(certify(self.images(left=importing(), right=importing()), exports)['imports'], 1)
        for other in (provider(), importing(module=b'Other.dll'), importing(symbol=b'other')):
            with self.assertRaisesRegex(ValueError, 'different (import sets|loader directory presence)'):
                certify(self.images(left=importing(), right=other), exports)

    def test_every_loader_header_field_and_section_layout_is_compared(self):
        for offset, fmt, value in ((0, '<H', 0x5a4d), (0x80, '<I', 0x4550),
                (0x84, '<H', 0x8664), (0x96, '<H', 0x210e),
                *((0x98+o, '<I', v) for o, v in ((28, 0x20000000), (32, 0x1000),
                    (36, 0x1000), (56, 0x5000), (60, 0x400), (92, 15))),
                (0x98+68, '<H', 3), (0x98+70, '<H', 0x400)):
            data = provider()
            struct.pack_into(fmt, data, offset, value)
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                certify(self.images(right=data), exports)
        for field in (8, 12, 16, 20, 36):
            data = provider()
            offset = 0x98+224+40+field
            struct.pack_into('<I', data, offset, struct.unpack_from('<I', data, offset)[0]+4)
            images = self.images()
            images[1].data = data
            with self.subTest(section_field=field), self.assertRaises(ValueError):
                certify(images, exports)

    def test_no_seh_dll_flag_and_resource_controls_refuse(self):
        baseline = provider()
        struct.pack_into('<H', baseline, 0x96, 0x210e)
        for offset, fmt, value in ((0x98+70, '<H', 0x400), (0x96, '<H', 0x010e),
                                   (0x98+96+2*8, '<II', (0x20e0, 16))):
            data = bytearray(baseline)
            struct.pack_into(fmt, data, offset, *(value if isinstance(value, tuple) else (value,)))
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                certify(self.images(left=baseline, right=data), exports)

    def test_unused_directory_presence_is_checked_even_when_both_have_it(self):
        for index in (2, 4, 7, 8, 11, 13, 14, 15):
            data = provider()
            struct.pack_into('<II', data, 0x98+96+index*8, 0x20e0, 16)
            with self.subTest(index=index), self.assertRaises(ValueError):
                certify(self.images(right=data), exports)
            with self.subTest(index=index, both=True), self.assertRaises(ValueError):
                certify(self.images(left=data, right=data), exports)

    def test_timestamps_recorded_and_debug_exemption_requires_no_users(self):
        data = provider()
        struct.pack_into('<I', data, 0x88, 123)
        struct.pack_into('<II', data, 0x98+96+6*8, 0x20c0, 28)
        struct.pack_into('<III', data, 0x6c0+16, 8, 0x20e0, 0x6e0)
        data[0x6e0:0x6e8] = b'RSDSdead'
        result = certify(self.images(right=data), exports,
            cstring_contracts=[{0x10002000: 6}]*2,
            extent_contracts=[{0x10002020: dict(extent=4, kind='callback', evidence=[])}]*2)
        self.assertEqual(result['loader_headers']['timestamps'], [0, 123])
        self.assertTrue(result['loader_headers']['debug']['different'])
        for target in (0x100020c0, 0x100020e4):
            changed = bytearray(data)
            struct.pack_into('<I', changed, 0x401, target)
            with self.subTest(target=target), self.assertRaisesRegex(ValueError, 'debug metadata'):
                certify(self.images(right=changed), exports)
            for offset in (0x80b, 0x430):
                changed = bytearray(data)
                struct.pack_into('<I', changed, offset, target)
                with self.subTest(target=target, absolute=offset), self.assertRaisesRegex(ValueError, 'debug metadata'):
                    certify(self.images(right=changed), exports)

    def test_moved_interior_indexed_table_base_cannot_hide_noncontiguous_bytes(self):
        images = self.images()
        for pe in images:
            pe.data = bytearray(pe.data)
            struct.pack_into('<I', pe.data, 0x406, 0x10002004)
        # The first base consumes eight contiguous bytes. The second base is
        # mapped into it: a changed adjacency must conflict even with equal words.
        struct.pack_into('<I', images[1].data, 0x406, 0x10002008)
        contracts = [{0x10002000: dict(extent=8, kind='indexed table', evidence=[])},
                     {0x10002000: dict(extent=8, kind='indexed table', evidence=[])}]
        with self.assertRaisesRegex(ValueError, 'conflicting'):
            certify(images, exports, extent_contracts=contracts)


if __name__ == '__main__':
    unittest.main()
