"""Compiled registration sets must include inactive bindings and duplicates."""
import unittest
import console_registered as r


class RegisteredSets(unittest.TestCase):
    def test_complete_shape_and_multiplicity(self):
        original = dict(tu='Fixture.cpp', console_name='sound.test', original_access='2',
                        original_category='17', source_list_tag='sound', list_evidence='list 0x100 insert 0x200',
                        binary_shape='arg1=string; dynamic=0; kind=0; min=1; max=1')
        actual = dict(zip(r.FIELDS, ('sound', 'sound', 'test', '2', '17', '0', '1', '1', '0', 'std::string')))
        self.assertFalse(r.compare([original], [actual])[1])
        counts, errors = r.compare([original, original], [actual])
        self.assertEqual((2, 1, 1, 0), counts['Fixture.cpp'])
        self.assertEqual(1, len(errors))
        actual['category'] = '0'
        self.assertEqual((1, 1, 1, 1), r.compare([original], [actual])[0]['Fixture.cpp'])
        self.assertEqual('unsignedint', r.type_name('unsigned int'))
        actual.update(category='17', member='Test')
        self.assertEqual((1, 1, 1, 1), r.compare([original], [actual])[0]['Fixture.cpp'])

    def test_list_identity_supplies_inherited_constructor_tag(self):
        original = dict(tu='Fixture.cpp', console_name='sound.test', original_access='2',
                        original_category='17', source_list_tag='sound', list_evidence='list 0x100 insert 0x200',
                        binary_shape='dynamic=0; kind=0; min=0; max=0')
        inherited = dict(original, source_list_tag='', console_name='sound.other')
        actual = dict(zip(r.FIELDS, ('sound', 'sound', 'test', '2', '17', '0', '0', '0', '0', '')))
        self.assertFalse(r.compare([original, inherited], [actual, dict(actual, member='other')])[1])

    def test_only_first_object_character_is_lowercased(self):
        original = dict(tu='Fixture.cpp', console_name='Sound.test', original_access='2',
                        original_category='17', source_list_tag='sound', list_evidence='list 0x100 insert 0x200',
                        binary_shape='dynamic=0; kind=0; min=0; max=0')
        actual = dict(zip(r.FIELDS, ('sound', 'sound', 'test', '2', '17', '0', '0', '0', '0', '')))
        self.assertFalse(r.compare([original], [actual])[1])
        self.assertTrue(r.compare([original], [dict(actual, object='sOUND')])[1])
        self.assertTrue(r.compare([original], [dict(actual, member='Test')])[1])

    def test_joined_publication_detects_inter_list_reordering(self):
        first = dict(tu='Fixture.cpp', console_name='Physics.first', source_list_tag='physics',
                     list_evidence='list 0x100 insert 0x200', instance='0x300')
        second = dict(first, console_name='heightmap.first', source_list_tag='heightmap', instance='0x400')
        actual = [dict(list_tag='heightmap', object='heightmap', member='first'),
                  dict(list_tag='physics', object='physics', member='first')]
        self.assertFalse(r.compare_order([first, second], actual, {'0x100': ['physics', 'heightmap']})[1])
        counts, errors = r.compare_order([first, second], actual, {'0x100': ['heightmap', 'physics']})
        self.assertTrue(errors)
        self.assertEqual((2, 2, 2, 1), counts['Fixture.cpp', '0x100'])
        self.assertTrue(r.compare_order([dict(first, console_name='pHYSICS.first'), second], actual,
                                       {'0x100': ['physics', 'heightmap']})[1])

    def test_publication_uses_module_calls_and_checks_closing_order(self):
        from pathlib import Path
        source = (Path(__file__).resolve().parents[2] / 'Code/BF2/Core/ModuleRegistry.cpp').read_text()
        order = ['world.physics', 'world.physics.heightmap', 'world.physics.collisionManager']
        self.assertEqual({'0x08b278d8': order}, r.physics_publication_order(source))
        changed = source.replace('unregisterConsoleObjects(physicsConsoleObjects())',
                                 'unregisterConsoleObjects(heightmapConsoleObjects())')
        with self.assertRaises(ValueError):
            r.physics_publication_order(changed)

    def test_original_list_can_be_split_across_source_lists(self):
        first = dict(tu='Fixture.cpp', console_name='sound.first', source_list_tag='sound',
                     list_evidence='list 0x100 insert 0x200', instance='0x300')
        second = dict(first, console_name='sound.second', instance='0x500')
        other = dict(first, console_name='other.first', source_list_tag='other', instance='0x400')
        actual = [dict(list_tag='other', object='other', member='first'),
                  dict(list_tag='sound', object='sound', member='first'),
                  dict(list_tag='sound', object='sound', member='second')]
        counts, errors = r.compare_order([second, other, first], actual)
        self.assertFalse(errors)
        self.assertEqual((3, 3, 0, 0), counts['Fixture.cpp', '0x100'])
        actual[1], actual[2] = actual[2], actual[1]
        self.assertEqual((3, 3, 2, 1), r.compare_order([first, second, other], actual)[0]['Fixture.cpp', '0x100'])
        with self.assertRaisesRegex(ValueError, 'unresolved split'):
            r.compare_order([first, other, dict(second, source_list_tag='')], actual)

    def test_order_uses_instances_and_keeps_lists_independent(self):
        first = dict(tu='Fixture.cpp', console_name='sound.first', source_list_tag='sound',
                     list_evidence='list 0x100 insert 0x200', instance='0x300')
        second = dict(first, console_name='sound.second', instance='0x400')
        other = dict(first, console_name='other.first', source_list_tag='other',
                     list_evidence='list 0x500 insert 0x600', instance='0x200')
        actual = [dict(list_tag='sound', object='sound', member='first'),
                  dict(list_tag='other', object='other', member='first'),
                  dict(list_tag='sound', object='sound', member='second')]
        counts, errors = r.compare_order([second, other, first], actual)
        self.assertFalse(errors)
        self.assertEqual((2, 2, 0, 0), counts['Fixture.cpp', '0x100'])
        actual[0], actual[2] = actual[2], actual[0]
        self.assertEqual((2, 2, 2, 1), r.compare_order([first, second, other], actual)[0]['Fixture.cpp', '0x100'])
        self.assertTrue(r.compare_order([first, second, other], actual)[1])

    def test_static_order_abstains_on_ambiguous_declarations(self):
        first = dict(tu='Fixture.cpp', file='fixture.cpp', console_name='sound.first',
                     instance='0x300', line='20')
        second = dict(first, console_name='sound.second', instance='0x400', line='10')
        self.assertEqual([2, 2, 0, 1], r.compare_source_order([first, second])[0]['Fixture.cpp'])
        second['line'] = '20'
        self.assertEqual([2, 0, 2, 0], r.compare_source_order([first, second])[0]['Fixture.cpp'])

    def test_block_moves_are_not_position_mismatches(self):
        self.assertEqual(2, r.moves([2, 3, 4, 0, 1]))
        self.assertEqual(0, r.moves([0, 1, 2]))
        self.assertEqual(2, r.moves([2, 1, 0]))

    def test_object_normalization_preserves_internal_case(self):
        self.assertEqual('objectTemplate', r.object_name('ObjectTemplate'))
        self.assertEqual('objectTemplate', r.object_name('objectTemplate'))
        first = dict(tu='Fixture.cpp', console_name='ObjectTemplate.first', source_list_tag='fixture',
                     list_evidence='list 0x100 insert 0x200', instance='0x300')
        actual = dict(list_tag='fixture', object='objectTemplate', member='first')
        self.assertFalse(r.compare_order([first], [actual])[1])
        self.assertTrue(r.compare_order([first], [dict(actual, object='objecttemplate')])[1])

    def test_physics_publication_joins_split_lists(self):
        from pathlib import Path
        source = Path('Code/BF2/Core/ModuleRegistry.cpp').read_text()
        publication = r.physics_publication_order(source)
        order = publication['0x08b278d8']
        self.assertEqual(['world.physics', 'world.physics.heightmap',
                          'world.physics.collisionManager'], order)
        rows = [dict(tu='ModulePhysics.cpp', console_name='physics.' + str(i), source_list_tag=tag,
                     list_evidence='list 0x08b278d8 insert 0x200', instance=hex(0x300+i))
                for i, tag in enumerate(order)]
        # Manifest list traversal is independent of publication order.
        manifest = [dict(list_tag=tag, object='physics', member=str(i))
                    for i, tag in reversed(list(enumerate(order)))]
        key = ('ModulePhysics.cpp', '0x08b278d8')
        self.assertEqual((3, 3, 0, 0), r.compare_order(rows, manifest, publication)[0][key])
        reversed_order = {'0x08b278d8': list(reversed(order))}
        self.assertTrue(r.compare_order(rows, manifest, reversed_order)[1])
        bad_close = source.replace('unregisterConsoleObjects(physicsConsoleObjects())',
                                   'unregisterConsoleObjects(heightmapConsoleObjects())')
        with self.assertRaisesRegex(ValueError, 'missing or duplicate'):
            r.physics_publication_order(bad_close)


if __name__ == '__main__':
    unittest.main()
