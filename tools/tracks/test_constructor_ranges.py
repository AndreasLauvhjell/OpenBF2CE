"""Fixed-fill evidence bounds writes without inventing element stores or values."""

import unittest

from constructor_ranges import apply_bounds, apply_attributions, bounded_events, FILLS
from constructor_reads import candidate_rows
from constructor_stores import extract, parse_listing
from constructor_defaults import opaque_range_rows, rows_for


class ConstructorRangesTest(unittest.TestCase):
    def assert_fill_candidates(self, ctor, events, initialized, retained):
        bounded = apply_bounds(events, FILLS.get(ctor, []))
        fields = [dict(member="field_%x" % off, offset=off, source="fixture.h:1")
                  for off in initialized + retained]
        text = "100: movl 4(%esp), %eax\n" + "\n".join(
            "%x: movl 0x%x(%%eax), %%edx" % (0x104 + 4*n, off)
            for n, off in enumerate(initialized + retained))
        text += "\n%x: retl" % (0x104 + 4*len(fields))
        body = parse_listing(text)
        method = (dict(address=0x100, demangled="X::read()"), body,
                  extract(body, include_reads=True))
        def candidates(writes):
            return [r["member"] for r in candidate_rows("X", dict(address=ctor), fields, writes, [method])]
        self.assertEqual(candidates(bounded), ["field_%x" % off for off in retained])
        self.assertEqual(len(candidates([dict(e, conditional=True) for e in bounded])), len(fields))
        self.assertEqual(apply_bounds(events, FILLS.get(0x100, [])), events)
        self.assertEqual(len(candidates(apply_bounds(events, FILLS.get(0x100, [])))), len(fields))
        class OtherImage:
            data = b"unverified image"
        self.assertEqual(bounded_events(OtherImage(), ctor, events), events)
        with self.assertRaises(ValueError):
            apply_bounds([dict(events[0], width=1)], FILLS[ctor])

    def test_particle_complete_constructor_masks_keep_sample_gaps_and_tail(self):
        events = [dict(kind="store", address=a, offset=None, width=4, value=0,
                       conditional=False, loop=True, indexed=True)
                  for a in (0x8209b1e, 0x8209b4e, 0x8209b7e, 0x8209bae)]
        self.assert_fill_candidates(0x8209950, events,
            [0x2b4, 0x2c0, 0x460, 0x46c, 0x60c, 0x618, 0x7b8, 0x7c4],
            [0x2b0, 0x2c4, 0x470, 0x61c, 0x7c8])

    def test_emitter_masks_and_caches_keep_the_intervening_fields(self):
        for ctor, stores in ((0x81ff3d0, (0x81ff4b6, 0x81ff6f6)),
                             (0x81ff710, (0x81ff7f6, 0x81ffa36))):
            events = [dict(kind="store", address=a, offset=None, width=4, value=0,
                           conditional=False, loop=True, indexed=True) for a in stores]
            self.assert_fill_candidates(ctor, events, [0x350, 0x35c, 0x378, 0x388],
                                        [0x34c, 0x360, 0x374, 0x38c])

    def test_spawner_slots_keep_the_following_delay_outside_the_fill(self):
        for ctor, stores in ((0x8190ec0, (0x8190f20, 0x8190f2e)),
                             (0x8191000, (0x8191060, 0x819106e))):
            events = [dict(kind="store", address=a, offset=None, width=4, value=0,
                           conditional=False, loop=True, indexed=True) for a in stores]
            self.assert_fill_candidates(ctor, events, [0x170, 0x174, 0x180, 0x184], [0x16c, 0x188])

    def test_help_record_fills_cover_only_the_two_three_string_groups(self):
        ctor = 0x8227410
        events = [dict(kind="store", address=address, offset=start, width=4,
                       value=0x8990c4c, conditional=False, loop=True, indexed=True)
                  for address, start in ((0x8227468, 0x10), (0x8227488, 0x1c))]
        bounded = apply_bounds(events, FILLS.get(ctor, []))
        self.assertEqual([(e.get("range_start"), e.get("range_end")) for e in bounded],
                         [(0x10, 0x1c), (0x1c, 0x28)])
        body = parse_listing("100: movl 4(%esp), %eax\n104: movl 0x18(%eax), %edx\n108: movl 0x24(%eax), %edx\n10c: movl 0x28(%eax), %eax\n110: retl")
        fields = [dict(member=n, offset=o, source="fixture.h:1") for n, o in
                  (("lastString", 0x18), ("lastSound", 0x24), ("following", 0x28))]
        method = (dict(address=0x100, demangled="X::read()"), body, extract(body, include_reads=True))
        self.assertEqual([r["member"] for r in candidate_rows("X", dict(address=ctor), fields,
                                                           bounded, [method])], ["following"])
        # Conditional fills and another constructor cannot discharge these reads.
        conditional = [dict(e, conditional=True) for e in bounded]
        self.assertEqual(len(candidate_rows("X", dict(address=ctor), fields, conditional, [method])), 3)
        self.assertEqual(apply_bounds(events, FILLS.get(0x100, [])), events)
        class Image:
            data = b"unverified image"
        self.assertEqual(bounded_events(Image(), ctor, events), events)
        with self.assertRaises(ValueError):
            apply_bounds([dict(events[0], width=1)], FILLS[ctor])

    def test_quad_plane_loop_covers_six_normals_but_no_plane_distance(self):
        for ctor, stores in ((0x831d0e0, (0x831d110, 0x831d113, 0x831d116)),
                             (0x831d1c0, (0x831d1f0, 0x831d1f3, 0x831d1f6))):
            events = apply_bounds([dict(kind="store", address=address, offset=None, width=4,
                                       value=0, conditional=False, loop=True, indexed=False)
                                   for address in stores], FILLS[ctor])
            body = parse_listing("100: movl 4(%esp), %eax\n104: movl 0x30(%eax), %edx\n108: movl 0x88(%eax), %edx\n10c: movl 0x3c(%eax), %edx\n110: movl 0x8c(%eax), %eax\n114: retl")
            fields = [dict(member=name, offset=off, source="fixture.h:1") for name, off in
                      (("firstNormal", 0x30), ("lastNormal", 0x88), ("firstDistance", 0x3c), ("lastDistance", 0x8c))]
            rows = candidate_rows("X", dict(address=ctor), fields, events,
                                  [(dict(address=0x100, demangled="X::read()"), body,
                                    extract(body, include_reads=True))])
            self.assertEqual([r["member"] for r in rows], ["firstDistance", "lastDistance"])

    def test_sound_loop_covers_eleven_pointers_and_not_the_following_node(self):
        for ctor, address in ((0x8270e90, 0x8270ef2), (0x8270f00, 0x8270f62)):
            event = dict(kind="store", address=address, offset=0x20, width=4,
                         value=0, conditional=False, loop=True, indexed=True)
            bounded = apply_bounds([event], FILLS[ctor])
            self.assertEqual((bounded[0]["range_start"], bounded[0]["range_end"]), (0x20, 0x4c))
            body = parse_listing("100: movl 4(%esp), %eax\n104: movl 0x48(%eax), %edx\n108: movl 0x4c(%eax), %edx\n10c: retl")
            fields = [dict(member="lastSound", offset=0x48, source="fixture.h:1"),
                      dict(member="soundNode", offset=0x4c, source="fixture.h:2")]
            rows = candidate_rows("X", dict(address=ctor), fields, bounded,
                                  [(dict(address=0x100, demangled="X::tick()"), body,
                                    extract(body, include_reads=True))])
            self.assertEqual([r["member"] for r in rows], ["soundNode"])

    def test_soldier_weapon_loops_cover_all_slots_but_not_team(self):
        for ctor in (0x81a6340, 0x81a68c0):
            fills = FILLS[ctor]
            events = [dict(kind="unattributed store", address=address, offset=None,
                           width=4, value=0, conditional=False, loop=True, indexed=True)
                      for addresses, *_ in fills for address in addresses]
            bounded = apply_bounds(events, fills)
            # The three lanes collectively cover each complete vector; each
            # lane alone retains its holes. Active pointers end before +19c.
            covered = set()
            for event in bounded:
                for offset in range(event["range_start"], event["range_end"], event["range_stride"]):
                    covered.update(range(offset, offset + event["width"]))
            self.assertEqual(covered, set(range(0x16c, 0x19c)))
            body = parse_listing("100: movl 4(%esp), %eax\n104: movl 0x190(%eax), %edx\n108: movl 0x198(%eax), %edx\n10c: movl 0x19c(%eax), %edx\n110: movl 0x1b4(%eax), %edx\n114: retl")
            fields = [dict(member=name, offset=offset, source="fixture.h:1")
                      for name, offset in (("firstWeapon", 0x190), ("lastWeapon", 0x198),
                                           ("previousWeapon", 0x19c), ("team", 0x1b4))]
            rows = candidate_rows("X", dict(address=ctor), fields, bounded,
                                  [(dict(address=0x100, demangled="X::tick()"), body,
                                    extract(body, include_reads=True))])
            self.assertEqual([row["member"] for row in rows], ["previousWeapon", "team"])

    def test_single_fire_action_loop_covers_exactly_three_bytes(self):
        for ctor, store in ((0x826b760, 0x826b7e2), (0x826b800, 0x826b882)):
            event = dict(kind="store", address=store, offset=0x135, width=1, value=0,
                         conditional=False, loop=True, indexed=True)
            events = apply_bounds([event], FILLS[ctor])
            self.assertEqual((events[0]["range_start"], events[0]["range_end"]), (0x135, 0x138))
            body = parse_listing("100: movl 4(%esp), %eax\n104: movb 0x137(%eax), %dl\n108: movb 0x138(%eax), %dl\n10c: retl")
            fields = [dict(member="lastAction", offset=0x137, source="fixture.h:1"),
                      dict(member="nextFlag", offset=0x138, source="fixture.h:2")]
            rows = candidate_rows("X", dict(address=ctor), fields, events,
                                  [(dict(address=0x100, demangled="X::tick()"), body, extract(body, include_reads=True))])
            self.assertEqual([r["member"] for r in rows], ["nextFlag"])

    def test_inspected_receiver_attribution_keeps_computed_operands_computed(self):
        events = [dict(kind="unattributed store", address=0x100, offset=None, width=4,
                       value=None, conditional=False, loop=False, indexed=False)]
        for value in (None, 0):
            restored = apply_attributions(events, {0x100: (0x20, 4, value)})[0]
            self.assertEqual((restored["kind"], restored["offset"], restored["width"], restored["value"]),
                             ("store", 0x20, 4, value))
        for changed in (dict(events[0], width=1), dict(events[0], offset=0x24)):
            with self.assertRaises(ValueError):
                apply_attributions([changed], {0x100: (0x20, 4, 0)})
        with self.assertRaises(ValueError):
            apply_attributions([], {0x100: (0x20, 4, 0)})

    def test_strided_lanes_retain_their_holes_and_computed_values(self):
        events = [dict(kind="unattributed store", address=0x100, offset=None, width=4,
                       value=None, conditional=False, loop=True, indexed=False)]
        bounded = apply_bounds(events, [((0x100,), 0x20, 3, 12)])
        self.assertEqual(len(bounded), 1)
        self.assertEqual((bounded[0]["range_start"], bounded[0]["range_end"], bounded[0]["range_stride"]), (0x20, 0x3c, 12))
        self.assertIsNone(bounded[0]["value"])
        self.assertTrue(bounded[0]["loop"])
        self.assertIsNone(bounded[0]["offset"])

    def test_bounded_fill_does_not_obscure_an_unrelated_scalar(self):
        field = dict(name="m_counter", type="int", offset=0x10, array="", init=None, file="fixture.h", line=1)
        first = dict(kind="store", address=0x100, offset=0x10, width=4, value=7, conditional=False, loop=False)
        fill = dict(kind="store", address=0x104, offset=None, width=4, value=0, conditional=False, loop=True, indexed=True)
        fill = apply_bounds([fill], [((0x104,), 0x20, 16, 4)])[0]
        row = rows_for("X", dict(address=0x100), [first, fill], [field], [dict(prefix=": m_counter(7)", body="{}")])[0]
        self.assertEqual(row["outcome"], "equal")
        opaque = [dict(field, name="_pad20", offset=0x20, type="char", array="[64]"),
                  dict(field, name="_pad80", offset=0x80, type="char", array="[4]")]
        rows = opaque_range_rows("X", dict(address=0x100), opaque, [fill])
        self.assertIn("bounded fill intersects", rows[0]["reason"])
        self.assertIn("no attributed store", rows[1]["reason"])

    def test_wrong_image_and_changed_store_width_cannot_use_inspected_bounds(self):
        class Image:
            data = b"another image"
        events = [dict(kind="store", address=0x81966a0, offset=0x2a4, width=4)]
        self.assertEqual(bounded_events(Image(), 0x81962e0, events), events)
        with self.assertRaises(ValueError):
            apply_bounds([dict(events[0], width=1)], [((0x81966a0,), 0x2a4, 64, 4)])


if __name__ == "__main__":
    unittest.main()
