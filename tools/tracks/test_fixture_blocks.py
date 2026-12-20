"""[CHOSEN, not recovered] Exercise replay child failure diagnostics."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest


@unittest.skipIf(os.name == "nt", "POSIX replay runner")
class FixtureBlocksTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler = shutil.which("clang++") or shutil.which("g++")
        if not compiler:
            raise unittest.SkipTest("C++ compiler unavailable")
        cls.temporary = tempfile.TemporaryDirectory()
        directory = Path(cls.temporary.name)
        source = directory / "fixture.cpp"
        header = Path(__file__).resolve().parents[2] / "Code/Tests/retail_seams/fixture_blocks.h"
        source.write_text('#include "' + str(header) + '"\n#include <csignal>\n'
                          'unsigned checks, failures;\n'
                          'void pass(){++checks;}\n'
                          'void fail(){std::fputs("before refusal\\n",stderr);std::exit(42);}\n'
                          'void signal(){std::raise(SIGTERM);}\n'
                          'void mismatch(){++checks;++failures;std::fputs("matrix bits got=0x7f800123 expected=0x7fc00123\\n",stderr);}\n'
                          'int main(int argc,char** argv){return retail_seam::runFixtureBlocks('
                          'argc,argv,"diagnostic fixture",{{"pass",pass},{"refusal",fail},'
                          '{"signal",signal},{"mismatch",mismatch}},checks,failures);}\n')
        cls.binary = directory / "fixture"
        subprocess.run([compiler, "-std=c++14", str(source), "-o", str(cls.binary)],
                       check=True, capture_output=True, text=True)

    @classmethod
    def tearDownClass(cls):
        cls.temporary.cleanup()

    def test_parent_reports_status_signal_and_captured_output(self):
        result = subprocess.run([str(self.binary)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 1)
        self.assertIn("4 independent blocks, 3 failures", result.stdout)
        self.assertIn("block 1 (refusal): exit status 42", result.stderr)
        self.assertIn("captured output:\nbefore refusal", result.stderr)
        self.assertIn("block 2 (signal): signal ", result.stderr)
        self.assertIn("captured output: <empty>", result.stderr)
        self.assertIn("block 3 (mismatch): exit status 1", result.stderr)
        self.assertIn("matrix bits got=0x7f800123 expected=0x7fc00123", result.stderr)

    def test_direct_block_is_independent(self):
        result = subprocess.run([str(self.binary), "--block", "0"], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0)
        self.assertIn("block 0: 1 checks, 0 failures", result.stdout)
        self.assertNotIn("refusal", result.stderr)

    def test_invalid_block_refuses(self):
        for argument in ("-1", "4", "", "garbage"):
            result = subprocess.run([str(self.binary), "--block", argument], capture_output=True, text=True)
            self.assertEqual(result.returncode, 2)
