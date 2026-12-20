"""[CHOSEN, not recovered] Validate full-image selection and conservative triage."""
import unittest
import struct
import tempfile
from pathlib import Path
from unittest.mock import patch
import server_arithmetic_remaining as scan


class RemainingTests(unittest.TestCase):
    def test_verified_dispatch_accepts_an_omitted_zero_displacement_only_for_slot_zero(self):
        raw=bytearray(512)
        struct.pack_into('<I',raw,28,52);struct.pack_into('<H',raw,44,1)
        struct.pack_into('<8I',raw,52,1,256,0x1000,0x1000,256,256,4,4)
        struct.pack_into('<I',raw,288,0x2000)
        row=dict(image='bf2',function_address='0x2000',caller_address='0x3000',
                 call_address='0x3004',vtable_address_point='0x1020',vtable_entry='0x1020',
                 slot_offset='0x0',frequency='per event',receiver_evidence='typed predicate parameter')
        with tempfile.TemporaryDirectory() as directory:
            binary=Path(directory)/'image';binary.write_bytes(raw)
            for operand in ('*(%eax)','*0x0(%eax)'):
                bodies={0x3000:(8,8,['Game::dispatch()'],[(0x3004,'calll',operand)])}
                self.assertIn(0x2000,scan.dispatch_evidence('bf2',binary,bodies,[row]))
            bodies={0x3000:(8,8,['Game::dispatch()'],[(0x3004,'calll','*0x4(%eax)')])}
            with self.assertRaisesRegex(ValueError,'dispatch slot or caller differs'):
                scan.dispatch_evidence('bf2',binary,bodies,[row])

            bodies={0x3000:(8,8,['Game::dispatch()'],[(0x3004,'calll','*(%eax)')])}
            candidate=scan.dispatch_evidence('bf2',binary,bodies,[row])[0x2000][0]
            self.assertEqual(candidate['dispatch_certainty'],'possible by slot')
            self.assertIn('Receiver class: not established.',candidate['evidence'])
            row['dispatch_certainty']='confirmed'
            with self.assertRaisesRegex(ValueError,'receiver class evidence'):
                scan.dispatch_evidence('bf2',binary,bodies,[row])
            row['receiver_class_evidence']='ELF typed receiver; identical slot target in every compatible table'
            self.assertEqual(scan.dispatch_evidence('bf2',binary,bodies,[row])[0x2000][0]['dispatch_certainty'],
                             'confirmed')

    def test_retained_candidate_evidence_is_stable_across_regeneration(self):
        prefix = "Candidate frequency; receiver-specific dispatch unresolved. "
        row = dict(frequency="per tick for active objects", frequency_evidence=prefix * 3 + "caller path")
        first = scan.retain_candidate_frequency(row, "per event", "inference")
        self.assertEqual(first, (row['frequency'], prefix + "caller path"))
        row.update(frequency=first[0], frequency_evidence=first[1])
        self.assertEqual(scan.retain_candidate_frequency(row, "per event", "inference"), first)

    def test_recorded_dispatch_beats_a_nearer_name_at_the_same_frequency(self):
        bodies={1:(1,1,['Game::handleUpdate()'],[]),2:(1,1,['Game::middle()'],[]),
                3:(1,1,['Game::entry()'],[])}
        dispatch={3:[dict(frequency='per tick for active objects',evidence='Virtual call 1000, receiver established')]}
        rating,evidence=scan.frequency(1,bodies,{1:{2},2:{3}},'bf2','',dispatch)
        self.assertEqual(rating,'per tick for active objects')
        self.assertIn('receiver established',evidence)

    def test_a_distant_tick_dispatch_is_not_hidden_by_a_nearer_load_caller(self):
        bodies={n:(1,1,[f'Game::helper{n}()'],[]) for n in range(1,11)}
        bodies[9]=(1,1,['Game::load()'],[])
        incoming={n:{n+1} for n in range(1,8)}
        incoming[1].add(9);incoming[9]={10}
        dispatch={8:[dict(frequency='per tick for active objects',evidence='Virtual call 1000, receiver established')]}
        rating,evidence=scan.frequency(1,bodies,incoming,'bf2','',dispatch)
        self.assertEqual(rating,'per tick for active objects')
        self.assertIn('receiver established',evidence)

    def test_unresolved_dispatch_cannot_lower_a_candidate_rating(self):
        for previous in scan.FREQUENCY_RANK:
            row = dict(frequency=previous, frequency_evidence="candidate caller evidence")
            for proposed in [*scan.FREQUENCY_RANK, "unrated: virtual dispatch unresolved",
                             "no direct caller in image"]:
                rating, evidence = scan.retain_candidate_frequency(row, proposed, "no dispatch evidence")
                self.assertLessEqual(scan.frequency_rank(rating), scan.FREQUENCY_RANK[previous])
                if scan.frequency_rank(proposed) > scan.FREQUENCY_RANK[previous]:
                    self.assertIn("dispatch unresolved", evidence)

    def test_unrated_is_not_colder_than_any_recorded_partial_path(self):
        row=dict(frequency="unrated: indirect/event path",frequency_evidence="unknown callers")
        for proposed in scan.FREQUENCY_RANK:
            self.assertEqual(scan.retain_candidate_frequency(row,proposed,"partial path")[0],row["frequency"])

    def test_slot_candidate_and_confirmed_receiver_have_distinct_certainty(self):
        self.assertEqual(scan.frequency_certainty("Virtual call 1000 [possible by slot]"),"possible by slot")
        self.assertEqual(scan.frequency_certainty("Virtual call 1000 [confirmed]"),"confirmed")
        self.assertEqual(scan.frequency_certainty("Candidate frequency; Virtual call 1000 [confirmed]"),
                         "unresolved: retained upper bound")

    def test_one_established_dispatch_path_cannot_erase_a_higher_candidate(self):
        row = dict(frequency="per tick for active objects", frequency_evidence="candidate")
        rating,evidence=scan.retain_candidate_frequency(row,"per event","Virtual call 1000, receiver established")
        self.assertEqual(rating,row['frequency'])
        self.assertIn('dispatch unresolved',evidence)
        self.assertEqual(scan.retain_candidate_frequency(row,"excluded","compiler support"),
                         ("excluded","compiler support"))

    def test_saved_frequency_wording_states_a_code_fact(self):
        rows=[dict(frequency="per tick candidate: virtual dispatch unresolved",
                   frequency_evidence="Present in an image vtable. Retain in the per-tick inspection queue.")]
        scan.neutral_frequency_evidence(rows)
        self.assertNotIn("inspection queue",rows[0]["frequency_evidence"])
        self.assertIn("not fully established",rows[0]["frequency_evidence"])
        self.assertEqual(rows[0]["frequency"],"per tick candidate: virtual dispatch unresolved")

    def test_committed_verdict_cells_describe_code_and_validation_limits(self):
        for name in ("retail-tests", "retail-seams", "server-arithmetic-remaining"):
            rows=scan.read_csv(scan.ROOT / "docs/tracks/bf2" / (name+".csv"))
            for row in rows:
                for key in ("verdict", "result", "state", "note", "comparison", "test_access",
                            "test", "frequency_evidence"):
                    self.assertNotRegex(row.get(key,""),
                        r"(?i)sandbox_apply|exit[ -]?71|after library merge|merge/recheck|per-tick inspection queue|review15|re-reviewed|rechecked|merged implementation|merged dependency|requires offline sandbox|under the offline sandbox|merged body",
                        name+": "+key)

    def test_committed_dispatch_records_state_receiver_certainty(self):
        for name in ('server-dispatch-frequency','server-dispatch-receivers'):
            rows=scan.read_csv(scan.ROOT/'docs/tracks/bf2'/(name+'.csv'))
            for row in rows:
                self.assertIn(row['dispatch_certainty'],('confirmed','possible by slot','unresolved'))
                if row['dispatch_certainty']!='unresolved':
                    self.assertTrue(row['receiver_class_evidence'].strip())
                if row['dispatch_certainty']=='confirmed':
                    self.assertIn('compatible nonvirtual RTTI address points',row['receiver_class_evidence'])
                if name=='server-dispatch-receivers' and row['established_calls']:
                    for pair in row['established_calls'].split('; '):
                        caller,call=(int(value,16) for value in pair.split(':'))
                        self.assertIn(f'{caller:08X}:{call:08X} [',row['receiver_class_evidence'])

    def test_load_store_compare_and_scalar_families(self):
        for op in ("flds", "fstps", "fucompi", "fchs", "fabs", "fistpll", "addss", "movsd", "cvttss2si"):
            self.assertTrue(scan.FLOAT.fullmatch(op), op)
        for op in ("movl", "addl", "retl", "xorps", "cvtps2pd", "cvttps2dq"):
            self.assertFalse(scan.FLOAT.fullmatch(op), op)

    def test_ranges_aliases_and_zero_extent(self):
        symbols = "00001000 g F .text 00000004 body\n00001000 g F .text 00000004 alias\n00001004 l F .text 00000000 tail\n00001008 g F .text 00000002 next\n"
        asm = "00001000 <body>:\n 1000: flds (%eax)\n 1002: fstps (%eax)\n 1004: calll 0x1000 <body>\n 1008: retl\n"
        with patch.object(scan.subprocess, "check_output", side_effect=[symbols, asm]):
            bodies, incoming = scan.scan("unused")
        self.assertEqual(bodies[0x1000][:3], (4, 4, ["alias", "body"]))
        self.assertEqual(bodies[0x1004][:2], (0, 4))
        self.assertEqual(incoming[0x1000], {0x1004})

    def test_game_templates_are_not_excluded_for_std_arguments(self):
        self.assertEqual(scan.exclusion({}, ["Game::use(std::vector<float> const&)"]), "")
        self.assertTrue(scan.exclusion({}, ["std::vector<float>::size() const"]))

    def test_local_plt_call_resolves_to_body(self):
        symbols = "00001000 g F .text 00000002 body\n00001010 g F .text 00000002 caller\n"
        asm = "00000080 <body@plt>:\n 80: jmpl *%eax\n00001000 <body>:\n 1000: retl\n00001010 <caller>:\n 1010: calll 0x80 <body@plt>\n"
        with patch.object(scan.subprocess, "check_output", side_effect=[symbols, asm]):
            _, incoming = scan.scan("unused")
        self.assertEqual(incoming[0x1000], {0x1010})

    def test_no_direct_caller_is_not_unreachable(self):
        bodies = {1: (2, 2, ["Game::unknown()"], [])}
        rating, evidence = scan.frequency(1, bodies, {}, "bf2", "")
        self.assertEqual(rating, "no direct caller in image")
        self.assertIn("not resolved", evidence)

    def test_faster_caller_path_wins_over_shorter_load_path(self):
        bodies = {1:(1,1,["Game::helper()"],[]), 2:(1,1,["Game::init()"],[]),
                  3:(1,1,["Game::middle()"],[]), 4:(1,1,["EntryMove::execute()"],[]),
                  5:(1,1,["startupEntry()"],[])}
        dispatch = {4: [dict(frequency="per tick for active bots", evidence="virtual execute slot from bot update")]}
        rating, evidence = scan.frequency(1, bodies, {1:{2,3},2:{5},3:{4}}, "libaidll.so", "", dispatch)
        self.assertEqual(rating, "per tick for active bots")
        self.assertIn("0x00000004", evidence)

    def test_uncalled_template_and_handler_names_do_not_establish_frequency(self):
        for name in ("GameTemplate::getHitPoints()", "Game::handleUpdate(float)", "Game::consoleValue()"):
            bodies = {1: (2, 2, [name], [])}
            self.assertEqual(scan.frequency(1, bodies, {}, "bf2", "")[0], "no direct caller in image")

    def test_verified_dispatch_controls_uncalled_getter_frequency(self):
        bodies = {1: (2, 2, ["GameTemplate::getHitPoints()"], [])}
        for label in ("per event", "console or debug", "per tick for active objects"):
            dispatch = {1: [dict(frequency=label, evidence="virtual slot receiver established")]}
            rating, evidence = scan.frequency(1, bodies, {}, "bf2", "", dispatch)
            self.assertEqual(rating, label)
            self.assertIn("receiver established", evidence)

    def test_unresolved_virtual_parent_keeps_direct_callees_in_the_candidate_queue(self):
        for name in ("GameTemplate::getHitPoints()", "Game::handleUpdate(float)", "Game::consoleValue()"):
            bodies = {1: (2, 2, ["Game::helper()"], []), 2: (2, 2, [name], [])}
            rating, _ = scan.frequency(1, bodies, {1: {2}}, "bf2", "", virtuals={2: [{}]})
            self.assertEqual(rating, "per tick candidate: virtual dispatch unresolved")

    def test_verified_parent_dispatch_rates_its_direct_callee(self):
        bodies = {1: (2, 2, ["Game::helper()"], []), 2: (2, 2, ["GameTemplate::getHitPoints()"], [])}
        dispatch = {2: [dict(frequency="per event", evidence="damage receiver and getter slot established")]}
        rating, evidence = scan.frequency(1, bodies, {1: {2}}, "bf2", "", dispatch, {2: [{}]})
        self.assertEqual(rating, "per event")
        self.assertIn("receiver and getter slot", evidence)

    def test_confirmed_tick_beats_a_shorter_unresolved_virtual_candidate(self):
        bodies = {1:(1,1,["Game::helper()"],[]), 2:(1,1,["Game::unknown()"],[]),
                  3:(1,1,["Game::middle()"],[]),4:(1,1,["Game::dispatch()"],[])}
        dispatch = {4:[dict(frequency="per tick for active objects",evidence="Virtual call 1000, receiver established")]}
        rating, _ = scan.frequency(1,bodies,{1:{2,3},3:{4}},"bf2","",dispatch,{2:[{}]})
        self.assertEqual(rating,"per tick for active objects")

    def test_unresolved_virtual_dispatch_stays_in_the_inspection_queue(self):
        bodies = {1: (2, 2, ["GameTemplate::getHitPoints()"], [])}
        rating, evidence = scan.frequency(1, bodies, {}, "bf2", "", virtuals={1:[{}]})
        self.assertEqual(rating, "per tick candidate: virtual dispatch unresolved")
        self.assertIn("no complete receiver-specific frequency proof", evidence)

    def test_virtual_membership_uses_attested_table_extents_without_rating_slots(self):
        raw=bytearray(512)
        raw[:6]=b'\x7fELF\x01\x01';raw[18:20]=b'\x03\x00'
        struct.pack_into('<I',raw,28,52);struct.pack_into('<H',raw,44,1)
        struct.pack_into('<8I',raw,52,1,256,0x1000,0x1000,256,256,4,4)
        struct.pack_into('<5I',raw,288,0,0x3000,0x2000,0x2010,0)
        symbols='00001020 w O .rodata 00000014 vtable for GameObject\n'
        with tempfile.TemporaryDirectory() as directory:
            binary=Path(directory)/'image';binary.write_bytes(raw)
            with patch.object(scan.subprocess,'check_output',return_value=symbols):
                result=scan.virtual_entries(binary)
        self.assertEqual(result[0x2000],[dict(vtable='0x00001020',entry='0x00001028',name='GameObject',
                                           address_point='0x00001028', slot_offset='0x0')])
        self.assertNotIn(0x3000,result) # primary RTTI is not a function entry
        self.assertNotIn('frequency',result[0x2000][0])

    def test_secondary_vtable_headers_are_not_slots_and_restart_the_slot_offset(self):
        raw=bytearray(512)
        raw[:6]=b'\x7fELF\x01\x01';raw[18:20]=b'\x03\x00'
        struct.pack_into('<I',raw,28,52);struct.pack_into('<H',raw,44,1)
        struct.pack_into('<8I',raw,52,1,256,0x1000,0x1000,256,256,4,4)
        struct.pack_into('<7I',raw,288,0,0x3000,0x2000,0xfffffff0,0x3000,0x2010,0x2020)
        with tempfile.TemporaryDirectory() as directory:
            binary=Path(directory)/'image';binary.write_bytes(raw)
            with patch.object(scan.subprocess,'check_output',return_value=
                              '00001020 w O .rodata 0000001c vtable for GameObject\n'):
                result=scan.virtual_entries(binary)
        self.assertNotIn(0x3000,result)
        self.assertNotIn(0xfffffff0,result)
        self.assertEqual(result[0x2010][0]['address_point'],'0x00001034')
        self.assertEqual(result[0x2010][0]['slot_offset'],'0x0')
        self.assertEqual(result[0x2020][0]['slot_offset'],'0x4')

    def test_data_only_callback_stays_in_the_tick_candidate_queue_and_rates_its_callee(self):
        bodies={1:(1,1,['Game::helper()'],[]),2:(1,1,['Game::callback()'],[])}
        label,evidence=scan.frequency(1,bodies,{1:{2}},'bf2','',references={2:['0x1000']})
        self.assertEqual(label,'per tick candidate: table dispatch unresolved')
        self.assertIn('callback/table dispatch frequency remains unresolved',evidence)

    def test_code_materialized_callbacks_are_not_mistaken_for_uncalled_functions(self):
        bodies={1:(1,1,['Game::callback()'],[]),2:(1,1,['Game::register()'],[
            (0x20,'movl','$0x1, %eax'),(0x21,'pushl','$0x1'),
            (0x22,'leal','0x1, %eax'),(0x23,'calll','0x1'),
            (0x24,'movl','0x1, %eax'),(0x25,'movl','$0x10, %eax')]),
            3:(1,1,['Game::helper()'],[])}
        refs=scan.code_references(bodies)
        self.assertEqual(dict(refs),{1:['0x00000020','0x00000021','0x00000022']})
        label,evidence=scan.frequency(3,bodies,{3:{1}},'bf2','',code_refs=refs)
        self.assertEqual(label,'per tick candidate: callback dispatch unresolved')
        self.assertIn('address materialized',evidence)

    def test_data_reference_scan_includes_unnamed_tables_but_excludes_code_and_bss(self):
        raw=bytearray(512)
        raw[:6]=b'\x7fELF\x01\x01';raw[18:20]=b'\x03\x00'
        struct.pack_into('<I',raw,32,64);struct.pack_into('<HH',raw,46,40,4)
        for n,(kind,flags,address,offset) in enumerate([(1,2,0x1000,256),(1,6,0x2000,272),
                                                       (8,3,0x3000,288),(11,2,0x4000,304)]):
            struct.pack_into('<10I',raw,64+40*n,0,kind,flags,address,offset,16,0,0,4,0)
            struct.pack_into('<4I',raw,offset,0x4000,0,0x5000,0)
        with tempfile.TemporaryDirectory() as directory:
            binary=Path(directory)/'image';binary.write_bytes(raw)
            result=scan.data_references(binary,{0x4000,0x5000})
        self.assertEqual(dict(result),{0x4000:['0x00001000'],0x5000:['0x00001008']})

    def test_allocated_initializer_arrays_are_function_pointer_tables(self):
        for kind in (14,15,16):
            raw=bytearray(128)
            raw[:6]=b'\x7fELF\x01\x01';raw[18:20]=b'\x03\x00'
            struct.pack_into('<I',raw,32,64);struct.pack_into('<HH',raw,46,40,1)
            struct.pack_into('<10I',raw,64,0,kind,3,0x1000,112,4,0,0,4,0)
            struct.pack_into('<I',raw,112,0x4000)
            with tempfile.TemporaryDirectory() as directory:
                binary=Path(directory)/'image';binary.write_bytes(raw)
                self.assertEqual(dict(scan.data_references(binary,{0x4000})),
                                 {0x4000:['0x00001000']})

    def test_dispatch_report_keeps_all_memberships_and_marks_offset_matches_as_candidates(self):
        bodies={1:(1,1,['Game::getter()'],[]),2:(2,2,['Game::caller()'],[
            (2,'calll','*0x4(%eax)'),(3,'calll','*%eax')])}
        rows=[dict(image='bf2',address='0x1',function='Game::getter()',excluded='',
                   frequency='per tick candidate: virtual dispatch unresolved',frequency_evidence='unresolved'),
              dict(image='bf2',address='0x2',function='Game::caller()',excluded='',
                   frequency='per event',frequency_evidence='known')]
        members=[dict(name=name,address_point=f'0x{point:x}',entry=f'0x{point+4:x}',slot_offset='0x4')
                 for name,point in [('Base',0x1000),('Derived',0x2000)]]
        report=scan.dispatch_report('bf2',bodies,{}, {1:members},{1:['0x1004','0x2004']},rows)
        getters=[row for row in report if row['function_address']=='0x1']
        self.assertEqual(len(getters),2)
        for row in getters:
            self.assertEqual(row['candidate_calls'],'0x00000002')
            self.assertEqual(row['candidate_caller_frequencies'],'per event')
            self.assertEqual(row['dispatch_status'],'receiver unresolved')

    def test_register_slot_candidates_stop_at_overwrites_and_control_flow(self):
        body=[(1,'movl','0x40(%eax), %edx'),(2,'movl','%edx, %ecx'),
              (3,'calll','*%ecx'),(4,'calll','*%edx'),
              (5,'movl','0x44(%eax), %edx'),(6,'xorl','%edx, %edx'),(7,'calll','*%edx'),
              (8,'movl','0x48(%eax), %edx'),(9,'jne','0x20'),(10,'calll','*%edx'),
            (11,'calll','*(%eax)'),(12,'jmpl','*0x4(%eax)'),
            (13,'movl','0x50(%eax), %edx'),(14,'movb','$0x1, %dl'),(15,'calll','*%edx'),
            (16,'movzbl','0x54(%eax), %edx'),(17,'calll','*%edx'),
            (18,'movl','0x58(%eax), %edx'),(19,'xorb','%dh, %dh'),(20,'calll','*%edx')]
        calls=scan.indirect_calls({1:(16,16,['Game::caller()'],body)})
        self.assertEqual({k:[r['call_address'] for r in v] for k,v in calls.items()},
                         {0x40:['0x00000003'],0:['0x0000000B'],4:['0x0000000C']})

    def test_whole_image_selection_and_live_library_result(self):
        body = [(1, "flds", "(%eax)"), (2, "fstps", "(%eax)"), (3, "retl", "")]
        bodies = {1: (3, 3, ["Game::method()"], body), 4: (3, 3, ["Game::finished()"], body)}
        library = dict(image="bf2", enclosing_function_address="0x1", call_address="0x2", library_function="sinf", consumption_class="live-arithmetic")
        with patch.object(scan, "scan", return_value=(bodies, {})), patch.object(scan, "virtual_entries", return_value={}), \
                patch.object(scan, "data_references", return_value={}):
            rows, copies, count = scan.inventory("bf2", "unused", [],
                [dict(function="Game::finished()", elf_address="0x4")], [library])
        self.assertEqual(count, 2)
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0]["triage_class"], "b")
        self.assertIn("0x2", rows[0]["triage_reason"])
        self.assertEqual(copies, [])


if __name__ == "__main__":
    unittest.main()
