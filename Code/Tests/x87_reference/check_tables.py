#!/usr/bin/env python3
"""Check both checked-in engine tables against the independent generator."""
from pathlib import Path
import subprocess
import sys


def main():
    generator = Path(sys.argv[1]).resolve()
    root = Path(__file__).resolve().parents[2] / 'BF2/Platform'
    for suffix, args in (('Tables', []), ('WideTables', ['--wide'])):
        actual = subprocess.check_output([str(generator), '--engine', *args])
        expected = (root / ('X87Transcendental' + suffix + '.h')).read_bytes()
        if actual != expected:
            raise SystemExit('FAIL generated engine ' + suffix)
    print('PASS both generated engine tables')


if __name__ == '__main__':
    main()
