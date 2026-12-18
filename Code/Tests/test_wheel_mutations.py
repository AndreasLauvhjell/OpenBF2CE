"""[TEMP] Mutation-runner failure classification and reporting."""
import contextlib
import io
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import wheel_mutations as mutations


class MutationRunnerTests(unittest.TestCase):
    def run_fixture(self, failures):
        calls = []
        output = io.StringIO()
        with tempfile.TemporaryDirectory() as directory:
            build = Path(directory)

            def run(command, **kwargs):
                if '--mutation' not in command:
                    return subprocess.CompletedProcess(command, 0)
                name = command[command.index('--mutation')+1]
                calls.append(name)
                source = Path(command[3]).stem
                target = build / (source + '_dedicated_' + name)
                target.mkdir()
                code, text = failures.get(name, (1, 'FAIL expectation\n'))
                # A compile refusal leaves no run.log. It must still allow the
                # remaining mutations to execute and produce a nonzero aggregate.
                if text is not None:
                    (target / 'run.log').write_text(text)
                return subprocess.CompletedProcess(command, code, stdout='', stderr='')

            with patch('subprocess.run', side_effect=run), contextlib.redirect_stdout(output):
                status = mutations.main(['--arm', 'native', '--build', str(build)])
        return status, calls, output.getvalue()

    def test_all_missed_mutations_are_reported_before_failure(self):
        status, calls, output = self.run_fixture({
            'rpm_nan_rules': (0, ''),
            'feedback_order': (1, 'no failed assertion\n'),
            'first_wheel_return': (2, None),
        })
        self.assertEqual(status, 1)
        self.assertEqual(calls, [n for n in mutations.CASES if 'native' in mutations.ARMS[n]])
        for name in ('rpm_nan_rules', 'feedback_order', 'first_wheel_return'):
            self.assertIn(name + ': NOT detected (native)', output)
        self.assertIn('engine_drive_scale: detected (native)', output)
        self.assertEqual(len(calls), 29)
        self.assertIn('3 NOT detected', output)
        self.assertIn('gravity_division: not applicable to this arm:', output)

    def test_success_requires_every_applicable_mutation(self):
        status, calls, output = self.run_fixture({})
        self.assertEqual(status, 0)
        self.assertEqual(len(calls), 29)
        self.assertIn('native: 29 detected, 0 NOT detected', output)
        for name in mutations.SYNTHETIC_PROOFS:
            if 'native' in mutations.ARMS[name]:
                self.assertIn(name + ': detected (native); generator proof: synthetic call', output)
        self.assertEqual(len(output.splitlines()), len(mutations.CASES)+1)

    def test_each_mutation_still_matches_its_production_expression(self):
        root = Path(__file__).resolve().parents[1] / 'BF2'
        for name, (source, _, _) in mutations.CASES.items():
            with self.subTest(name=name):
                original = (root/source).read_text()
                self.assertNotEqual(original, mutations.mutate(original, name))

    def test_pe_exception_is_detected_and_keeps_its_diagnostic(self):
        with tempfile.TemporaryDirectory() as directory:
            build = Path(directory)
            target = 'bf2_wheel_mutation_torque_nan'
            (build/(target+'.exe')).touch()
            results = [subprocess.CompletedProcess([],0),
                       subprocess.CompletedProcess([],0xc0000005,stdout='',stderr='')]
            with patch('subprocess.run', side_effect=results) as run:
                result,log = mutations.pe_fixture(build,'client_wheel_contact_runtime.cpp','torque_nan')
            self.assertEqual(result.returncode,1)
            self.assertIn('FAIL fixture terminated with status 0xc0000005',log.read_text())
            self.assertEqual(run.call_args_list[-1].args[0][-2:],['+noSound','1'])

    def test_pe_timeout_is_unverified(self):
        with tempfile.TemporaryDirectory() as directory:
            build = Path(directory)
            (build/'bf2_wheel_mutation_feedback_order.exe').touch()
            results = [subprocess.CompletedProcess([],0), subprocess.TimeoutExpired([],30)]
            with patch('subprocess.run', side_effect=results):
                result,log = mutations.pe_fixture(build,'client_wheel_contact_runtime.cpp','feedback_order')
            self.assertEqual(result.returncode,124)
            self.assertNotIn('FAIL ',log.read_text())


if __name__ == '__main__':
    unittest.main()
