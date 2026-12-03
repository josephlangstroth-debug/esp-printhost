#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Generator of the committed numerics vectors (contract 4.7, V1) under host/test/kc/vectors/num/.

    gen_vectors.py --section libm [--check | --update]

Runs in the noble sandbox (CPython 3.12.3, glibc 2.39) through host/tools/kc_ref/kc_noble.sh, never on the laptop. The manifest
host/test/kc/vectors/num.sha256 has the first line "# python 3.12.3" and then "<sha256>  num/<file>" lines in bytewise order.

  no flag    generate in memory and print one "<file> <lines> <sha256>" line per file
  --update   write the files of the section and their manifest lines (lines of other sections and "# " lines are kept)
  --check    regenerate and compare with the files on disk and with the manifest; prints "ok: ..." and exits 0, else "FAIL: ..." and 1

Exit 0; 1 a check failed; 2 usage; 3 wrong Python version or a reference run failed.

Section libm: libm_pow.jsonl, libm_exp.jsonl, libm_log.jsonl. Each line is
    {"fn":"libm_pow","variant":"sse2","in":["<hex x>","<hex y>"],"out":"<hex>"}
with doubles as float.hex() strings, made by kc_libm_ref (glibc 2.39) through run_ref.sh: variant "fma" is glibc's default selection on the
reference CPU, "sse2" the same binary with the FMA and AVX2 variants disabled. Per function: an edge set (signed zeros, inf, nan,
subnormals, 2^+-1022, 1, values near 1, integer and half-integer exponents or arguments, the overflow and underflow thresholds) and
xorshift64* draws of the distributions D1 and D2 (contract 4.7: 1,500 each; for pow the exponent is 0.5 + u2 * 3.0). exp also gets 1,000
draws spread over its whole finite range, because D1 and D2 are mostly beyond the overflow threshold. Every input appears once per variant.
"""
import argparse
import hashlib
import math
import os
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent                 # <root>/host/tools/kc_num
ROOT = HERE.parents[2]
VEC_DIR = ROOT / "host" / "test" / "kc" / "vectors"
MANIFEST = VEC_DIR / "num.sha256"
MANIFEST_FIRST = "# python 3.12.3"
RUN_REF = HERE / "run_ref.sh"

M64 = (1 << 64) - 1
DRAWS = 1500            # per distribution and function


class XorShift:
    """xorshift64* of contract 4.7: s ^= s >> 12; s ^= s << 25; s ^= s >> 27; out = s * 0x2545F4914F6CDD1D mod 2^64."""

    def __init__(self, seed):
        assert seed != 0
        self.s = seed & M64

    def next(self):
        s = self.s
        s ^= s >> 12
        s ^= (s << 25) & M64
        s ^= s >> 27
        self.s = s
        return (s * 0x2545F4914F6CDD1D) & M64

    def u(self):
        return (self.next() >> 11) * 2.0 ** -53


def draw_d1(rng):
    return rng.u() * 1000.0


def draw_d2(rng):
    u = rng.u()
    k = rng.next() % 41
    return u * 2.0 ** (k - 20)


def f2b(x):
    return struct.unpack("<Q", struct.pack("<d", x))[0]


def b2f(u):
    return struct.unpack("<d", struct.pack("<Q", u))[0]




INF = math.inf
NAN = math.nan
SUBMIN = b2f(1)                      # 2^-1074
DBLMAX = b2f(0x7FEFFFFFFFFFFFFF)


def uniq(values):
    """Drop repeated doubles (by bit pattern; nan counts once), keep the first occurrence."""
    seen, out = set(), []
    for v in values:
        key = "nan" if v != v else f2b(v)
        if key not in seen:
            seen.add(key)
            out.append(v)
    return out


def signed(values):
    return [s * v for v in values for s in (1.0, -1.0)]


def edge_pow_bases():
    near1 = [1.0 + k * 2.0 ** -52 for k in (-4, -3, -2, -1, 1, 2, 3, 4)] + [1.0 - 2.0 ** -53, 1.0 - 2.0 ** -30, 1.0 + 2.0 ** -30,
                                                                          0.9999999, 1.0000001, 0.99, 1.01, 1.5, 0.75]
    base = [0.0, 1.0, INF, SUBMIN, 3 * SUBMIN, b2f(0x000FFFFFFFFFFFFF), 2.0 ** -1022, 2.0 ** -1023, 2.0 ** 1022, 2.0 ** 1023, DBLMAX,
            0.5, 2.0, 3.0, 4.0, 10.0, 0.1, 1e-5, 1e-300, 1e300, 7.0, 100.0, 2.0 ** -512, 2.0 ** 512] + near1
    return uniq([-0.0, NAN] + signed(base))


def edge_pow_exponents():
    base = [0.0, 1.0, INF, 0.5, 1.5, 2.0, 2.5, 3.0, 10.0, 100.0, 1074.0, 1075.0, 2.0 ** 52, 2.0 ** 53, 2.0 ** 63, 1e10, SUBMIN, 1.0 / 3.0,
            2.0 / 3.0, 0.1, 0.99999, 1.0 + 2.0 ** -52, 1.0 - 2.0 ** -53, 1e-5, 1e300]
    return uniq([-0.0, NAN] + signed(base))


def edge_exp():
    xs = [0.0, -0.0, INF, -INF, NAN, SUBMIN, -SUBMIN, 2.0 ** -1022, -2.0 ** -1022, 2.0 ** -54, -2.0 ** -54, 2.0 ** -53, 2.0 ** -30,
          0.5, -0.5, 1.0, -1.0, 2.0, -2.0, 0.6931471805599453, -0.6931471805599453, 1e-10, -1e-10, 1e10, -1e10, 1e300, -1e300, DBLMAX,
          709.0, 709.7, 709.78, 709.782712893384, math.nextafter(709.782712893384, INF), 709.782712893385, 709.79, 710.0, 711.0, 745.0, 746.0,
          -708.0, -708.3964185322641, math.nextafter(-708.3964185322641, -INF), -708.4, -709.0, -720.0, -740.0, -744.0, -745.0,
          -745.1332191019411, math.nextafter(-745.1332191019411, -INF), -745.1332191019412, -745.14, -746.0, -750.0, -800.0, -1000.0]
    xs += [float(k) for k in range(-750, 711)]          # integers over the finite range, with all the table intervals between them
    return uniq(xs)


def edge_log():
    xs = [0.0, -0.0, 1.0, -1.0, INF, -INF, NAN, SUBMIN, 3 * SUBMIN, b2f(0x000FFFFFFFFFFFFF), 2.0 ** -1022, 2.0 ** -1023, 2.0 ** 1022,
          2.0 ** 1023, DBLMAX, 0.5, 2.0, 3.0, 10.0, 0.1, math.e, 1e-300, 1e300, -2.0, -SUBMIN]
    xs += [2.0 ** k for k in range(-1074, 1024, 7)]                           # powers of two
    xs += [1.0 + k * 2.0 ** -52 for k in range(-20, 21)]                        # the neighbours of 1
    xs += [1.0 - 2.0 ** -k for k in range(2, 53)] + [1.0 + 2.0 ** -k for k in range(2, 53)]
    lo, hi = 1.0 - 0.0625, 1.0 + float.fromhex("0x1.09p-4")                  # LO and HI of log.c: the near-1 branch is lo < x < hi
    xs += [lo, hi, math.nextafter(lo, 0.0), math.nextafter(lo, 2.0), math.nextafter(hi, 0.0), math.nextafter(hi, 2.0)]
    return uniq(xs)


def hexs(x):
    return x.hex()


def run_ref(fn, variant, lines):
    """Feed input lines to run_ref.sh vec; return the result doubles."""
    try:
        p = subprocess.run(["sh", str(RUN_REF), "vec", "--fn", fn, "--variant", variant], input="\n".join(lines) + "\n",
                           capture_output=True, text=True, check=False)
    except OSError as e:
        sys.stderr.write(f"gen_vectors: cannot run {RUN_REF}: {e}\n")
        sys.exit(3)
    if p.returncode != 0:
        sys.stderr.write(p.stderr)
        sys.stderr.write(f"gen_vectors: run_ref.sh vec --fn {fn} --variant {variant} exited {p.returncode}\n")
        sys.exit(3)
    out = p.stdout.split()
    if len(out) != len(lines):
        sys.stderr.write(f"gen_vectors: run_ref.sh returned {len(out)} results for {len(lines)} inputs ({fn} {variant})\n")
        sys.exit(3)
    return [b2f(int(w, 16)) for w in out]


def libm_inputs(fn):
    """The ordered list of input tuples (floats) of one libm function."""
    ins = []
    if fn == "pow":
        for x in edge_pow_bases():
            for y in edge_pow_exponents():
                ins.append((x, y))
        for seed, draw in ((101, draw_d1), (102, draw_d2)):
            rng = XorShift(seed)
            for _ in range(DRAWS):
                x = draw(rng)
                y = 0.5 + rng.u() * 3.0
                ins.append((x, y))
    elif fn == "exp":
        ins = [(x,) for x in edge_exp()]
        for seed, draw in ((103, draw_d1), (104, draw_d2)):
            rng = XorShift(seed)
            for _ in range(DRAWS):
                ins.append((draw(rng),))
        rng = XorShift(105)
        for _ in range(1000):
            ins.append(((rng.u() - 0.5) * 1500.0,))      # about -750 .. 750: the whole finite range and both thresholds
    elif fn == "log":
        ins = [(x,) for x in edge_log()]
        for seed, draw in ((106, draw_d1), (107, draw_d2)):
            rng = XorShift(seed)
            for _ in range(DRAWS):
                ins.append((draw(rng),))
        rng = XorShift(108)
        for _ in range(500):
            ins.append((1.0 + (rng.u() - 0.5) * 0.12,))   # the near-1 branch of log.c
    else:
        raise ValueError(fn)
    out, seen = [], set()
    for t in ins:                                          # an input appears once, whatever set it came from
        key = tuple("nan" if v != v else f2b(v) for v in t)
        if key not in seen:
            seen.add(key)
            out.append(t)
    return out


def section_libm():
    """Return {relative file name: bytes}."""
    files = {}
    for fn in ("pow", "exp", "log"):
        ins = libm_inputs(fn)
        lines = [" ".join(hexs(v) for v in t) for t in ins]
        res = {v: run_ref(fn, v, lines) for v in ("fma", "sse2")}
        diff = sum(1 for a, b in zip(res["fma"], res["sse2"]) if f2b(a) != f2b(b) and not (a != a and b != b))
        sys.stderr.write(f"libm {fn}: {len(ins)} inputs, the fma and sse2 variants of glibc differ on {diff}\n")
        out = []
        for variant in ("fma", "sse2"):
            for t, r in zip(ins, res[variant]):
                out.append('{"fn":"libm_%s","variant":"%s","in":[%s],"out":"%s"}\n'
                           % (fn, variant, ",".join('"%s"' % hexs(v) for v in t), hexs(r)))
        files[f"num/libm_{fn}.jsonl"] = "".join(out).encode()
    return files


SECTIONS = {"libm": section_libm}


def sha256(b):
    return hashlib.sha256(b).hexdigest()


def read_manifest():
    """Return (header lines, {key: sha})."""
    head, ent = [], {}
    if MANIFEST.exists():
        for line in MANIFEST.read_text().splitlines():
            if line.startswith("#"):
                head.append(line)
            elif line.strip():
                h, _, k = line.partition("  ")
                ent[k] = h
    return head, ent


def write_manifest(head, ent):
    head = [h for h in head if h != MANIFEST_FIRST]
    text = "\n".join([MANIFEST_FIRST] + head + [f"{ent[k]}  {k}" for k in sorted(ent, key=lambda s: s.encode())]) + "\n"
    MANIFEST.write_text(text)


def main():
    ap = argparse.ArgumentParser(description="generate the committed numerics vectors")
    ap.add_argument("--section", required=True, choices=sorted(SECTIONS))
    g = ap.add_mutually_exclusive_group()
    g.add_argument("--check", action="store_true")
    g.add_argument("--update", action="store_true")
    a = ap.parse_args()
    if sys.version_info[:3] != (3, 12, 3):
        sys.stderr.write("gen_vectors: CPython 3.12.3 is required (run it through kc_noble.sh), got %d.%d.%d\n" % sys.version_info[:3])
        return 3
    if "KC_WORK" not in os.environ:
        sys.stderr.write("gen_vectors: KC_WORK is not set (run it through kc_noble.sh)\n")
        return 3
    files = SECTIONS[a.section]()
    nlines = {k: v.count(b"\n") for k, v in files.items()}
    if a.update:
        head, ent = read_manifest()
        for k, v in files.items():
            (VEC_DIR / k).parent.mkdir(parents=True, exist_ok=True)
            (VEC_DIR / k).write_bytes(v)
            ent[k] = sha256(v)
        write_manifest(head, ent)
        print(f"updated: {a.section} {len(files)} files, {sum(nlines.values())} lines")
        return 0
    if a.check:
        _, ent = read_manifest()
        bad = []
        for k, v in files.items():
            p = VEC_DIR / k
            if not p.exists():
                bad.append(f"{k}: missing")
            elif p.read_bytes() != v:
                bad.append(f"{k}: differs from the regenerated file")
            if ent.get(k) != sha256(v):
                bad.append(f"{k}: manifest line missing or not the sha256 of the regenerated file")
        if not MANIFEST.exists() or MANIFEST.read_text().splitlines()[:1] != [MANIFEST_FIRST]:
            bad.append(f"{MANIFEST.name}: first line is not '{MANIFEST_FIRST}'")
        if bad:
            for b in bad:
                print("FAIL: " + b)
            return 1
        print(f"ok: {a.section} {len(files)} files, {sum(nlines.values())} lines")
        return 0
    for k, v in files.items():
        print(f"{k} {nlines[k]} {sha256(v)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
