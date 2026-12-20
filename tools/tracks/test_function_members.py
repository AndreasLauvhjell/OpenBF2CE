"""Residual member rules must abstain on changed bytes, callees and reviews."""
import copy
import unittest

import function_members as members


class Image:
    def __init__(self):
        self.texts = ['push esi', 'mov esi, ecx', 'mov eax, dword ptr [esi + 0x4]',
            'test eax, eax', 'je 0x1010', 'push eax', 'call 0x2000', 'add esp, 0x4',
            'mov dword ptr [esi + 0x4], 0x0', 'mov dword ptr [esi + 0x8], 0x0',
            'mov dword ptr [esi + 0xc], 0x0', 'pop esi', 'ret']
        self.records = {0x1000: dict(complete=True,
            instructions=[(0x1000 + n, b'', t) for n, t in enumerate(self.texts)])}
        self.destination = 'Memory.dll!?bf_free@memory@hfe@dice@@YAXPAX@Z'

    def shape(self, entry):
        return tuple(t for _, _, t in self.records[entry]['instructions'])

    def target(self, text):
        return self.destination if text == 'call 0x2000' else ''


class FunctionMembers(unittest.TestCase):
    def test_tree_payload_callee_needs_its_own_classification(self):
        image = Image()
        image.destructors = {}
        image.ensure = lambda entry: True
        image.shape = lambda entry: ('cmp byte ptr [ebx + 0x15], 0x0',
            'call self', 'mov ebx, dword ptr [ebx]',
            'cmp byte ptr [ebx + 0x15], 0x0', 'ret 0x4')
        image.records[0x1000]['instructions'] = [(1, b'', 'call 0x1000'),
            (2, b'', 'call 0x4000'), (3, b'', 'call 0x2000')]
        image.target = lambda text: {'call 0x1000': 0x1000, 'call 0x4000': 0x4000,
            'call 0x2000': image.destination}.get(text, '')
        self.assertEqual(members.helper_evidence(image, 0x1000, 'tree-destroy-value-v1'), '')
        image.destructors[0x4000] = {'kind': 'destructor'}
        self.assertTrue(members.helper_evidence(image, 0x1000, 'tree-destroy-value-v1'))

    def test_whole_shape_and_free_import_are_required(self):
        image = Image()
        seeds = {'vector-tidy-plain-v1': [image.shape(0x1000)]}
        self.assertEqual(members.classify(image, 0x1000, seeds)[0], 'vector-tidy-plain-v1')
        for index in (0, 8, 9, 10, 12):
            other = copy.deepcopy(image)
            p, raw, _ = other.records[0x1000]['instructions'][index]
            other.records[0x1000]['instructions'][index] = p, raw, 'nop'
            self.assertEqual(members.classify(other, 0x1000, seeds), ('', ''))
        image.destination = 'some unrelated function'
        self.assertEqual(members.classify(image, 0x1000, seeds), ('', ''))
        image = Image()
        image.records[0x1000]['complete'] = False
        self.assertEqual(members.classify(image, 0x1000, seeds), ('', ''))

    def test_small_population_has_distinct_abstentions_and_binds_every_row(self):
        rows = [dict(address=hex(0x1000 + n), server=hex(0x2000 + n),
                     rule='member-shape' if n < 12 else '', client_sha256=str(n),
                     dedicated_sha256=str(n + 1)) for n in range(70)]
        reviews = members.holdout(rows)
        self.assertEqual(reviews, members.holdout(rows))
        self.assertEqual(len(reviews), 40)
        self.assertEqual(len({r['address'] for r in reviews}), 40)
        self.assertEqual(sum(bool(r['rule']) for r in reviews), 12)
        for row in reviews:
            row.update(verdict='right', evidence='complete original span inspected; explicit abstention where no rule matches')
        self.assertTrue(members.reviewed(rows, reviews))
        for verdict in ('wrong', 'undecidable', ''):
            changed = copy.deepcopy(reviews)
            changed[0]['verdict'] = verdict
            self.assertFalse(members.reviewed(rows, changed))
        absent = next(r for r in rows if r['address'] not in {r['address'] for r in reviews})
        absent['client_sha256'] = 'changed outside the sample'
        self.assertFalse(members.reviewed(rows, reviews))

    def test_original_and_native_source_path_context(self):
        self.assertEqual(members.source_area('C:\\original\\Code\\BF2\\Game\\GameServer\\GameServer.cpp'), 'GameServer')
        self.assertEqual(members.source_area('Code/BF2/AI/AIInterface/BFKnowledge/BFTerrain.cpp'), 'BFKnowledge')
        self.assertEqual(members.source_area('Code/BF2/Game/Objects/Game/PlayerControlObjectHelpers.cpp'), 'PlayerControlObject')

    def test_every_rule_has_an_independent_forty_row_sample(self):
        rows = [dict(address=hex(0x1000 + n), server=hex(0x2000 + n),
                     rule=('first' if n < 3 else 'second' if n < 7 else ''),
                     client_sha256=str(n), dedicated_sha256=str(n + 1)) for n in range(70)]
        sample = members.holdout(rows)
        self.assertEqual(len(sample), 80)
        for name, positives in (('first', 3), ('second', 4)):
            group = [r for r in sample if r['tested_rule'] == name]
            self.assertEqual(len({r['address'] for r in group}), 40)
            self.assertEqual(sum(r['rule'] == name for r in group), positives)
        for r in sample:
            r.update(verdict='right', evidence='original instruction counterexample')
        self.assertTrue(members.reviewed(rows, sample))
        sample[0]['tested_rule'] = 'changed'
        self.assertFalse(members.reviewed(rows, sample))


if __name__ == '__main__':
    unittest.main()
