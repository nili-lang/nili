import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

import run


@unittest.skipUnless(sys.platform == 'linux', 'Linux wait4 benchmark runner')
class BenchmarkTests(unittest.TestCase):
    def test_samples_check_status_and_output(self):
        with tempfile.TemporaryFile() as stdout, tempfile.TemporaryFile() as stderr:
            shell = Path('/bin/sh')
            with self.assertRaisesRegex(RuntimeError, 'child exit 7: deliberate failure'):
                run.measure(shell, ['-c', 'echo 42; echo deliberate failure >&2; exit 7'],
                            2, b'42\n', stdout, stderr)
            with self.assertRaisesRegex(RuntimeError, 'differs from C'):
                run.measure(shell, ['-c', 'echo 41'], 2, b'42\n', stdout, stderr)

    def test_scaled_fib(self):
        with tempfile.TemporaryDirectory() as output:
            result = subprocess.run([sys.executable, str(run.ROOT / 'bench/run.py'), '--fib-n', '20', 'fib'],
                                    env=dict(os.environ, RUNS='3', BENCH_OUT=output),
                                    capture_output=True, text=True, check=True, timeout=20)
            self.assertIn('fib n=20', result.stdout)
            for lang in ('nili', 'c', 'rust'):
                exe = Path(output) / f'{lang}_fib'
                actual = subprocess.run([exe, '20'], capture_output=True, check=True, timeout=5)
                self.assertEqual(actual.stdout, b'6765\n')


if __name__ == '__main__':
    unittest.main()
