"""Synthetic refusal certificates; no recovered engine behavior is modeled."""
import collections
import unittest

import twin_roots as roots
import twin_differences as differences


class RootControls(unittest.TestCase):
    def test_diamond_counts_a_waiting_row_once(self):
        start = ('candidate', 'refused', 1, 2)
        a, b, terminal = ('callee', 'flow', 3, 4), ('callee', 'flow', 5, 6), ('object', 'flow', 7, 8)
        edges = collections.defaultdict(set, {start: {a,b}, a: {terminal}, b: {terminal}})
        waits, direct, cycles = roots.reachable_roots({start: {}}, edges, {terminal: 'unknown indexed object extent'})
        self.assertEqual(waits[terminal], {start})
        self.assertFalse(direct[terminal])
        self.assertFalse(cycles)

    def test_local_failure_does_not_make_an_unchecked_callee_a_blocker(self):
        live = [dict(address='0x1', server='0x2', route='', reason='different normalized instruction count')]
        audit = [dict(address='0x1', server='0x2', route='refused', witness='null')]
        graph = [dict(kind='callee',route='flow',address='0x3',server='0x4',reason='',
                      local_reason='',dependencies='[]',witness='null')]
        starts, edges, local = roots.refusal_graph(live,audit,graph)
        waits,_,_ = roots.reachable_roots(starts,edges,local)
        self.assertEqual(set(waits),set(starts))

    def test_data_witness_keeps_its_actual_addresses(self):
        live = [dict(address='0x1',server='0x2',route='',
                     reason='unproven callee counterpart 0x3->0x4: unknown writable global size')]
        audit = [dict(address='0x1',server='0x2',route='refused',witness='["global","flow",5,6]')]
        starts,edges,local = roots.refusal_graph(live,audit,[])
        waits,_,_ = roots.reachable_roots(starts,edges,local)
        self.assertEqual(set(waits),{('global','flow',5,6)})

    def test_other_unproven_aligned_calls_are_retained_after_the_first_failure(self):
        live = [dict(address='0x1',server='0x2',route='',
                     reason='unproven callee counterpart 0x3->0x4: unknown writable global size')]
        audit = [dict(address='0x1',server='0x2',route='refused',witness='["global","flow",5,6]')]
        sites = [dict(address='0x1',server='0x2',route='flow',client_target='0x7',dedicated_target='0x8',
                      evidence='unproven',reason='unproven callee counterpart 0x7->0x8: callee fallback: different function extents')]
        starts,edges,local = roots.refusal_graph(live,audit,[],sites)
        waits,_,_ = roots.reachable_roots(starts,edges,local)
        self.assertEqual(set(waits),{('global','flow',5,6),('callee','flow',7,8)})

    def test_passing_caller_does_not_wait_for_an_open_callee_body(self):
        live = [dict(address='0x1',server='0x2',route='server-twin',reason='')]
        sites = [dict(address='0x1',server='0x2',route='flow',client_target='0x7',dedicated_target='0x8',
                      evidence='unproven',reason='unproven callee counterpart 0x7->0x8: callee fallback: different function extents')]
        starts,edges,local = roots.refusal_graph(live,[],[],sites)
        self.assertFalse(starts)
        self.assertFalse(edges)
        self.assertFalse(local)

    def test_unknown_cause_stops_generation(self):
        with self.assertRaisesRegex(ValueError,'unclassified refusal'):
            roots.cause('new unexamined obligation')

    def test_conflicting_global_is_identified_by_its_explicit_data_pair(self):
        reason = 'writable global mapping conflict 0x100->0x200'
        self.assertEqual(roots.terminal_identity(('callee','flow',1,2),reason),
                         ('global','flow',0x100,0x200))
        self.assertEqual(roots.terminal_identity(('global','flow',3,4),'writable global mapping conflict'),
                         ('global','flow',3,4))
        live = [dict(address='0x1',server='0x2',route='',reason=reason)]
        audit = [dict(address='0x1',server='0x2',route='refused',witness='null')]
        starts,edges,local = roots.refusal_graph(live,audit,[])
        waits,_,_ = roots.reachable_roots(starts,edges,local)
        self.assertEqual(set(waits),{('global','refused',0x100,0x200)})

    def test_terminal_cycle_is_reported_even_alongside_a_local_failure(self):
        start = ('candidate','refused',1,2)
        a,b,terminal = ('callee','flow',3,4),('callee','flow',5,6),('global','flow',7,8)
        edges = collections.defaultdict(set,{start:{a,terminal},a:{b},b:{a}})
        waits,_,cycles = roots.reachable_roots({start:{}},edges,{terminal:'unknown writable global size'})
        self.assertEqual(cycles,{a:'unestablished-cycle'})
        self.assertEqual(set(waits),{a,terminal})

    def test_absent_certificate_is_missing_proof_and_never_an_assumed_cycle(self):
        start = ('candidate','refused',1,2)
        absent = ('callee','flow',3,4)
        waits,_,cycles = roots.reachable_roots({start:{}},collections.defaultdict(set,{start:{absent}}),{})
        self.assertEqual(cycles,{absent:'certificate-missing'})
        self.assertEqual(waits[absent],{start})

    def test_token_diagnostics_retain_changed_calls_fields_and_constants(self):
        for left,right,kind in [
                (['mov eax, dword ptr [ecx + 0x10]'],['mov eax, dword ptr [ecx + 0x14]'],'field-offset'),
                (['push 0x1'],['push 0x2'],'constant'),
                ([('call','direct','client:0x1')],[('call','direct','dedicated:0x2')],'call-counterpart-unproved'),
                ([('call','import','a!f')],[('call','import','a!g')],'call-target'),
                (['ret'],['xor eax, eax','ret'],'extra-or-missing-instructions'),
                (['mov eax, ecx'],['mov edx, ecx'],'instruction-or-register')]:
            kinds,edits = differences.changed_classes(left,right)
            self.assertIn(kind,kinds)
            self.assertTrue(edits)


if __name__ == '__main__':
    unittest.main()
