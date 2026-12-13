# SPDX-License-Identifier: GPL-3.0-only
# Tests of seams.py, the seam spike of SPEC 5.8.6 (risk 12): which of the three Python seams (ADC callback, probe surface, TMC UART) hold in
# the pinned Klipper. Runs inside the noble sandbox (the cwd is the copy root, $KC_INPUTS is set):
#   KN --name s2-p0-seam -- 'python -m unittest discover -s host/tools/kc_ref -p "test_seams.py"'
import os
import re
import subprocess
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import seams  # noqa: E402  (imports Klipper only inside run())

SEAMS = os.path.join('host', 'tools', 'kc_ref', 'seams.py')
C00 = os.path.join('host', 'test', 'kc', 'scenarios', 'c', 'c00.json')
LINE = re.compile(r'^seam (adc|probe|tmc): (holds|fails \(.+\))$')


def run(*args):
    return subprocess.run([sys.executable, SEAMS] + list(args), capture_output=True, text=True)


class Seams(unittest.TestCase):
    def test_three_verdict_lines(self):
        r = run('--scenario', C00)
        self.assertEqual(r.returncode, 0, r.stderr)
        lines = r.stdout.split('\n')
        self.assertEqual(lines[-1], '', 'stdout ends with a newline')
        lines = lines[:-1]
        self.assertEqual(len(lines), 3, r.stdout)
        for line in lines:
            self.assertRegex(line, LINE)
        self.assertEqual([LINE.match(line).group(1) for line in lines], ['adc', 'probe', 'tmc'])

    def test_unreadable_scenario_is_a_usage_error(self):
        r = run('--scenario', os.path.join('host', 'test', 'kc', 'scenarios', 'c', 'nope.json'))
        self.assertEqual(r.returncode, 2, r.stderr)
        self.assertEqual(r.stdout, '')

    def test_missing_scenario_argument_is_a_usage_error(self):
        r = run()
        self.assertEqual(r.returncode, 2, r.stderr)
        self.assertEqual(r.stdout, '')


class Reason(unittest.TestCase):
    def test_exception_text_is_one_line(self):
        self.assertEqual(seams.fails(ValueError('bad\nvalue\r\n here')), 'fails (bad value here)')

    def test_empty_exception_text_names_the_type(self):
        self.assertEqual(seams.fails(KeyError()), 'fails (KeyError)')

    def test_plain_text_reason(self):
        self.assertEqual(seams.fails('no write seen'), 'fails (no write seen)')


if __name__ == '__main__':
    unittest.main()
