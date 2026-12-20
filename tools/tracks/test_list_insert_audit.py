"""Instruction-derived direction regressions for the list audit machinery."""
import unittest
import tempfile
from pathlib import Path

import list_insert_audit as audit


class ListInsertAudit(unittest.TestCase):
    def test_direct_this_offset_is_not_an_element_type_match(self):
        self.assertEqual(audit.this_member_offset('(1*[(1*8300920-entry:esp+4)]+16)'), 16)
        self.assertIsNone(audit.this_member_offset('(1*some_other_object+16)'))
        text = '''namespace Example {
class Owner { /* +0x10 */ std::list<int> first;
/* +0x14 */ std::list<int> second; };
class Other { /* +0x20 */ std::list<int> first; };
}'''
        self.assertEqual(dict(audit.scoped_container_declarations(text, ('Example', 'Owner'), True)),
                         {'first': {16}, 'second': {20}})

    def test_qualified_fallback_requires_a_definition(self):
        info = audit.source.parse_demangled('dice::hfe::Player::updateAbility(float)')
        text = 'void Player::updateAbility(float /*dt*/) { queue.push_back(1); }\nPlayer::updateAbility(2);'
        definitions = audit.qualified_definitions('fixture.cpp', text, info)
        self.assertEqual(len(definitions), 1)
        self.assertEqual(definitions[0]['nparams'], 1)
        self.assertEqual(audit.source_operations(definitions[0]['body'])[0][1], 'back')

    def test_unknown_namespace_is_kept_for_free_function_pairing(self):
        index = audit.SourceIndex.__new__(audit.SourceIndex)
        index.root = audit.ROOT
        index.ledgers = {('bf2', 0x8000000): [{'file': 'fixture.cpp'}]}
        index.console_sites = {}
        definitions = audit.source.parse_file('fixture.cpp',
            'namespace unique_space { void add(int x) { queue.push_back(x); } }')[0]
        index.definitions = lambda path: definitions
        index.declarations = lambda path, *owner: {'queue': {('list', 'int')}}
        self.assertEqual(index.compare('bf2', '0x8000000', '0x8000010', 'unique_space::add(int)',
                                       'back', '_ZNSt4listIiSaIiEE6insertESt14_List_iteratorIiRiPiERKi')[2], 'agree')

    def compare_source(self, body, retail, reviewed=''):
        index = audit.SourceIndex.__new__(audit.SourceIndex)
        index.root = audit.ROOT
        index.ledgers = {('bf2', 0x8000000): [{'file': 'fixture.cpp'}]}
        index.console_sites = {}
        definitions = audit.source.parse_file('fixture.cpp', 'void Example::add(int x) ' + body)[0]
        index.definitions = lambda path: definitions
        index.declarations = lambda path, *owner: {name: {('list', 'int')} for name in ('queue', 'incoming', 'expired')}
        return index.compare('bf2', '0x8000000', '0x8000010', 'Example::add(int)',
                             retail, '_ZNSt4listIiSaIiEE6insertESt14_List_iteratorIiRiPiERKi', reviewed_operation=reviewed)

    def test_source_mismatch_is_reported(self):
        self.assertEqual(self.compare_source('{ queue.push_front(x); }', 'back')[2], 'DISAGREE')

    def test_mixed_source_receivers_require_pairing(self):
        body = '{ incoming.push_back(x); expired.push_front(x); }'
        self.assertEqual(self.compare_source(body, 'back')[2], 'unresolved')
        self.assertEqual(self.compare_source(body, 'back', 'incoming.push_back(x)')[2], 'agree')
        with self.assertRaises(ValueError):
            self.compare_source(body, 'back', 'removed.push_back(x)')

    def test_non_sequence_insert_is_not_direction_compared(self):
        self.assertNotEqual(self.compare_source('{ index.insert(x); }', 'back')[2], 'agree')

    def test_fingerprinted_assignment_tail_requires_existing_source(self):
        body = '{ own->second = previous->second; }'
        self.assertEqual(self.compare_source(body, 'back', 'copy: own->second = previous->second')[2], 'unresolved')
        with self.assertRaises(ValueError):
            self.compare_source(body, 'back', 'copy: removed = previous->second')

    def test_direction_needs_matching_container_and_element(self):
        # Review 8: OldConsole 084403B8 is list<string>, never vector<BranchState>.
        self.assertEqual(self.compare_source('{ std::vector<int> queue; queue.push_back(x); }', 'back')[2],
                         'tree has no list here')
        self.assertEqual(self.compare_source('{ std::list<float> queue; queue.push_back(x); }', 'back')[2],
                         'unresolved')
        self.assertEqual(self.compare_source('{ std::list<int> queue; queue.push_back(x); }', 'back')[2], 'agree')

    def test_equal_directions_do_not_pair_multiple_sites(self):
        body = '{ incoming.push_back(x); expired.push_back(x); }'
        self.assertEqual(self.compare_source(body, 'back')[2], 'unresolved')
        self.assertEqual(self.compare_source(body, 'back', 'incoming.push_back(x)')[2], 'agree')

    def test_repeated_expression_needs_a_line_map(self):
        body = '{ incoming.push_back(x); if (x) incoming.push_back(x); }'
        self.assertEqual(self.compare_source(body, 'back', 'incoming.push_back(x)')[2], 'unresolved')

    def test_unknown_local_cannot_inherit_member_container_type(self):
        self.assertEqual(self.compare_source('{ UnknownAlias queue; queue.push_back(x); }', 'back')[2], 'unresolved')
        self.assertEqual(self.compare_source('{ auto& queue = other; queue.push_back(x); }', 'back')[2], 'unresolved')

    def test_line_map_must_belong_to_selected_function(self):
        with tempfile.TemporaryDirectory() as temp:
            text = ('void Example::add(int x) { queue.push_back(x); }\n'
                    'void Example::other(int x) { queue.push_back(x); }\n')
            root = Path(temp)
            (root / 'fixture.cpp').write_text(text)
            index = audit.SourceIndex.__new__(audit.SourceIndex)
            index.root = root
            index.ledgers = {('bf2', 0x8000000): [{'file': 'fixture.cpp'}]}
            index.console_sites = {}
            index.definitions = lambda path: audit.source.parse_file(path, text)[0]
            index.declarations = lambda path, *owner: {'queue': {('list', 'int')}}
            args = ('bf2', '0x8000000', '0x8000010', 'Example::add(int)', 'back',
                    '_ZNSt4listIiSaIiEE6insertESt14_List_iteratorIiRiPiERKi')
            self.assertEqual(index.compare(*args, reviewed_operation='at: 1: queue.push_back(x)')[2], 'agree')
            with self.assertRaisesRegex(ValueError, 'outside the selected function'):
                index.compare(*args, reviewed_operation='at: 2: queue.push_back(x)')

    def test_nested_element_not_allocator(self):
        text = 'std::list<std::pair<int, float>, std::allocator<std::pair<int, float>>>::insert()'
        self.assertEqual(audit.list_element(text), 'std::pair<int, float>')
        self.assertEqual(audit.container_declarations('std::list<std::pair<int, float>> q;')['q'],
                         {('list', 'std::pair<int,float>')})

    def test_unrelated_fields_and_parameters_cannot_type_a_receiver(self):
        text = '''namespace demo {
            struct Other { std::list<int> queue; };
            void unrelated(std::list<int>& parameter) { std::list<int> local; }
            struct Owner {
                UnknownAlias queue;
                std::list<float> actual;
                void declaration(std::list<int>& argument);
            };
            std::list<int> global;
        }'''
        types = audit.scoped_container_declarations(text, ('demo', 'Owner'))
        self.assertEqual(types, {'actual': {('list', 'float')}, 'global': {('list', 'int')}})

    def trace(self, lines):
        text = '08000000 <fixture>:\n' + '\n'.join(
            ' %x: %s' % (0x8000000 + i, line) for i, line in enumerate(lines))
        trace = audit.Trace('fixture')
        for ins in audit.disassembly(text)[0][2]:
            trace.step(ins)
        return trace

    def test_header_is_end_not_begin(self):
        # GenericFireArm ELF 82525AE..82525CF: member +204, hidden iterator return.
        t = self.trace(['lea esi, [edi + 0x204]', 'mov eax, dword ptr [edi + 0x204]',
                        'mov dword ptr [ebp - 0x48], eax', 'lea edx, [ebp - 0x48]',
                        'mov dword ptr [esp + 0x8], edx', 'mov dword ptr [esp + 0x4], esi'])
        self.assertEqual(t.position()[0], 'back')

    def test_double_dereference_is_front(self):
        # CommunicationAgent ELF 1C46A2..1C46CD: computed per-type list address.
        t = self.trace(['lea edi, [esi + 4*eax]', 'mov eax, dword ptr [edi]',
                        'mov eax, dword ptr [eax]', 'mov dword ptr [ebp - 0x118], eax',
                        'lea edx, [ebp - 0x118]', 'mov dword ptr [esp + 0x8], edx',
                        'mov dword ptr [esp + 0x4], edi'])
        self.assertEqual(t.position()[0], 'front')

    def test_affine_member_aliases(self):
        t = self.trace(['lea esi, [ebx + 4*edi + 0x20]',
                        'mov eax, dword ptr [ebx + edi*4 + 0x20]',
                        'mov dword ptr [ebp - 0x10], eax', 'lea eax, [ebp - 0x10]',
                        'mov dword ptr [esp + 8], eax', 'mov dword ptr [esp + 4], esi'])
        self.assertEqual(t.position()[0], 'back')

    def test_unknown_iterator_is_not_middle(self):
        t = self.trace(['lea eax, [ebp - 0x10]', 'mov dword ptr [esp + 8], eax',
                        'mov dword ptr [esp + 4], esi'])
        self.assertEqual(t.position()[0], 'unresolved')

    def test_different_list_is_not_back(self):
        t = self.trace(['mov eax, dword ptr [edi]', 'mov dword ptr [ebp - 0x10], eax',
                        'lea eax, [ebp - 0x10]', 'mov dword ptr [esp + 8], eax',
                        'mov dword ptr [esp + 4], esi'])
        self.assertEqual(t.position()[0], 'unresolved')

    def test_call_kills_volatile_register(self):
        t = self.trace(['lea esi, [edi + 0x204]', 'mov eax, dword ptr [edi + 0x204]',
                        'call 0x100', 'mov dword ptr [ebp - 0x48], eax',
                        'lea edx, [ebp - 0x48]', 'mov dword ptr [esp + 8], edx',
                        'mov dword ptr [esp + 4], esi'])
        self.assertEqual(t.position()[0], 'unresolved')

    def test_source_operations_ignore_comments_and_literals(self):
        self.assertEqual(audit.source_operations('''{
            // x.push_front(a);
            const char* s = "x.push_front(a)";
            queue.insert(queue.end(), value);
        }'''), [('queue.insert(queue.end(), value)', 'back')])

    def test_source_positions(self):
        body = '{ q.push_front(a); q.emplace_back(b); q.insert(q.begin(), c); q.insert(it, d); }'
        self.assertEqual([x[1] for x in audit.source_operations(body)],
                         ['front', 'back', 'front', 'middle'])

    def test_pic_thunk_preserves_argument_registers(self):
        t = self.trace(['lea ecx, [ebp - 0x148]', 'lea esi, [edx + 8]',
                        'call 0x185cd0 <__i686.get_pc_thunk.bx>',
                        'mov eax, dword ptr [edx + 8]', 'mov dword ptr [ebp - 0x148], eax',
                        'mov dword ptr [esp + 4], esi', 'mov dword ptr [esp + 8], ecx'])
        self.assertEqual(t.position()[0], 'back')

    def test_cfg_carries_frame_spill_across_branch(self):
        name = '_ZNSt4listIiSaIiEE6insertESt14_List_iteratorIiRiPiERKi'
        text = '''08000000 <fixture>:
 8000000: lea esi, [edi + 0x20]
 8000001: lea ecx, [ebp - 0x10]
 8000002: test eax, eax
 8000003: je 0x8000005
 8000004: nop
 8000005: mov eax, dword ptr [esi]
 8000006: mov dword ptr [ebp - 0x10], eax
 8000007: mov dword ptr [esp + 4], esi
 8000008: mov dword ptr [esp + 8], ecx
 8000009: call 0x9000000 <''' + name + '''>
 800000a: ret
'''
        self.assertEqual(list(audit.insertion_sites(audit.disassembly(text)[0]))[0]['retail_position'], 'back')

    def test_local_labels_do_not_change_function_identity(self):
        text = '08000000 <fixture>:\n 8000000: nop\n08000001 <.L10>:\n 8000001: ret\n'
        functions = audit.disassembly(text)
        self.assertEqual(len(functions), 1)
        self.assertEqual(len(functions[0][2]), 2)

    def test_cached_begin_of_new_empty_list_is_end(self):
        # GameServer::unload 80B202C..80B206E: the copy loop retains its
        # destination's initial begin, which is the newly self-linked header.
        t = self.trace(['mov dword ptr [ebp - 0x28], eax', 'mov dword ptr [eax], eax',
                        'mov edx, dword ptr [eax]', 'mov dword ptr [ebp - 0x48], edx',
                        'lea ecx, [ebp - 0x28]', 'mov dword ptr [esp + 4], ecx',
                        'lea ecx, [ebp - 0x48]', 'mov dword ptr [esp + 8], ecx'])
        self.assertEqual(t.position()[0], 'back')

    def test_call_does_not_erase_unpassed_frame_spill(self):
        t = self.trace(['lea ecx, [ebp - 0x10]', 'mov dword ptr [ebp - 0x10], edi',
                        'mov dword ptr [esp], 0x10', 'call 0x100',
                        'mov eax, dword ptr [ebp - 0x10]'])
        self.assertEqual(t.reg['eax'], t.reg['edi'])

    def test_fully_inlined_link_inventory(self):
        text = '''08000000 <fixture>:
 8000000: call 0x100 <_Znwj>
 8000005: mov edx, dword ptr [esi]
 8000006: mov ecx, dword ptr [edx + 4]
 8000007: mov dword ptr [eax], edx
 8000008: mov dword ptr [eax + 4], ecx
 8000009: mov dword ptr [ecx], eax
 800000a: mov dword ptr [edx + 4], eax
 800000b: ret
'''
        self.assertEqual(len(audit.inline_link_candidates(text)), 1)

    def test_allocation_free_transfer_and_reverse(self):
        # PrettyPrinter ELF 1CCD41..1CCD7A: six stores of _M_transfer.
        text = '''08000000 <fixture>:
 8000000: mov eax, dword ptr [edx + 4]
 8000001: mov dword ptr [eax], ecx
 8000002: mov eax, dword ptr [esi + 4]
 8000003: mov dword ptr [eax], edx
 8000004: mov eax, dword ptr [ecx + 4]
 8000005: mov dword ptr [eax], esi
 8000006: mov eax, dword ptr [edx + 4]
 8000007: mov edi, dword ptr [ecx + 4]
 8000008: mov dword ptr [ecx + 4], eax
 8000009: mov eax, dword ptr [esi + 4]
 800000a: mov dword ptr [edx + 4], eax
 800000b: mov dword ptr [esi + 4], edi
 800000c: ret
'''
        self.assertEqual([r['kind'] for r in audit.linkage_inventory(text.replace('<fixture>', '<fixtureSt4list>'))], ['transfer candidate'])
        # SAI ELF 32B0A0..32B0AE swaps each node's next/prev, including head.
        text = '''08000000 <fixture>:
 8000000: mov edx, dword ptr [ecx]
 8000001: mov eax, dword ptr [ecx + 4]
 8000002: mov dword ptr [ecx], eax
 8000003: mov dword ptr [ecx + 4], edx
 8000004: mov ecx, edx
 8000005: jne 0x8000000
'''
        self.assertEqual([r['kind'] for r in audit.linkage_inventory(text.replace('<fixture>', '<fixtureSt4list>'))], ['reverse candidate'])

    def test_inventory_includes_predicate_sort_callers(self):
        # PortalManager ELF 8326F10 calls list<PortalCollision*>::sort<Pred>.
        text = '''08000000 <fixture>:
 8000000: call 0x9000000 <_ZNSt4listIiSaIiEE4sortI4PredEEvT_>
 8000005: ret
'''
        self.assertEqual([r['kind'] for r in audit.linkage_inventory(text)], ['sort<Pred>'])

    def test_member_arrow_does_not_end_template_depth(self):
        self.assertEqual(audit.split_arguments('std::make_pair((unsigned char)p->id, p)'),
                         ['std::make_pair((unsigned char)p->id, p)'])
        self.assertEqual(audit.source_operations('{ m.insert(std::make_pair(p->id, p)); }')[0][1],
                         'not-list')

    def test_erase_unchanged_begin_alias(self):
        body = '{ auto first = available.begin(); available.erase(first); }'
        self.assertEqual(audit.source_operations(body, removal=True), [('available.erase(first)', 'front')])
        body = '{ auto first = available.begin(); ++first; available.erase(first); }'
        self.assertEqual(audit.source_operations(body, removal=True), [('available.erase(first)', 'middle')])
        body = '{ auto first = available.begin(); while (!available.empty()) available.erase(first++); }'
        self.assertEqual(audit.source_operations(body, removal=True), [('available.erase(first++)', 'middle')])
        # AnimationSystem::update 8336C6F erases a loop cursor; its assignment
        # to next is textually after the call and reaches it on the back edge.
        body = '{ auto it = players.begin(); while (it != players.end()) { auto next = it; ++next; players.erase(it); it = next; } }'
        self.assertEqual(audit.source_operations(body, removal=True), [('players.erase(it)', 'middle')])

    def test_custom_allocator_prefix(self):
        # bf2 8479AEB..8479B09: this=list, header=[list+4].
        t = self.trace(['mov eax, dword ptr [ecx + 4]', 'mov dword ptr [ebp - 0x58], eax',
                        'lea edx, [ebp - 0x58]', 'mov dword ptr [esp + 4], ecx',
                        'mov dword ptr [esp + 8], edx'])
        self.assertEqual(t.position(head_offset=4)[0], 'back')
        self.assertEqual(t.position()[0], 'unresolved')

    def test_range_dispatch_has_no_hidden_iterator_return(self):
        # bf2 840484C..840488B passes list at ESP and &position at ESP+4.
        name = '_ZNSt4listIiSaIiEE18_M_insert_dispatchISt14_List_iteratorIiRKiPS3_EEEvT_'
        text = '''08000000 <fixture>:
 8000000: mov eax, dword ptr [esi]
 8000001: mov eax, dword ptr [eax]
 8000002: mov dword ptr [ebp - 0x10], eax
 8000003: lea ecx, [ebp - 0x10]
 8000004: mov dword ptr [esp], esi
 8000005: mov dword ptr [esp + 4], ecx
 8000006: call 0x9000000 <''' + name + '''>
 8000007: ret
'''
        self.assertEqual(list(audit.insertion_sites(audit.disassembly(text)[0]))[0]['retail_position'], 'front')

    def test_cached_begin_is_not_fresh_after_insert(self):
        # Opening::spotAll 368374 inserts through a retained iterator. A later
        # iteration cannot be called push_front merely because the iterator
        # originally came from begin(): insertion changes header->next.
        t = self.trace(['mov eax, dword ptr [esi]', 'mov eax, dword ptr [eax]',
                        'mov dword ptr [ebp - 0x10], eax', 'lea ecx, [ebp - 0x10]',
                        'mov dword ptr [esp + 4], esi', 'mov dword ptr [esp + 8], ecx'])
        self.assertEqual(t.position()[0], 'front')
        for i in audit.disassembly('''08000000 <fixture>:
 8000000: call 0x100 <_ZNSt4listIiSaIiEE6insertESt14_List_iteratorIiRiPiERKi>
 8000001: sub esp, 4
 8000002: lea ecx, [ebp - 0x10]
 8000003: mov dword ptr [esp + 4], esi
 8000004: mov dword ptr [esp + 8], ecx
''')[0][2]:
            t.step(i)
        self.assertEqual(t.position()[0], 'unresolved')


if __name__ == '__main__':
    unittest.main()
