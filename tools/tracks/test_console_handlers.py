"""Hand-read scalar executor fixtures and adversarial near-matches.

Synthetic instruction sequences model only the tested boundary. Integration
fixtures read the four original executors when BF2_LINUX_SERVER_DIR is set.
"""
import os
import hashlib
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import console_handlers as c


def body(*lines):
    out = []
    for k, line in enumerate(lines):
        mn, _, rest = line.partition(' ')
        out.append(c.gc.Insn(0x100 + k, mn, rest))
    return out


class Shapes(unittest.TestCase):
    def test_plain_store_and_load(self):
        self.assertEqual(c.classify(body('movl 0x8(%ebp), %eax', 'movl 0xc(%ebp), %edx',
            'movl %edx, 0x30(%eax)', 'retl'), 'set', leaf=True)['kind'], 'plain-store')
        value = c.classify(body('movl 0x8(%ebp), %eax', 'flds 0x30(%eax)', 'retl'), 'get', leaf=True)
        self.assertEqual((value['kind'], value['offset'], value['width']), ('plain-load', '0x30', 4))

    def test_call_and_converted_argument(self):
        ins = body('movl 0xc(%ebp), %eax', 'cvtsi2ss %eax, %xmm0',
                   'movss %xmm0, 0x4(%esp)', 'calll 0x123 <setter>', 'retl')
        result = c.classify(ins, 'set', leaf=True)
        self.assertEqual(result['kind'], 'call')
        self.assertEqual(result['target'], '0x00000123')
        self.assertEqual(result['outgoing_stack'][1][0], 'int_to_float')

    def test_clamp_is_never_plain(self):
        # Signed 1..5 clamp, as in numberOfGears ELF 0x08785fd0.
        ins = body('movl 0x8(%ebp), %ecx', 'movl 0xc(%ebp), %edi',
            'movl $0x1, %ebx', 'cmpl %edi, %ebx', 'movl $0x1, %edx',
            'jg 0x10a', 'movl %edi, %edx', 'cmpl $0x6, %edi',
            'movl $0x5, %eax', 'cmovgel %eax, %edx', 'movl %edx, 0x3c8(%ecx)', 'retl')
        result = c.classify(ins, 'set', leaf=True)
        self.assertEqual((result['kind'], result['bounds'], result['outside']), ('range-store', [1, 5], 'clamp'))
        # Change just the replacement: it is no longer a clamp.
        ins[8] = c.gc.Insn(0x108, 'movl', '$0x7, %eax')
        self.assertEqual(c.classify(ins, 'set', leaf=True)['kind'], 'other')

    def test_post_store_call_is_not_plain(self):
        result = c.classify(body('movl 0x8(%ebp), %eax', 'movl 0xc(%ebp), %edx',
            'movl %edx, 0x30(%eax)', 'calll 0x123 <notify>', 'retl'), 'set', leaf=True)
        self.assertEqual(result['kind'], 'other')
        ins = body('movl 0x8(%ebp), %eax', 'movl 0xc(%ebp), %edx',
                   'movl %edx, 0x30(%eax)', 'calll 0x123 <selector>', 'retl')
        self.assertEqual(c.classify(ins, 'set', receivers={0x123}, leaf=True)['kind'], 'other')

    def test_unknown_instruction_loop_and_second_store_are_not_plain(self):
        for suffix in [('imull $0x2, %edx',), ('jmp 0x100',), ('movl %edx, 0x34(%eax)',)]:
            ins = body('movl 0x8(%ebp), %eax', 'movl 0xc(%ebp), %edx',
                       'movl %edx, 0x30(%eax)', *suffix, 'retl')
            self.assertEqual(c.classify(ins, 'set', leaf=True)['kind'], 'other')

    def test_pop_and_partial_register_write_cannot_hide_a_conversion(self):
        for mutation in ('popl %edx', 'movb $0x0, %dl', 'movb $0x0, %dh'):
            ins = body('movl 0x8(%ebp), %eax', 'movl 0xc(%ebp), %edx', mutation,
                       'movl %edx, 0x30(%eax)', 'retl')
            self.assertEqual(c.classify(ins, 'set', leaf=True)['kind'], 'other')

    def test_unsigned_range_is_unclassified(self):
        ins = body('movl 0x8(%ebp), %eax', 'movl 0xc(%ebp), %edx',
                   'cmpl $0x5, %edx', 'ja 0x106', 'movl %edx, 0x30(%eax)', 'retl', 'retl')
        self.assertEqual(c.classify(ins, 'set', leaf=True)['kind'], 'other')

    def test_unsigned_clamp_keeps_its_domain(self):
        ins = body('movl 0x8(%ebp), %ecx', 'movl 0xc(%ebp), %edi',
            'movl $0x1, %ebx', 'cmpl %edi, %ebx', 'movl $0x1, %edx',
            'ja 0x10a', 'movl %edi, %edx', 'cmpl $0x6, %edi',
            'movl $0x5, %eax', 'cmovael %eax, %edx', 'movl %edx, 0x30(%ecx)', 'retl')
        r = c.classify(ins, 'set', leaf=True)
        self.assertEqual((r['kind'], r['bounds'], r['signed']), ('range-store', [1, 5], False))

    def test_distinct_widths_are_not_an_unchanged_store(self):
        ins = body('movl 0x8(%ebp), %eax', 'movzbl 0xc(%ebp), %edx',
                   'movl %edx, 0x30(%eax)', 'retl')
        self.assertEqual(c.classify(ins, 'set', leaf=True)['kind'], 'other')


