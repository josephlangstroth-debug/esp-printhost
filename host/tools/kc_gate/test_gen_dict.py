# SPDX-License-Identifier: GPL-3.0-only
# T0 self-test of host/tools/kc_gen_dict.py. Imports nothing from the repo; runs the generator as a subprocess (python3 -I).
# Run on the cluster: JP --name s2-t0-dict --also /home/joseph/klipper-esp32-full/skr2-firmware -- python3 -I -m unittest discover -s host/tools/kc_gate -p 'test_gen_dict.py'
import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
GEN = os.path.join(os.path.dirname(HERE), "kc_gen_dict.py")
REAL_DICT = "/home/joseph/klipper-esp32-full/skr2-firmware/klipper.dict"


def run_gen(*args):
    return subprocess.run([sys.executable, "-I", GEN, *args], capture_output=True)


class GenDictTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)

    def path(self, name):
        return os.path.join(self.tmp.name, name)

    def write(self, name, data):
        p = self.path(name)
        with open(p, "wb") as f:
            f.write(data)
        return p

    def test_real_dictionary(self):
        out = self.path("skr2_dict.h")
        r = run_gen(REAL_DICT, "--out", out)
        self.assertEqual(r.returncode, 0, r.stderr)
        with open(REAL_DICT, "rb") as f:
            src = f.read()
        with open(out, "rb") as f:
            hdr = f.read()
        self.assertIn(b'kSkr2DictSha256Hex[] = "bce533cf2f7164a3', hdr)
        a = hdr.index(b'R"KCD(') + len(b'R"KCD(')
        b = hdr.index(b')KCD"', a)
        self.assertEqual(hdr[a:b], src)
        line = r.stdout.decode().strip()
        self.assertTrue(line.startswith("kc_gen_dict: wrote %s (%d bytes, sha256 bce533cf2f7164a3" % (out, len(src))), line)

    def test_closing_delimiter_in_file(self):
        p = self.write("bad_delim.dict", b'{"a": ")KCD\\"", "b": ")KCD"}')
        out = self.path("o.h")
        r = run_gen(p, "--out", out)
        self.assertEqual(r.returncode, 3, r.stderr)
        self.assertFalse(os.path.exists(out))

    def test_not_json(self):
        p = self.write("bad_json.dict", b"this is not json")
        out = self.path("o.h")
        r = run_gen(p, "--out", out)
        self.assertEqual(r.returncode, 3, r.stderr)
        self.assertFalse(os.path.exists(out))

    def test_no_argument(self):
        r = run_gen()
        self.assertEqual(r.returncode, 2, r.stderr)
        self.assertIn(b"usage", r.stderr)


if __name__ == "__main__":
    unittest.main()
