"""Checks for image-prefix parsing and the nonexecuted Windows fatal tail."""
from pathlib import Path
import tempfile
import unittest
from unittest import mock

import marker_check as markers


class SourceBoundaries(unittest.TestCase):
    def test_image_prefix_does_not_hide_following_definition(self):
        source = '''namespace dice { namespace hfe {
void Player::handleFrameUpdate(float delta) {
#if !DEDICATED
if (client()) { if (camera()) {
#else
if (server()) { if (camera()) {
#endif
update(delta);
} }
}
// BF2.exe 0x004FDC30.
bool Player::_setVehicle(world::IObject* vehicle, int seat) { return true; }
} }
'''
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'Player.cpp'
            path.write_text(source)
            with mock.patch.object(markers, 'REPO', directory), mock.patch.object(
                    markers.bl, 'REPO', directory):
                definitions, _, _ = markers.scan(['Player.cpp'])
        matches = [d for d in definitions if d['comps'] == ['Player', '_setVehicle']]
        self.assertEqual(len(matches), 1)
        self.assertEqual(matches[0]['namespaces'], ['dice', 'hfe'])
        self.assertIn('0x004FDC30', matches[0]['comment'])
        self.assertEqual(matches[0]['line'], 12)
        self.assertTrue(matches[0]['image_supplement'])

    def test_windows_debug_tail_keeps_write_after_breakpoint(self):
        # PE 455181/455182 and dedicated 439029/43902A: observe control flow
        # separately in debug_callback_runtime; never deliver either fault here.
        root = Path(__file__).resolve().parents[2]
        source = (root / 'Code/BF2/Core/Debug.cpp').read_text()
        tail = source.split('if (forceAbort)', 1)[1].split('// Types 6/7', 1)[0]
        code, _ = markers.bl.blank_code(tail)
        self.assertIn('#if defined(_WIN32)', tail)
        windows = tail.split('#if defined(_WIN32)', 1)[1].split('#else', 1)[0]
        self.assertEqual(windows.split(), ['__debugbreak();', '*static_cast<volatile',
                         'unsigned', 'int*>(nullptr)', '=', '0x7306B;'])
        self.assertIn('abort();', code)


if __name__ == '__main__':
    unittest.main()