@unittest.skipUnless(os.environ.get('BF2_LINUX_SERVER_DIR'), 'original ELF input not configured')
class OriginalExecutors(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        binary = Path(os.environ['BF2_LINUX_SERVER_DIR']) / 'bin/ia-32/bf2'
        cls.funcs = {}
        for a, end in ((0x8785fd0, 0x8786070), (0x878a0f0, 0x878a190),
                       (0x8793340, 0x87933b0), (0x85ee020, 0x85ee0d0), (0x8793130, 0x8793170),
                       (0x85f0740, 0x85f07c0), (0x85f0bc0, 0x85f0c40), (0x85f1040, 0x85f10c0)):
            text = subprocess.check_output(['objdump', '-d', '--no-show-raw-insn',
                '--start-address=' + hex(a), '--stop-address=' + hex(end), str(binary)], text=True)
            cls.funcs.update(c.listing(text))

    def shape(self, a, form='set'):
        return c.classify(self.funcs[a], form, receivers={0x831f6b0, 0x831bb00}, constants={0x888b594: 0})

    def test_gears_clamp(self):
        r = self.shape(0x8785fd0)
        self.assertEqual((r['kind'], r['bounds']), ('range-store', [1, 5]))

    def test_accumulate_bool_to_float(self):
        r = self.shape(0x878a0f0)
        self.assertEqual(r['reason'], 'virtual/indirect call')
        self.assertEqual(r['outgoing_stack'][1], ('int_to_float', ('argument', 0, 0, 1)))

    def test_looping_float_to_bool(self):
        r = self.shape(0x85ee020)
        self.assertEqual(r['outgoing_stack'][1], ('float_to_bool', ('argument', 0, 0, 4)))

    def test_remote_input_executor_is_unclamped(self):
        # The 0..64 clamp is in checkObjectRange, outside this executor.
        r = self.shape(0x8793340)
        self.assertEqual((r['kind'], r['offset'], r['width']), ('plain-store', '0x5bc', 4))

    def test_remote_input_range_hook_clamps(self):
        r = c.range_hook(self.funcs[0x8793130])
        self.assertEqual((r['kind'], r['bounds'], r['signed'], r['inclusive']),
                         ('argument-clamp', [0, 64], True, True))

    def test_target_enable_setters_do_not_store_the_argument(self):
        for address, offset in ((0x85f0740, '0x2c'), (0x85f0bc0, '0x35'), (0x85f1040, '0x25')):
            with self.subTest(executor=hex(address)):
                s = self.shape(address)
                self.assertEqual(s['kind'], 'other')
                self.assertEqual(s['constant_store'], dict(offset=offset, width=1, value=1))
                get = self.shape(address, 'get')
                self.assertEqual((get['kind'], get['offset'], get['width']), ('plain-load', offset, 1))


class SourceComparison(unittest.TestCase):
    def test_deleted_macro_owner_invalidates_contract(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            with patch.object(c, 'ROOT', root), \
                 patch.dict(c.MACRO_CONTRACTS, {'removed.cpp': 'old digest'}, clear=True), \
                 patch.object(c.ledger, 'source_files', return_value=[]):
                source = c.Source([], root / 'cache')
            self.assertFalse(source.contracts['removed.cpp'])

    def test_value_property_records_input_snapshot(self):
        set_, get = c.source_description(dict(macro='BF2_CONSOLE_PROPERTY_FN_VALUE',
            args=['name', 'std::string', 'active()', 'read()', 'write', 'tag']))
        self.assertEqual(set_['input_snapshot'], 'copy before SET flag and receiver selection')
        self.assertEqual(get['expression'], 'read()')

    def setUp(self):
        self.source = c.Source.__new__(c.Source)
        self.source.returns = {('f.cpp', 'active'): {'Receiver'}}
        self.source.selectors = {('f.cpp', 'active'): True}
        self.source.fields = {('Receiver', 'm_value'): [dict(type='int', offset=32, array=False, file='f.h')]}
        self.source.methods = {}
        self.site = dict(file='f.cpp', prefix='fixture', name='value', macro='BF2_CONSOLE_FIELD',
                         args=['value', 'int', 'active()', 'm_value', 'tag'])
        self.row = dict(console_name='fixture.value', macro='BF2_CONSOLE_FIELD', receiver_cids='Receiver',
                        binary_shape='arg1=int; range=0')
        self.set_shape = dict(kind='plain-store', offset='0x20', width=4, conversion='unchanged',
                              value=('argument', 0, 0, 4), result_flags=[0])
        self.get_shape = dict(kind='plain-load', offset='0x20', width=4, result_flags=[1])

    def compare(self):
        return c.compare_scalar(self.row, self.site, self.source, self.set_shape, self.get_shape)[0]

    def test_exact_current_scalar_pair(self):
        self.assertEqual(self.compare(), 'equal')
        self.set_shape['offset'] = '0x24'
        self.assertEqual(self.compare(), 'differs')

    def test_client_only_body_does_not_prove_dedicated_binding(self):
        outcome, reason = c.dedicated_availability('equal', 'matching field', {'dedicated': False})
        self.assertEqual(outcome, 'not established')
        self.assertIn('client-only', reason)
        self.assertEqual(c.dedicated_availability('equal', 'matching field', {'dedicated': True}),
                         ('equal', 'matching field'))
        self.assertEqual(c.dedicated_availability('differs', 'wrong clamp', {'dedicated': False}),
                         ('differs', 'wrong clamp'))

    def test_receiver_type_alone_does_not_prove_selection(self):
        self.source.selectors[('f.cpp', 'active')] = False
        self.assertEqual(self.compare(), 'not established')
        self.site['args'][2] = 'static_cast<Receiver*>(getActiveTemplate(CID_Different))'
        self.assertEqual(self.compare(), 'not established')
        self.site['args'][2] = 'static_cast<Receiver*>(getActiveTemplate(CID_Receiver))'
        self.assertEqual(self.compare(), 'equal')

    def test_changed_macro_contract_needs_inspection(self):
        self.source.contracts = {'Code/BF2/Core/ConsoleObjectMacro.h': False}
        self.assertEqual(self.compare(), 'not established')

    def test_unknown_side_effect_and_stale_locator_do_not_compare_equal(self):
        self.set_shape['kind'] = 'other'
        self.assertEqual(self.compare(), 'not established')
        self.set_shape['kind'] = 'plain-store'
        self.site['name'] = 'different'
        self.assertEqual(self.compare(), 'not established')

    def test_missing_offset_compares_width_without_claiming_layout(self):
        self.source.fields[('Receiver', 'm_value')][0]['offset'] = None
        self.set_shape['offset'] = self.get_shape['offset'] = '0x30'
        outcome, why = c.compare_scalar(self.row, self.site, self.source, self.set_shape, self.get_shape)
        self.assertEqual(outcome, 'equal')
        self.assertIn('type/width only; member offset not established', why)
        self.get_shape['width'] = 1
        self.assertEqual(self.compare(), 'differs')

    def test_commented_offset_requires_matching_assertion(self):
        self.assertIsNone(c.asserted_field_offset('', 'Receiver', 'm_value', 32))
        self.assertEqual(c.asserted_field_offset(
            'static_assert(offsetof(Receiver, m_value) == 0x20, "layout");',
            'Receiver', 'm_value', 32), 32)
        self.assertIsNone(c.asserted_field_offset(
            'static_assert(offsetof(Receiver, m_value) == 0x30, "layout");',
            'Receiver', 'm_value', 32))
        self.assertIsNone(c.asserted_field_offset(
            'static_assert(offsetof(Other, m_value) == 0x20, "layout");',
            'Receiver', 'm_value', 32))

    def test_distinct_set_get_fields_are_not_equal_without_a_layout(self):
        self.source.fields[('Receiver', 'm_value')][0]['offset'] = None
        self.get_shape['offset'] = '0x24'
        self.assertEqual(self.compare(), 'differs')

    def test_ai_field_macro_resolves_its_real_member(self):
        self.site.update(macro='BF2_AI_PLUGIN_FIELD', args=['value', 'int', 'Receiver', '2', 'm_value'])
        self.row['macro'] = self.site['macro']
        self.assertEqual(self.compare(), 'equal')

    def test_clamped_server_macro_does_not_accept_a_plain_store(self):
        self.site.update(macro='BF2_SV_CLAMPED', args=['value', 'int', 'm_value', '0', '100'])
        self.row['macro'] = self.site['macro']
        self.source.fields[('ServerSettings', 'm_value')] = self.source.fields[('Receiver', 'm_value')]
        self.assertEqual(self.compare(), 'not established')
        self.set_shape.update(kind='range-store', bounds=[0, 100], signed=True, outside='clamp')
        self.assertEqual(self.compare(), 'equal')
        self.set_shape['bounds'] = [0, 99]
        self.assertEqual(self.compare(), 'differs')

    def test_inherited_member_and_array_accessor(self):
        self.source.bases = {'Receiver': ['Base']}
        self.source.fields[('Base', 'm_value')] = self.source.fields.pop(('Receiver', 'm_value'))
        self.assertEqual(self.compare(), 'equal')
        self.source.fields[('Base', 'm_value')][0]['array'] = True
        self.site['args'][3] = 'm_value[2]'
        self.set_shape['offset'] = self.get_shape['offset'] = '0x28'
        self.assertEqual(self.compare(), 'equal')

    def test_getter_return_conversion_is_not_silently_ignored(self):
        self.site.update(macro='BF2_CONSOLE_PROPERTY', args=['value', 'int', 'active()', 'set', 'get', 'tag'])
        self.source.methods = {
            'set': [dict(comps=['Receiver', 'set'], params='int v', types=('int',),
                         body='{ m_value = v; }', declared_return_type='void')],
            'get': [dict(comps=['Receiver', 'get'], params='', types=(), nparams=0,
                         body='{ return m_value; }', declared_return_type='float')],
        }
        pair, why = self.source.scalar_pair(self.site)
        self.assertIsNone(pair)
        self.assertIn('return type', why)

    def test_function_pair_requires_complete_single_assignment(self):
        self.site.update(macro='BF2_CONSOLE_PROPERTY_FN', args=['value', 'int', 'active() != 0',
                         'active()->m_value', 'setValue', 'tag'])
        self.row['macro'] = self.site['macro']
        setter = dict(file='f.cpp', line=1, comps=['setValue'], params='int v', types=('int',),
                      nparams=1, body='{ active()->m_value = v; }', declared_return_type='void')
        self.source.methods = {'setValue': [setter]}
        self.assertEqual(self.compare(), 'equal')
        setter['body'] = '{ active()->m_value = v; notify(); }'
        self.assertEqual(self.compare(), 'not established')

    def test_leaf_argument_conversion_cannot_disappear(self):
        self.set_shape = dict(kind='call', target='0x123', outgoing_stack=[('receiver',),
            ('int_to_float', ('argument', 0, 0, 4))], results=[], result_flags=[0], callee=self.set_shape)
        self.assertEqual(self.compare(), 'not established')

    def test_inspected_macros_snapshot_aggregate_arguments(self):
        self.site['args'][1] = 'Vec3'
        self.row['binary_shape'] = 'arg1=Vec3; range=0'
        self.source.fields[('Receiver', 'm_value')][0]['type'] = 'Vec3'
        for shape, flag in [(self.set_shape, 0), (self.get_shape, 1)]:
            shape.update(kind='other', result_flags=[flag], aggregate_copy={
                'unchanged': True, 'bytes': 12, 'offset': '0x20'})
        self.assertEqual(self.compare(), 'equal')
        self.site.update(macro='BF2_CONSOLE_PROPERTY_FN', args=['value', 'Vec3', 'active() != 0',
                         'active()->m_value', 'setValue', 'tag'])
        self.row['macro'] = self.site['macro']
        setter = dict(file='f.cpp', line=1, comps=['setValue'], params='const Vec3& v',
                      types=('const Vec3&',), nparams=1, body='{ active()->m_value = v; }',
                      declared_return_type='void')
        self.source.methods = {'setValue': [setter]}
        self.assertEqual(self.compare(), 'equal')
        setter['params'], setter['types'] = 'Vec3 v', ('Vec3',)
        self.assertEqual(self.compare(), 'equal')
        setter['params'], setter['types'] = 'const Vec3& v', ('const Vec3&',)
        self.site['macro'] = self.row['macro'] = 'BF2_CONSOLE_PROPERTY_FN_VALUE'
        self.assertEqual(self.compare(), 'equal')


class InspectedEvidence(unittest.TestCase):
    def test_missing_invocation_retains_only_pending_evidence(self):
        ins = body('retl')
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / 'module.cpp').write_text('module')
            entry = dict(executor='0x100', console_name='fixture.absent', image_sha256='image',
                instruction_sha256=c.instruction_digest(ins), outcome='not established',
                reason='source implementation is pending',
                source_files=c.render({'module.cpp': hashlib.sha256(b'module').hexdigest()}))
            row = dict(executor='0x100', console_name='fixture.absent', file='')
            self.assertEqual(c.inspected_comparison(entry, row, ins, 'image', root)[0], 'not established')
            for outcome in ('equal', 'differs'):
                entry['outcome'] = outcome
                self.assertIsNone(c.inspected_comparison(entry, row, ins, 'image', root)[0])
            entry['outcome'] = 'not established'
            (root / 'module.cpp').write_text('changed')
            self.assertIsNone(c.inspected_comparison(entry, row, ins, 'image', root)[0])

    def test_instruction_image_and_source_changes_invalidate_comparison(self):
        ins = body('retl')
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / 'binding.cpp').write_text('binding')
            entry = dict(executor='0x100', console_name='fixture.value', image_sha256='image',
                instruction_sha256=c.instruction_digest(ins), outcome='equal', reason='inspected dispatch',
                source_files=c.render({'binding.cpp': hashlib.sha256(b'binding').hexdigest()}))
            row = dict(executor='0x100', console_name='fixture.value', file='binding.cpp')
            self.assertEqual(c.inspected_comparison(entry, row, ins, 'image', root)[0], 'equal')
            self.assertIsNone(c.inspected_comparison(entry, row, ins, 'different', root)[0])
            self.assertIsNone(c.inspected_comparison(entry, row, body('retl $0x4'), 'image', root)[0])
            (root / 'binding.cpp').write_text('changed')
            self.assertIsNone(c.inspected_comparison(entry, row, ins, 'image', root)[0])


if __name__ == '__main__':
    unittest.main()
