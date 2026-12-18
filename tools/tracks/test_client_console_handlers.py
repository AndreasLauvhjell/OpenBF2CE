"""Synthetic provenance failures; no original bytes or game execution."""
import copy
import hashlib
import json
from pathlib import Path
import tempfile
import unittest

import client_console_handlers as c


class Image:
    def section(self, address):
        return '.rdata' if address == 0x2000 else '.text'

    def dword(self, address):
        return 0x1000 if address == 0x205c else 0


class ClientHandlerInspections(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)
        (self.root / 'fixture.cpp').write_text('binding();\n')
        self.insns = {0x1000: ('cmpl', '$0x1, 0x20(%ecx)'),
                      0x1004: ('jne', '0x1010'), 0x1006: ('retl', ''),
                      0x1010: ('movb', '$0x0, 0xa0(%ecx)'), 0x1017: ('retl', '')}
        self.row = dict(image='BF2.exe', image_sha256='original', executor='0x1000', vtable='0x2000',
                        instruction_sha256=c.digest(c.body(self.insns, 0x1000)), file='fixture.cpp',
                        source_files=json.dumps({'fixture.cpp': hashlib.sha256(b'binding();\n').hexdigest()}),
                        outcome='equal')

    def validate(self, row=None, insns=None):
        c.validate(row or self.row, Image(), 'original', insns or self.insns, self.root)

    def test_matching_observations(self):
        self.validate()
        self.assertEqual([entry[0] for entry in c.body(self.insns, 0x1000)], sorted(self.insns))

    def test_instructions_after_early_return_are_checked(self):
        insns = copy.deepcopy(self.insns)
        insns[0x1010] = ('movb', '$0x1, 0xa0(%ecx)')
        with self.assertRaisesRegex(ValueError, 'instructions changed'):
            self.validate(insns=insns)

    def test_changed_image(self):
        row = dict(self.row, image_sha256='other')
        with self.assertRaisesRegex(ValueError, 'different original image'):
            self.validate(row)

    def test_changed_vtable(self):
        row = dict(self.row, vtable='0x2004')
        with self.assertRaisesRegex(ValueError, 'vtable entry'):
            self.validate(row)

    def test_source_dependency_is_required_and_fingerprinted(self):
        with self.assertRaisesRegex(ValueError, 'missing invocation dependency'):
            self.validate(dict(self.row, source_files='{}'))
        (self.root / 'fixture.cpp').write_text('changed();\n')
        with self.assertRaisesRegex(ValueError, 'source dependency changed'):
            self.validate()

    def test_indirect_or_missing_branch_is_not_accepted(self):
        for operand in ('*%eax', '0x1020'):
            insns = dict(self.insns)
            insns[0x1004] = ('jne', operand)
            with self.assertRaises(ValueError):
                c.body(insns, 0x1000)


if __name__ == '__main__':
    unittest.main()
