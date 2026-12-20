"""Pinned archive and library classifications must fail closed."""
import hashlib
import os
import sys
import tempfile
import unittest
from types import SimpleNamespace

sys.path.insert(0, os.path.dirname(__file__))
import bf2_ledger as bf
import bf2_memory
import bf2_omissions as omissions
from test_bf2_ledger import row


class PinnedExclusions(unittest.TestCase):
    def test_open_facts_annotate_only_exact_bytes_and_never_close_a_row(self):
        elf = SimpleNamespace(data=b'body', offset=lambda a: 0)
        entry = dict(address='0x08050000', mangled='exact', sha256=hashlib.sha256(b'body').hexdigest(),
                     missing='return type is not attested')
        r = row(size=4, mangled='exact')
        omissions.annotate_open([r], elf, [entry])
        self.assertEqual('todo', r['status'])
        self.assertEqual('open-fact: return type is not attested', r['evidence'])
        for change in (dict(entry, mangled='other'), dict(entry, sha256='wrong')):
            other = row(size=4, mangled='exact')
            omissions.annotate_open([other], elf, [change])
            self.assertNotIn('evidence', other)

    def test_archive_requires_both_digests_symbol_and_exact_definition(self):
        with tempfile.TemporaryDirectory() as root:
            path = 'Code/Archive/NovintFalcon/IO/Input/FalconDevice.cpp'
            raw = 'namespace n { int Device::get(int x) { return x; } }'
            os.makedirs(os.path.dirname(os.path.join(root, path)))
            with open(os.path.join(root, path), 'w') as f:
                f.write(raw)
            ds = bf.bl.parse_file(path, text=raw)[0]
            entry = dict(address='0x08050000', mangled='exact', sha256=hashlib.sha256(b'body').hexdigest(),
                         file=path, source_sha256=hashlib.sha256(raw.encode()).hexdigest(), status='chosen',
                         library='', source_symbol=bf2_memory.signature(ds[0]), note='Issue #17')
            elf = SimpleNamespace(data=b'body', offset=lambda a: 0)
            def run(e=entry, definitions=ds, **changes):
                r = row('n::Device::get(int)', size=4, mangled='exact', **changes)
                omissions.apply([r], elf, lambda p: (definitions, [], []), [e], root)
                return r['status']
            self.assertEqual('chosen', run())
            for key in ('mangled', 'sha256', 'source_sha256', 'source_symbol'):
                self.assertEqual('todo', run(dict(entry, **{key: 'wrong'})))
            self.assertEqual('todo', run(definitions=ds + ds))
            self.assertEqual('done', run(status='done'))
            self.assertEqual('todo', run(dict(entry, status='skip')))

    def test_library_requires_an_explicit_library(self):
        elf = SimpleNamespace(data=b'body', offset=lambda a: 0)
        entry = dict(address='0x08050000', mangled='exact', sha256=hashlib.sha256(b'body').hexdigest(),
                     file='', source_sha256='', status='library', library='glibc', source_symbol='', note='adapter')
        r = row(size=4, mangled='exact')
        omissions.apply([r], elf, None, [entry])
        self.assertEqual('library', r['status'])
        r = row(size=4, mangled='exact')
        omissions.apply([r], elf, None, [dict(entry, library='')])
        self.assertEqual('todo', r['status'])


if __name__ == '__main__':
    unittest.main()
