"""Conservative call-site and source-spelling witness checks; no game behavior fixtures."""
import unittest

import tree_propagation as propagation


class TreePropagation(unittest.TestCase):
    def test_direct_call_export_is_checked_against_original_bytes(self):
        class Image:
            data = bytes.fromhex('e8fb000000')
            def off(self, address): return 0 if address == 0x100 else None
        self.assertEqual(propagation.direct_call_target(Image(), 0x100), 0x200)
        with self.assertRaises(ValueError): propagation.direct_call_target(Image(), 0x101)
        Image.data = b'\xff\xd0\x90\x90\x90'
        with self.assertRaises(ValueError): propagation.direct_call_target(Image(), 0x100)

    def test_calls_keep_occurrences_and_order_not_unique_targets(self):
        text = '''00000100 <caller>:
100: call 0x200 <callee>
105: call eax
107: call 0x200 <callee>
10c: jmp 0x300 <tail>
111: call 0x300 <other>
00000200 <callee>:
200: ret
'''
        self.assertEqual(propagation.sequences(text.splitlines()),
                         {0x100: [(0x100, 0x200), (0x107, 0x200), (0x111, 0x300)], 0x200: []})

    def test_three_witness_counts_and_every_established_callee_must_agree(self):
        p, n, e = [(1, 20), (2, 21)], [(3, 30), (4, 31)], [(5, 40), (6, 41)]
        known, native = {20: 40}, {40: {30}, 41: {31}}
        self.assertEqual(propagation.align(p, n, e, known, native), '')
        self.assertEqual(propagation.align(p, n[:1], e, known, native), 'call sequences disagree')
        self.assertIn('PE/ELF', propagation.align(p, n, e, {20: 41}, native))
        self.assertIn('tree/ELF', propagation.align(p, n, e, known, {40: {31}}))

    def test_alias_normalization_retains_observable_type_distinctions(self):
        name = 'A::f(std::__1::basic_string<char, std::__1::char_traits<char>, std::__1::allocator<char> > const&)'
        self.assertEqual(propagation.canonical_name(name), 'A::f(std::string const&)')
        for name in ['A::f(unsigned int)', 'A::f(unsigned long)', 'A::f(int&)',
                     'A::f(int const&)', 'A::f(int) const', 'A::f(int)']:
            self.assertEqual(propagation.canonical_name(name), name)

    def test_equal_parent_counts_do_not_prove_the_same_callee_layer(self):
        # Retail fill-insert vs native push_back: caller inlining can leave one
        # direct call in both parents even though the callees have different bodies.
        self.assertEqual(propagation.align([(1, 10)], [(2, 20)], [(3, 30)], {}, {}), '')
        self.assertEqual(propagation.align([(4, 40), (5, 41), (6, 42)],
                                          [(7, 50)], [(8, 60), (9, 61)], {}, {}),
                         'call sequences disagree')

    def test_hand_reviews_distinguish_competing_candidates_and_reject_ambiguity(self):
        rows = [dict(address='0x1', symbol='operator new(unsigned long)'),
                dict(address='0x1', symbol='tree::destroy(Node*)')]
        reviews = [dict(address='0x1', match='operator new', verdict='wrong', source_file='', evidence='alloc vs erase'),
                   dict(address='0x1', match='destroy', verdict='undecidable', source_file='', evidence='no consensus')]
        result = propagation.attach_reviews(rows, reviews)
        self.assertEqual([r['verdict'] for r in result], ['wrong', 'undecidable'])
        with self.assertRaises(ValueError):
            propagation.attach_reviews(rows, reviews + [dict(address='0x1', match='')])

    def test_holdout_is_seeded_and_independent_of_input_order(self):
        rows = [dict(address=str(i), native=str(i), witness=str(i)) for i in range(70)]
        left = propagation.sample(rows)
        self.assertEqual(len(left), 40)
        self.assertEqual(left, propagation.sample(list(reversed(rows))))
        self.assertEqual(len(propagation.sample(rows[:5])), 5)

    def test_source_table_collapses_destructors_reverses_only_exact_overloads(self):
        code = {1: {'_ZN1AD1Ev'}, 2: {'_ZN1AD0Ev'}, 3: {'int'}, 4: {'float'}, 5: {'other'}}
        labels = {'_ZN1AD1Ev': 'A::~A()', '_ZN1AD0Ev': 'A::~A()',
                  'int': 'A::f(int)', 'float': 'A::f(float)', 'other': 'B::f(int)'}
        self.assertEqual(propagation.native_order([1, 2, 3, 4, 5], code, labels),
                         [(1, True), (4, False), (3, False), (5, False)])
        code[6] = {'_ZThn8_N1A1fEv'}
        self.assertEqual(propagation.native_order([6], code, labels), [])


if __name__ == '__main__':
    unittest.main()
