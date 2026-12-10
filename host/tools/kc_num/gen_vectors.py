#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Generator of the committed numerics vectors (contract 4.7, V1) under host/test/kc/vectors/num/.

    gen_vectors.py --section libm|pynum|sum|round|vlq|cmd [--check | --update]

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
Plan 3 task NU.7 adds libm_tan.jsonl and libm_acos.jsonl (glibc 2.39's tan and acos, both variants). tan: an edge set (signed zeros, inf,
nan, subnormals, +-2^-27, k*pi/4 for k in -16..16 with their neighbours, the range limits 0.125, 0.787, 25.0, 1e8 and 105414350.0 with the
neighbours of the last, 1e9, 1e15, 1e300, DBLMAX, each with both signs), then 1,500 draws each of D1 and D2 and 1,000 of D3 (seeds 109, 110,
111). acos: an edge set (signed zeros, +-1 with their neighbours inside and outside [-1, 1], +-2, +-inf, nan, +-2^-57, +-2^-58, 0.125, 0.5,
0.75 and 0.96875 with their neighbours, 1 - 2^-k for k in 2..52, the last two groups with both signs), then 1,500 draws each of D1 and D2 and
1,500 of D0 (seeds 112, 113, 114), every draw put through the acos input rule (acos_rule below; it is the V2 stream's rule of kc_libm_ref.c
and numstream.h, under which D0 is only signed).

Discriminators (task P1.3): glibc's FMA and SSE2 variants differ on only about one input in a thousand, so each function also gets a scan:
SCAN_DRAWS (2e7) xorshift64* draws of D1 and of D2 (pow: x, then y = 0.5 + u2 * 3.0), for log also 2e7 draws of 1 + (u - 0.5) * 0.12 (the
near-1 branch, tried first: it carries the count, F3 measured about 4 differences per 2e6 log results elsewhere), run in both variants through
run_ref.sh in chunks of SCAN_CHUNK. The scan of a function stops as soon as SCAN_WANT (300) differing inputs are kept (or its draws are used
up); it keeps those and the first SCAN_EQUAL (500) inputs with a finite nonzero equal result, and they join the function's inputs. The
generator exits 3 when pow or exp keeps fewer than 300 or log fewer than 40 differing inputs. tan scans D1 and D2 (seeds 208, 209), acos
D0 and D2 under the acos input rule (seeds 210, 211); each must keep SCAN_MIN differing inputs (tan 40, acos 40). The five functions are
scanned in parallel processes (the result does not depend on that; G1 stage 3 gives the job five CPUs).

Section pynum (task P1.4): the CPython 3.12.3 results of the pynum core functions, no reference binary needed: py_pow, py_pow2,
py_pow2_feed_differs (every F in 1..60000 with (F/60)**2 != x*x, the line carries "F"), py_math_pow, py_exp, py_log, py_sqrt, py_div,
py_floordiv, py_mod, py_min, py_max, py_int, py_int_clock (int(t*168e6) and int(s*freq), contract 4.7), py_int_round (int(x+.5)), py_floordiv_i,
py_mod_i. Plan 3 task NU.1 adds py_degrees and py_radians (math.degrees and math.radians over the edge set plus pi, -pi, pi/2, 90, 180, 360, 1e308
and -1e308, then the random set). Task NU.2 adds py_isclose (math.isclose as 0 or 1 over pairs of the edge set, twelve tolerance pairs including
NaN and negative ones, and near-equal random pairs). Task NU.7 adds py_tan (math.tan over the edge set of libm tan, then the random set) and
py_acos (math.acos over the edge set of libm acos, which holds values outside [-1, 1], then the random set with every draw outside [-1, 1]
replaced by its frexp mantissa except on every fifth draw); math.tan of an infinity and math.acos outside [-1, 1] are the error lines
"Value", "math domain error". The section also lists recorded_fixture.jsonl (task P1.6, hand-written, V3 line shape of
contract 4.7) and recorded_fixture_ext.jsonl (plan 3 task NU.3, the kinds int, sqrt, degrees, radians) in the manifest: --update hashes the files as they are, --check verifies the hashes; they are never regenerated. Random sets: xorshift64* seed 20261202, 3,000 draws per function (distribution D<i % 4>, contract 4.7), after the edge sets. An
error line has "err" (ZeroDivision, Overflow or Value) and "msg" (str(exception)); a case CPython does not answer the way the C++ side can
(a negative base with a fractional exponent returns a complex, a result outside int64 is a big int) carries "host":true and only the
kind is compared.

Section sum (task P1.5): py_sum.jsonl. Every list is written twice, with "mode":"neumaier312" (CPython 3.12.3 sum()) and "mode":"naive311" (the
left fold from the int 0 start, which is the 3.11 float loop). The lists are the special cases of seed/py/sum_model.py (cancellation, -0.0 starts,
overflow with a non-finite compensation, nan and inf) and 3,000 xorshift64* lists of 2 to 4 terms (seed 20261202) that include cancellation sets
(last term = -first), non-finite terms and a -0.0 first term. The list in "in" is an array of hex strings.

Section round (task P1.5): py_round.jsonl, round(x, n) of CPython 3.12.3: exact ties on both sides of the point with the doubles next to them, the
three sites of Klipper (bed_mesh.py:680, 1404 and 1498: n = 2 and 6), the edges of n (323, 324, -308, -309) and 3,000 xorshift64* draws (seed
20261202, x = u * 1000, n = next() % 7). A result that rounds up out of range is an error line ("Overflow", "rounded value too large to represent").

Section vlq (task P1.8): vlq/encode.jsonl and vlq/decode.jsonl, made by Klipper's own msgproto.py (PT_uint32, PT_int32, PT_uint16, PT_int16 and
PT_byte .encode / .parse) on invented values; their manifest is host/test/kc/vectors/vlq.sha256 (the other sections use num.sha256). msgproto.py
is read from ${KC_KLIPPER:-/shared/home/hpc/ratos-esp/s2u/klipper/klippy} and used only when its sha256 is 6175fb2b...5ed0. Encode lines
{"pt","v","bytes"}: the edge values of the five range tests and of every power of two up to the int64 limits under every PT, then 1,500
xorshift64* draws of 1 to 63 bits. Decode lines {"pt","bytes","out"}: canonical encodings under every PT, non-minimal, padded and trailing-byte
forms, random complete quantities of up to 12 bytes, every single byte below 0x80 (a signed result outside int64 is left out). The section
fails (exit 3) when the pinned line {"pt":"Byte","bytes":"7f","out":4294967295} is missing from the decode file.

Section cmd (task P1.10): vlq/cmd_encode.jsonl (manifest line in vlq.sha256 too), made by Klipper's own MessageParser.create_command on invented
command texts over the SKR2 dictionary (the JSON text inside host/test/kc/golden/skr2_dict.h, loaded with process_identify(decompress=False)).
Lines {"cmd":"<text>","bytes":"<hex>"} or {"cmd":"<text>","err":"<msgproto.error text>"}. The file holds: the cases of the unit tests; the
integer notations of int(value, 0) (the pinned allocate_oids count=010 0_1 5_0 +5 0x 0b11 0o17, and the rest of the grammar, int64 limits
included, never a value beyond int64); buffer texts for int(value, 16) (config_spi_shutdown with abc, empty and 0x1f pinned, odd and prefixed
and signed and underscored texts, 255 bytes; a buffer of 256 or more is left out: Klipper returns a list with a length above 255); errors of every kind; one random line for every message name (commands and responses)
and 380 further random draws (xorshift64* seed 20261202 + 2) with random argument order, notation, 64-bit clocks, enumeration keys, buffers and
whitespace. The section fails (exit 3) with fewer than 400 lines or when a name of the dictionary's `commands` has no line that encodes.
"""
import argparse
import concurrent.futures
import functools
import hashlib
import json
import math
import os
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent                 # <root>/host/tools/kc_num
ROOT = HERE.parents[2]
VEC_DIR = ROOT / "host" / "test" / "kc" / "vectors"
MANIFEST = VEC_DIR / "num.sha256"                         # the manifest of every section but vlq (each section has one manifest, MANIFESTS below)
MANIFEST_FIRST = "# python 3.12.3"
RUN_REF = HERE / "run_ref.sh"

M64 = (1 << 64) - 1
DRAWS = 1500            # per distribution and function
SCAN_DRAWS = 20_000_000   # per distribution and function: the discriminator scan
SCAN_CHUNK = 500_000
SCAN_WANT = 300           # differing inputs kept per function
SCAN_EQUAL = 500          # equal inputs kept per function
SCAN_MIN = {"pow": 300, "exp": 300, "log": 40, "tan": 40, "acos": 40}   # the generator fails (exit 3) below this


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


def neighbours(v):
    """v and the doubles next to it on both sides."""
    return [v, math.nextafter(v, -INF), math.nextafter(v, INF)]


def edge_tan():
    """The edge set of tan (plan 3 NU.7): the multiples k*pi/4 (k in -16..16) with their neighbours, then the range limits of glibc's s_tan.c
    and the huge arguments with both signs."""
    kq = [x for k in range(-16, 17) for x in neighbours(k * math.pi / 4)]
    big = 105414350.0
    base = [SUBMIN, 3 * SUBMIN, b2f(0x000FFFFFFFFFFFFF), 2.0 ** -27, 0.125, 0.787, 25.0, 1e8] + neighbours(big) + [1e9, 1e15, 1e300, DBLMAX]
    return uniq([0.0, -0.0, INF, -INF, NAN] + kq + signed(base))


def edge_acos():
    """The edge set of acos (plan 3 NU.7): both ends of [-1, 1] with the doubles inside and outside, values outside, the tiny arguments, the
    range limits of glibc's e_asin.c with their neighbours and 1 - 2^-k, all with both signs."""
    ends = neighbours(1.0) + [2.0, INF, 2.0 ** -57, 2.0 ** -58]
    mid = [x for v in (0.125, 0.5, 0.75, 0.96875) for x in neighbours(v)] + [1.0 - 2.0 ** -k for k in range(2, 53)]
    return uniq([0.0, -0.0, NAN] + signed(ends) + signed(mid))


def acos_rule(draw):
    """The acos input rule of plan 3 NU.7 (written identically in kc_libm_ref.c and numstream.h) around a draw function: x = draw; an x with
    |x| > 1 becomes its frexp mantissa (same sign, magnitude in [0.5, 1)); then one more next() whose low bit 1 negates x."""
    def folded(rng):
        x = draw(rng)
        if abs(x) > 1.0:
            x = math.frexp(x)[0]
        if rng.next() & 1:
            x = -x
        return x
    return folded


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
    elif fn == "tan":
        ins = [(x,) for x in edge_tan()]
        for seed, draw, n in ((109, draw_d1, DRAWS), (110, draw_d2, DRAWS), (111, draw_d3, 1000)):
            rng = XorShift(seed)
            for _ in range(n):
                ins.append((draw(rng),))
    elif fn == "acos":
        ins = [(x,) for x in edge_acos()]
        for seed, draw in ((112, draw_d1), (113, draw_d2), (114, draw_d0)):
            rng = XorShift(seed)
            folded = acos_rule(draw)
            for _ in range(DRAWS):
                ins.append((folded(rng),))
    else:
        raise ValueError(fn)
    out, seen = [], set()
    for t in ins:                                          # an input appears once, whatever set it came from
        key = tuple("nan" if v != v else f2b(v) for v in t)
        if key not in seen:
            seen.add(key)
            out.append(t)
    return out


def draw_near1(rng):
    return 1.0 + (rng.u() - 0.5) * 0.12


def scan_streams(fn):
    """The draw streams of the discriminator scan of one function: (seed, draw function) in scan order."""
    if fn == "pow":
        return [(201, draw_d1), (202, draw_d2)]
    if fn == "exp":
        return [(203, draw_d1), (204, draw_d2)]
    if fn == "tan":
        return [(208, draw_d1), (209, draw_d2)]
    if fn == "acos":
        return [(210, acos_rule(draw_d0)), (211, acos_rule(draw_d2))]
    return [(205, draw_near1), (206, draw_d1), (207, draw_d2)]


def scan_discriminators(fn):
    """Scan the draws of one function in both variants; return (differing inputs, equal inputs, draws used), each input a tuple of floats."""
    diffs, equals, used = [], [], 0
    for seed, draw in scan_streams(fn):
        rng = XorShift(seed)
        for _ in range(0, SCAN_DRAWS, SCAN_CHUNK):
            ins = []
            for _ in range(SCAN_CHUNK):
                x = draw(rng)
                ins.append((x, 0.5 + rng.u() * 3.0) if fn == "pow" else (x,))
            used += len(ins)
            lines = [" ".join(hexs(v) for v in t) for t in ins]
            res = {v: run_ref(fn, v, lines) for v in ("fma", "sse2")}
            for t, a, b in zip(ins, res["fma"], res["sse2"]):
                if f2b(a) != f2b(b) and not (a != a and b != b):
                    if len(diffs) < SCAN_WANT:
                        diffs.append(t)
                elif len(equals) < SCAN_EQUAL and a == a and a not in (0.0, INF, -INF):
                    equals.append(t)
            if len(diffs) >= SCAN_WANT:
                return diffs, equals, used
    return diffs, equals, used


def libm_function(fn):
    """One function's file: (bytes, a log line, an error text or None). Runs in a worker process."""
    try:
        ins = libm_inputs(fn)
        diffs, equals, used = scan_discriminators(fn)
        if len(diffs) < SCAN_MIN[fn]:
            return None, "", f"gen_vectors: the scan of libm {fn} kept {len(diffs)} differing inputs in {used} draws, {SCAN_MIN[fn]} are required"
        have = set(tuple("nan" if v != v else f2b(v) for v in t) for t in ins)
        for t in diffs + equals:                         # an input appears once, whatever set it came from
            key = tuple(f2b(v) for v in t)
            if key not in have:
                have.add(key)
                ins.append(t)
        lines = [" ".join(hexs(v) for v in t) for t in ins]
        res = {v: run_ref(fn, v, lines) for v in ("fma", "sse2")}
        diff = sum(1 for a, b in zip(res["fma"], res["sse2"]) if f2b(a) != f2b(b) and not (a != a and b != b))
        msg = (f"libm {fn}: {len(ins)} inputs, the fma and sse2 variants of glibc differ on {diff} "
               f"(scan: {len(diffs)} differing and {len(equals)} equal inputs kept from {used} draws)")
        out = []
        for variant in ("fma", "sse2"):
            for t, r in zip(ins, res[variant]):
                out.append('{"fn":"libm_%s","variant":"%s","in":[%s],"out":"%s"}\n'
                           % (fn, variant, ",".join('"%s"' % hexs(v) for v in t), hexs(r)))
        return "".join(out).encode(), msg, None
    except SystemExit as e:                              # run_ref exits 3 when a reference run fails (its message is already on stderr)
        return None, "", f"gen_vectors: libm {fn}: the reference run failed (exit {e.code})"


def section_libm():
    """Return {relative file name: bytes}. The five functions run in parallel processes."""
    files = {}
    fns = ("pow", "exp", "log", "tan", "acos")
    with concurrent.futures.ProcessPoolExecutor(max_workers=len(fns)) as pool:
        results = list(pool.map(libm_function, fns))
    for fn, (data, msg, err) in zip(fns, results):
        if err:
            sys.stderr.write(err + "\n")
            sys.exit(3)
        sys.stderr.write(msg + "\n")
        files[f"num/libm_{fn}.jsonl"] = data
    return files


# ---- section pynum (task P1.4): CPython 3.12.3 results of the pynum core functions -------------------------------------------------

PYNUM_SEED = 20261202      # xorshift64* seed of every random set of the section (a fresh generator per file)
PYNUM_DRAWS = 3000         # draws per function
KIND = {ZeroDivisionError: "ZeroDivision", OverflowError: "Overflow", ValueError: "Value"}
TWO63 = 2.0 ** 63


def draw_d0(rng):
    return rng.u()


def draw_d3(rng):
    """The bit pattern of the next output as a double; nan and inf are skipped."""
    while True:
        x = b2f(rng.next())
        if x == x and abs(x) != INF:
            return x


def draw_x(rng, i):
    """Draw i of a random set: the distribution D<i % 4> of contract 4.7, signed except D3 (whose sign is in the bits)."""
    d = i % 4
    x = (draw_d0, draw_d1, draw_d2, draw_d3)[d](rng)
    if d != 3 and rng.next() & 1:
        x = -x
    return x


def vline(fn, ins, *, out=None, err=None, msg=None, host=False, extra=None):
    """One vector line, keys in the order of contract 4.7 (fn, extra fields, in, then out or err, msg, host)."""
    d = {"fn": fn}
    if extra:
        d.update(extra)
    d["in"] = [v.hex() if isinstance(v, float) else v for v in ins]
    if err is not None:
        d["err"] = err
        d["msg"] = msg or ""
        if host:
            d["host"] = True
    else:
        d["out"] = out.hex() if isinstance(out, float) else out
    return json.dumps(d, separators=(",", ":")) + "\n"


def evaluate(fn, f, ins, *, extra=None):
    """Run f(*ins) under CPython and make the vector line: a value, or the exception kind and str(exception)."""
    try:
        r = f(*ins)
    except tuple(KIND) as e:
        return vline(fn, ins, err=KIND[type(e)], msg=str(e), extra=extra)
    return vline(fn, ins, out=r, extra=extra)


def eval_int(x):
    """py_int: int(x). A result outside int64 is a Python big int, the C++ side throws Overflow (host line, kind compared only)."""
    try:
        v = int(x)
    except tuple(KIND) as e:
        return vline("py_int", [x], err=KIND[type(e)], msg=str(e))
    if not (abs(x) < TWO63):
        return vline("py_int", [x], err="Overflow", host=True)
    return vline("py_int", [x], out=v)


def eval_int2(fn, f, a, b):
    try:
        v = f(a, b)
    except tuple(KIND) as e:
        return vline(fn, [a, b], err=KIND[type(e)], msg=str(e))
    if not (-(1 << 63) <= v < (1 << 63)):
        return vline(fn, [a, b], err="Overflow", host=True)
    return vline(fn, [a, b], out=v)


def edge_values():
    vs = [0.0, -0.0, NAN, INF, -INF, SUBMIN, -SUBMIN, 3 * SUBMIN, b2f(0x000FFFFFFFFFFFFF), 2.0 ** -1022, 2.0 ** -1023, 2.0 ** 1022,
          2.0 ** 1023, DBLMAX, -DBLMAX, 1.0, -1.0, 0.5, -0.5, 1.5, 2.0, -2.0, 2.5, 3.0, -3.0, 5.0, 0.1, 0.3, -0.3, 1.0 / 3.0,
          1e-300, 1e300, 2.0 ** 52, 2.0 ** 53, 2.0 ** 63, 16.0, 100.0, 0.25]
    return uniq(vs)


def pairs(vals_a, vals_b):
    return [(a, b) for a in vals_a for b in vals_b]


def lines_unary(fn, f, edge, rng_extra):
    """Edge values then PYNUM_DRAWS draws; rng_extra(rng, i) makes draw i."""
    rng = XorShift(PYNUM_SEED)
    xs = list(edge) + [rng_extra(rng, i) for i in range(PYNUM_DRAWS)]
    return "".join(evaluate(fn, f, [x]) for x in uniq(xs))


def pynum_pow_inputs():
    bases = edge_values() + [7.0, 10.0, -7.0, 1e-5, 1.0 + 2.0 ** -52, 1.0 - 2.0 ** -53, -(1.0 + 2.0 ** -52)]
    exps = [0.0, -0.0, NAN, INF, -INF, 1.0, -1.0, 2.0, -2.0, 3.0, -3.0, 0.5, -0.5, 1.0 / 3.0, 2.0 / 3.0, 1e300, -1e300, 2.0 ** 53, 2.0 ** 63,
            1074.0, 1075.0, -1075.0, 10.0, 100.0, 1000.0, -1000.0, 0.1, 2.5, 4.0, 1e-5]
    ins = pairs(uniq(bases), uniq(exps))
    rng = XorShift(PYNUM_SEED)
    for i in range(PYNUM_DRAWS):
        x = draw_x(rng, i)
        if i % 5 == 4:
            y = float(rng.next() % 13) - 6.0              # integer exponents: odd and even, negative bases
        else:
            y = 0.5 + rng.u() * 3.0
        ins.append((x, y))
    out, seen = [], set()
    for t in ins:
        key = tuple("nan" if v != v else f2b(v) for v in t)
        if key not in seen:
            seen.add(key)
            out.append(t)
    return out


def pow_line(t):
    """py_pow: CPython returns a complex for a negative base with a fractional exponent (and raises OverflowError "complex exponentiation"
    when that overflows): the C++ side throws Unsupported there, whatever CPython did (host line)."""
    x, y = t
    if x < 0.0 and abs(x) != INF and abs(y) != INF and y == y and y != math.floor(y):
        return vline("py_pow", t, err="Unsupported", host=True)
    return evaluate("py_pow", lambda a, b: a ** b, t)


def file_pow():
    return "".join(pow_line(t) for t in pynum_pow_inputs())


def file_math_pow():
    return "".join(evaluate("py_math_pow", math.pow, t) for t in pynum_pow_inputs())


def pow2_inputs():
    xs = list(edge_values())
    xs += [F / 60.0 for F in (1, 2, 3, 30, 60, 100, 161, 322, 644, 1288, 2576, 3000, 60000)]
    for k in range(-1021, 1022, 2):                      # the neighbours of sqrt(2^k) for odd k: x*x lands next to a power of two
        s = math.sqrt(2.0 ** k)
        xs += [s, math.nextafter(s, 0.0), math.nextafter(s, INF)]
    for e in range(150, 166):                           # the Dekker range guard: 1e-165..1e-150 and 1e150..1e165
        for v in (10.0 ** -e, 10.0 ** e):
            xs += [v, math.nextafter(v, 0.0), math.nextafter(v, INF)]
    rng = XorShift(PYNUM_SEED + 1)
    for _ in range(300):                                 # log-uniform inside the guard decades
        e = 150 + 15 * rng.u()
        xs += [10.0 ** -e, 10.0 ** e]
    rng = XorShift(PYNUM_SEED)
    xs += [draw_x(rng, i) for i in range(PYNUM_DRAWS)]
    xs += [-x for x in xs[:200]]
    return uniq(xs)


def file_pow2():
    return "".join(evaluate("py_pow2", lambda x: x ** 2.0, [x]) for x in pow2_inputs())


def file_pow2_feed_differs():
    """Every F in 1..60000 whose (F/60)**2 differs from x*x (the 18 known of the first 30,000 are among them)."""
    out = []
    for F in range(1, 60001):
        x = F / 60.0
        r = x ** 2.0
        if f2b(r) != f2b(x * x):
            out.append(vline("py_pow2", [x], out=r, extra={"F": F}))
    return "".join(out)


def file_exp():
    def mk(rng, i):
        if i % 5 == 4:
            return (rng.u() - 0.5) * 1500.0
        return draw_x(rng, i)
    edge = edge_exp() + [700.0, -700.0, 709.0, -745.0, 1e-20, -1e-20]
    return lines_unary("py_exp", math.exp, uniq(edge), mk)


def file_log():
    def mk(rng, i):
        if i % 5 == 4:
            return 1.0 + (rng.u() - 0.5) * 0.12
        return draw_x(rng, i)
    return lines_unary("py_log", math.log, edge_log(), mk)


def file_sqrt():
    def mk(rng, i):
        return draw_x(rng, i)
    edge = edge_values() + [4.0, 9.0, 2.0 ** -1074, 1e-300]
    return lines_unary("py_sqrt", math.sqrt, uniq(edge), mk)


def arith_pairs(small):
    ev = edge_values()
    ins = pairs(ev, ev)
    rng = XorShift(PYNUM_SEED)
    for i in range(PYNUM_DRAWS):
        a = draw_x(rng, i)
        b = draw_x(rng, rng.next() % 4)
        r = rng.next() % 50
        if r == 0:
            b = 0.0 if rng.next() & 1 else -0.0
        elif small and i % 6 == 5:                         # one-decimal values: the known float_divmod corrections
            a = float(int(rng.next() % 2001) - 1000) / 10.0
            b = float(int(rng.next() % 61) - 30) / 10.0
        ins.append((a, b))
    out, seen = [], set()
    for t in ins:
        key = tuple("nan" if v != v else f2b(v) for v in t)
        if key not in seen:
            seen.add(key)
            out.append(t)
    return out


def file_arith(fn, f):
    return "".join(evaluate(fn, f, t) for t in arith_pairs(True))


def file_int():
    def mk(rng, i):
        if i % 5 == 4:
            return (rng.u() - 0.5) * 2.0 ** 65             # reaches |x| >= 2^63
        return draw_x(rng, i)
    edge = [0.0, -0.0, 0.5, -0.5, 1.5, -1.5, 0.9999999999999999, -0.9999999999999999, 1.0, 2.9999999999999996, 3.0000000000000004,
            2.0 ** 31, 2.0 ** 32, 2.0 ** 52, 2.0 ** 53, 2.0 ** 62, TWO63, -TWO63, math.nextafter(TWO63, 0.0), -math.nextafter(TWO63, 0.0),
            math.nextafter(TWO63, INF), INF, -INF, NAN, DBLMAX, SUBMIN, 1e18, -1e18, 123456789.987654321]
    rng = XorShift(PYNUM_SEED)
    xs = uniq(edge + [mk(rng, i) for i in range(PYNUM_DRAWS)])
    return "".join(eval_int(x) for x in xs)


CLOCK_FREQ = 168e6         # the main MCU clock; 50e6 is the linux-process MCU of the rpi


def file_int_clock():
    """int(t * 168e6) (print_time_to_clock) and int(s * freq) (seconds_to_clock), t and s = k/1000 and k/60 for k = 0..2000, also behind the
    0.25 start, with the nextafter neighbours of every integer product. The input of a line is the double the product made."""
    ps = []
    for freq, starts in ((CLOCK_FREQ, (0.0, 0.25)), (50e6, (0.0,))):
        for start in starts:
            for k in range(2001):
                for t in (k / 1000.0, k / 60.0):
                    ps.append((start + t) * freq if start else t * freq)
    xs = []
    for p in ps:
        xs.append(p)
        if p == math.floor(p):
            xs += [math.nextafter(p, -INF), math.nextafter(p, INF)]
    return "".join(eval_int(x) for x in uniq(xs))


def file_int_round():
    """int(x + .5) for x in 0.49999999999999994, 0.5, 1.5, 2.5, -0.5, 2^52-0.5, 2^53."""
    xs = [0.49999999999999994, 0.5, 1.5, 2.5, -0.5, 2.0 ** 52 - 0.5, 2.0 ** 53]
    return "".join(eval_int(x + 0.5) for x in xs)


def int_edges():
    return [0, 1, -1, 2, -2, 3, -3, 7, -7, 10, -10, 100, -1000, 2 ** 31, -2 ** 31, 2 ** 32, -2 ** 32, 2 ** 62, -2 ** 62,
            2 ** 63 - 1, -2 ** 63, 168000000, 60, 1000]


def int_pairs():
    ev = int_edges()
    ins = [(a, b) for a in ev for b in ev]
    rng = XorShift(PYNUM_SEED)
    for _ in range(PYNUM_DRAWS):
        def one():
            nbits = 1 + rng.next() % 63
            v = rng.next() >> (64 - nbits)
            return -v if rng.next() & 1 else v
        a, b = one(), one()
        if rng.next() % 40 == 0:
            b = 0
        ins.append((a, b))
    return list(dict.fromkeys(ins))


def file_int2(fn, f):
    return "".join(eval_int2(fn, f, a, b) for a, b in int_pairs())


def file_angle(fn, f):
    """py_degrees, py_radians (plan 3 NU.1): math.degrees / math.radians, which never raise (degrees(1e308) is inf)."""
    return lines_unary(fn, f, uniq(edge_values() + [math.pi, -math.pi, math.pi / 2, 90.0, 180.0, 360.0, 1e308, -1e308]), draw_x)


def draw_acos_domain(rng, i):
    """Draw i of the random set of py_acos (plan 3 NU.7): draw_x, and an x outside [-1, 1] becomes its frexp mantissa except on every fifth
    draw, so that most draws reach acos and some raise."""
    x = draw_x(rng, i)
    if abs(x) > 1.0 and i % 5 != 4:
        x = math.frexp(x)[0]
    return x


ISCLOSE_TOLS = [(0.0, 0.0), (1e-09, 1e-09), (1e-3, 0.0), (0.5, 0.0), (0.0, 1e-3), (INF, 0.0), (0.0, INF), (NAN, 0.0), (1e-09, NAN),
                (-1.0, 0.0), (1e-09, -1.0), (-0.0, 0.0)]


def file_isclose():
    """py_isclose (plan 3 NU.2): math.isclose(a, b, rel_tol=r, abs_tol=t) as 0 or 1, or the ValueError of a negative tolerance. Every pair of the
    edge set with the defaults (1e-09, 0.0), the first 12 edge values pairwise under each of ISCLOSE_TOLS, then PYNUM_DRAWS pairs (a, a times a
    factor within 2e-9 of 1)."""
    ins = [[a, b, 1e-09, 0.0] for a, b in pairs(edge_values(), edge_values())]
    first = edge_values()[:12]
    ins += [[a, b, r, t] for r, t in ISCLOSE_TOLS for a, b in pairs(first, first)]
    rng = XorShift(PYNUM_SEED)
    for i in range(PYNUM_DRAWS):
        a = draw_x(rng, i)
        ins.append([a, a * (1.0 + (rng.u() - 0.5) * 4e-9), 1e-09, 0.0])
    return "".join(evaluate("py_isclose", lambda a, b, r, t: int(math.isclose(a, b, rel_tol=r, abs_tol=t)), t) for t in ins)


def section_pynum():
    files = {
        "py_pow": file_pow(), "py_pow2": file_pow2(), "py_pow2_feed_differs": file_pow2_feed_differs(), "py_math_pow": file_math_pow(),
        "py_exp": file_exp(), "py_log": file_log(), "py_sqrt": file_sqrt(),
        "py_div": file_arith("py_div", lambda a, b: a / b), "py_floordiv": file_arith("py_floordiv", lambda a, b: a // b),
        "py_mod": file_arith("py_mod", lambda a, b: a % b),
        "py_min": file_arith("py_min", lambda a, b: min(a, b)), "py_max": file_arith("py_max", lambda a, b: max(a, b)),
        "py_int": file_int(), "py_int_clock": file_int_clock(), "py_int_round": file_int_round(),
        "py_floordiv_i": file_int2("py_floordiv_i", lambda a, b: a // b), "py_mod_i": file_int2("py_mod_i", lambda a, b: a % b),
        "py_degrees": file_angle("py_degrees", math.degrees), "py_radians": file_angle("py_radians", math.radians),
        "py_isclose": file_isclose(),
        "py_tan": lines_unary("py_tan", math.tan, edge_tan(), draw_x),
        "py_acos": lines_unary("py_acos", math.acos, edge_acos(), draw_acos_domain),
    }
    out = {f"num/{k}.jsonl": v.encode() for k, v in files.items()}
    # the hand-written recorded-input fixtures (task P1.6; plan 3 NU.3 for the kinds int, sqrt, degrees, radians) are never regenerated: they
    # join the section only so that --update hashes them and --check verifies the hashes
    for name in ("recorded_fixture.jsonl", "recorded_fixture_ext.jsonl"):
        fixture = VEC_DIR / "num" / name
        if not fixture.exists():
            sys.stderr.write(f"gen_vectors: {fixture} is missing (it is hand-written and committed)\n")
            sys.exit(3)
        out[f"num/{name}"] = fixture.read_bytes()
    return out


# ---- sections sum and round (task P1.5) --------------------------------------------------------------------------------------------


def sum_neumaier312(values):
    """CPython 3.12.3 sum() of a list of floats (start = the int 0). An empty list gives the int 0, written as 0.0."""
    return float(sum(values))


def sum_naive311(values):
    """The CPython 3.11 float loop: the left fold from the int 0 start (0 + x is a float add, an empty list stays the int 0)."""
    return float(functools.reduce(lambda a, b: a + b, values, 0))


SUM_MODES = (("neumaier312", sum_neumaier312), ("naive311", sum_naive311))


def sum_edge_lists():
    """The special cases of sum_model.py (cancellation, -0.0 starts, overflow and non-finite compensation, NaN and inf) and the hand values."""
    big = 1e308
    return [
        [], [-0.0], [0.0], [-0.0, -0.0], [0.0, -0.0], [-0.0, 0.0], [-0.0, 1.0], [1.0, -1.0], [-1.0, 1.0], [5e-324], [-5e-324, 5e-324],
        [1e100, 1.0, -1e100], [1.0, 1e100, -1e100], [1e100, -1e100, 1.0], [1e16, 1.0, 1.0, -1e16], [1.0, 1e16, 1.0, -1e16],
        [0.1] * 10, [0.1] * 3, [0.1] * 100, [0.1, 0.2, 0.3], [0.3, 0.2, 0.1], [0.1, 0.2], [0.7, 0.1, 0.2], [1.0, 1e-16, 1e-16, 1e-16],
        [1e-8, 1.0, -1.0], [3.0, 5e-324, -3.0],
        [big, big], [big, big, -big], [-big, -big, big], [big, -big, big], [big, 1.0, -big], [big, big, big, -big],
        [INF], [INF, 1.0], [1.0, INF], [INF, INF], [-INF, -INF, 1.0], [INF, 1.0, -INF],
        [INF, -INF], [-INF, 1.0], [NAN], [NAN, 1.0], [1.0, NAN], [1.0, 2.0, NAN], [NAN, INF],
        [INF, NAN, -INF], [1.0, INF, 1.0, -INF],
        [2.0 ** 53, 1.0, 1.0], [2.0 ** 53, 1.0, 1.0, 1.0], [1.0, 2.0 ** 53, 1.0], [-(2.0 ** 53), 1.0, 1.0],
        [x * x for x in (1.5, -2.25, 3.125)], [x * x for x in (100.1, 200.2, 300.3)], [x * x for x in (0.001, 0.002, 0.003)],
    ]


def sum_random_lists():
    """3,000 lists of 2 to 4 terms: terms drawn like the random sets of the section pynum (distribution D<i % 4> of contract 4.7), then one of
    16 shapes picked by the generator: a -0.0 first term, a non-finite term, the last term negating the first (a cancellation set), all zeros."""
    rng = XorShift(PYNUM_SEED)
    out, i = [], 0
    for _ in range(3000):
        n = 2 + rng.next() % 3
        L = [draw_x(rng, i + j) for j in range(n)]
        i += n
        shape = rng.next() % 16
        if shape == 0:
            L[0] = -0.0
        elif shape == 1:
            L[rng.next() % n] = (INF, -INF, NAN)[rng.next() % 3]
        elif 2 <= shape <= 5:
            L[-1] = -L[0]
        elif shape == 6:
            L = [-0.0] * n
        elif shape == 7:
            L[0], L[-1] = 0.0, -0.0
        out.append(L)
    return out


def file_sum():
    lines = []
    for L in sum_edge_lists() + sum_random_lists():
        for mode, f in SUM_MODES:                      # written once per mode: the same list, each mode's own answer
            lines.append(vline("py_sum", [[x.hex() for x in L]], out=f(L), extra={"mode": mode}))
    return "".join(lines)


def round_tie_inputs():
    """Exact ties of the decimal rounding (the binary value is exactly halfway) with the doubles next to them on both sides."""
    xs = []
    for n in range(0, 7):                              # x = odd / 2^(n+1): x * 10^n has the fractional part exactly .5
        for m in range(1, 2 ** (n + 2), 2):
            for base in (0.0, 100.0, 12345.0):
                t = base + m / 2.0 ** (n + 1)
                xs += [(t, n), (-t, n)]
    for n in range(-1, -5, -1):                        # an odd multiple of 5 * 10^(-n-1)
        for m in range(1, 40, 2):
            t = float(m * 5 * 10 ** (-n - 1))
            xs += [(t, n), (-t, n)]
    for k in range(-6, 7):
        xs.append((k + 0.5, 0))
    xs += [(2.0 ** 51 + 0.5, 0), (2.0 ** 51 + 1.5, 0), (-(2.0 ** 51) - 0.5, 0), (2.0 ** 52, 0), (2.0 ** 53, 0), (2.0 ** 52 + 1.0, 0)]
    near = []
    for x, n in xs:
        near += [(math.nextafter(x, -INF), n), (math.nextafter(x, INF), n)]
    return xs + near


def round_site_inputs():
    """The three round sites of bed_mesh.py (lines 680, 1404 and 1498): round(p[0], 2) of probe positions on a grid, round(z, 6) of mesh
    heights, round(avg_z, 2) of an average of heights."""
    xs = []
    for a, b, m in ((0.0, 300.0, 5), (10.0, 290.0, 7), (-5.5, 255.25, 9), (30.0, 270.0, 12), (24.5, 275.5, 6)):
        for i in range(m):
            xs.append((a + i * (b - a) / (m - 1), 2))
            xs.append((a + (b - a) * i / (m - 1), 2))
    rng = XorShift(PYNUM_SEED + 3)
    for k in range(-40, 41):
        xs.append((k / 2.0e6, 6))                      # near the six-decimal ties 5e-7, 1.5e-6, ...
        xs.append((k * 1e-4 + 5e-7, 6))
    for _ in range(300):
        z = [(rng.u() - 0.5) * 0.4 for _ in range(3)]
        xs += [(z[0], 6), ((z[0] + z[1] + z[2]) / 3, 2), (sum(z) / len(z), 2)]
    return xs


def round_edge_inputs():
    xs = [(2.675, 2), (1.005, 2), (2.5e-05, 5), (123456.789, -2), (1e-323, 323), (5e307, -308), (4e307, -308), (1e308, -309), (1.5e308, -308)]
    values = [0.0, -0.0, 1.0, -1.0, 0.5, -0.5, 1.5, 2.5, 0.1, 0.3, 2.675, 1.005, 123456.789, 1e-5, 1e-300, 1e300, SUBMIN, -SUBMIN, 3 * SUBMIN,
              1e-323, 2.0 ** -1022, DBLMAX, -DBLMAX, 1.5e308, 5e307, 4e307, 2.5e307, 1e22, 1e23, 9.5, 99.5, 999.5, INF, -INF, NAN]
    ndigits = [0, 1, 2, 3, 6, 15, 17, 22, 100, 307, 322, 323, 324, 325, 1000, -1, -2, -3, -10, -22, -307, -308, -309, -310, -400, -1000]
    for x in values:
        for n in ndigits:
            xs.append((x, n))
    return xs


def round_random_inputs():
    """3,000 xorshift64* draws, seed 20261202: x = u * 1000 and n = next() % 7 (n = 0..6)."""
    rng = XorShift(PYNUM_SEED)
    out = []
    for _ in range(3000):
        x = rng.u() * 1000.0
        n = rng.next() % 7
        out.append((x, n))
    return out


def file_round():
    ins, seen = [], set()
    for t in round_tie_inputs() + round_site_inputs() + round_edge_inputs() + round_random_inputs():
        key = ("nan" if t[0] != t[0] else f2b(t[0]), t[1])
        if key not in seen:
            seen.add(key)
            ins.append(t)
    return "".join(evaluate("py_round", round, t) for t in ins)


def section_sum():
    return {"num/py_sum.jsonl": file_sum().encode()}


def section_round():
    return {"num/py_round.jsonl": file_round().encode()}


# ---- section vlq (task P1.8): Klipper's own msgproto.py PT_*.encode / PT_*.parse on invented values -----------------------------------

MSGPROTO_SHA256 = "6175fb2bb0063902a6ff32b65c458a33f15b6599ba6f7ce86ed25fc24bee5ed0"
VLQ_PTS = ("U32", "I32", "U16", "I16", "Byte")
VLQ_CLASS = {"U32": "PT_uint32", "I32": "PT_int32", "U16": "PT_uint16", "I16": "PT_int16", "Byte": "PT_byte"}
VLQ_PINNED = {"pt": "Byte", "bytes": "7f", "out": 4294967295}      # %c of invert_step in P1.9's dict_decode_masks_and_formats
I64_MIN, I64_MAX = -(1 << 63), (1 << 63) - 1


def load_msgproto():
    """Klipper's msgproto.py at ${KC_KLIPPER:-/shared/home/hpc/ratos-esp/s2u/klipper/klippy}, loaded only when its bytes have the pinned sha256."""
    import importlib.util
    tree = os.environ.get("KC_KLIPPER") or "/shared/home/hpc/ratos-esp/s2u/klipper/klippy"
    path = os.path.join(tree, "msgproto.py")
    try:
        data = open(path, "rb").read()
    except OSError as e:
        sys.stderr.write(f"gen_vectors: cannot read {path}: {e}\n")
        sys.exit(3)
    if sha256(data) != MSGPROTO_SHA256:
        sys.stderr.write(f"gen_vectors: {path} has sha256 {sha256(data)}, not the pinned {MSGPROTO_SHA256}\n")
        sys.exit(3)
    spec = importlib.util.spec_from_file_location("kc_klipper_msgproto", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def vlq_encode_values():
    """Invented integers: the five range tests of PT_uint32.encode with their neighbours, every power of two and its neighbours up to the int64
    limits, the clock-sized values above 2^32 (SPEC 5.4.4), and a few round numbers."""
    bounds = [0x60, -0x20 - 1, -0x20, 0x3000, -0x1000 - 1, -0x1000, 0x180000, -0x80000 - 1, -0x80000, 0xc000000, -0x4000000 - 1, -0x4000000]
    vs = [0, 1, -1, 2, -2, 95, 96, -32, -33, 12287, 12288, 1572863, 1572864, 201326591, 201326592, 4294967295, 2832712703, 7127679999,
          7085679999, 34359738368, 168000000, 60, 1000, I64_MIN, I64_MAX, I64_MIN + 1, I64_MAX - 1]
    for b in bounds:
        vs += [b - 1, b, b + 1]
    for k in range(1, 64):
        for s in (1, -1):
            vs += [s * (1 << k) - 1, s * (1 << k), s * (1 << k) + 1]
    return [v for v in dict.fromkeys(vs) if I64_MIN <= v <= I64_MAX]


def vlq_random_values(rng, n):
    out = []
    for _ in range(n):
        nbits = 1 + rng.next() % 63
        v = rng.next() >> (64 - nbits)
        out.append(-v if rng.next() & 1 else v)
    return out


def vline_pt(pt, key, value, bytes_hex, out=None):
    d = {"pt": pt}
    if key is not None:
        d[key] = value
    d["bytes"] = bytes_hex
    if out is not None:
        d["out"] = out
    return json.dumps(d, separators=(",", ":")) + "\n"


def file_vlq_encode(mp):
    enc = {pt: getattr(mp, VLQ_CLASS[pt])() for pt in VLQ_PTS}
    lines = []

    def emit(pt, v):
        out = []
        enc[pt].encode(out, v)
        lines.append(json.dumps({"pt": pt, "v": v, "bytes": bytes(out).hex()}, separators=(",", ":")) + "\n")

    for v in vlq_encode_values():                      # every edge value under every integer PT (the subclasses inherit encode)
        for pt in VLQ_PTS:
            emit(pt, v)
    rng = XorShift(PYNUM_SEED)
    for i, v in enumerate(vlq_random_values(rng, 1500)):
        emit(VLQ_PTS[i % 5], v)
    return "".join(lines)


def file_vlq_decode(mp):
    par = {pt: getattr(mp, VLQ_CLASS[pt])() for pt in VLQ_PTS}
    lines, seen = [], set()

    def emit(pt, data):
        key = (pt, bytes(data))
        if key in seen:
            return
        v, pos = par[pt].parse(bytes(data), 0)
        assert pos <= len(data)
        if par[pt].signed and not (I64_MIN <= v <= I64_MAX):
            return                                      # CPython's int outgrows int64; the C++ port wraps there (header comment)
        seen.add(key)
        lines.append(json.dumps({"pt": pt, "bytes": bytes(data).hex(), "out": v}, separators=(",", ":")) + "\n")

    canon = {}
    for v in vlq_encode_values():
        out = []
        par["U32"].encode(out, v)
        canon[v] = bytes(out)
    for v, b in canon.items():                          # canonical encodings (negative ones included) under every PT, signed and masked
        for pt in VLQ_PTS:
            emit(pt, b)
    emit("I32", bytes.fromhex("9ac6df877f"))             # the Klipper values the unit tests name
    emit("U32", bytes.fromhex("9ac6df877f"))
    emit(VLQ_PINNED["pt"], bytes.fromhex(VLQ_PINNED["bytes"]))
    rng = XorShift(PYNUM_SEED + 1)
    vals = list(canon)
    for i in range(1200):                               # non-minimal encodings: redundant 0x80 groups in front, and a continuation chain of 0xff
        b = canon[vals[rng.next() % len(vals)]]
        pre = rng.next() % 4
        kind = rng.next() % 3
        if kind == 0:
            b = b"\x80" * pre + b                        # zero padding groups
        elif kind == 1:
            b = b"\xff" * pre + b                        # the 0x7f groups in front: negative values with padding
        else:
            b = b + bytes([rng.next() & 0xff])           # trailing bytes after a complete quantity are not read
        emit(VLQ_PTS[i % 5], b)
    for i in range(1200):                               # random complete quantities of 1 to 9 bytes (more for the unsigned PTs, which mask)
        pt = VLQ_PTS[i % 5]
        n = 1 + rng.next() % (12 if pt in ("U32", "U16", "Byte") else 9)
        b = bytes((rng.next() & 0x7f) | 0x80 for _ in range(n - 1)) + bytes([rng.next() & 0x7f])
        emit(pt, b)
    for b in range(128):                                # every single-byte quantity under every PT: the sign-extension test (c & 0x60) == 0x60
        for pt in VLQ_PTS:
            emit(pt, bytes([b]))
    return "".join(lines)


def section_vlq():
    mp = load_msgproto()
    enc, dec = file_vlq_encode(mp), file_vlq_decode(mp)
    pinned = json.dumps(VLQ_PINNED, separators=(",", ":")) + "\n"
    # the pinned decode line must be there: it is the %c value that P1.9's dict_decode_masks_and_formats prints for invert_step
    if pinned not in dec:
        sys.stderr.write(f"gen_vectors: the pinned line {pinned.strip()} is missing from vlq/decode.jsonl\n")
        sys.exit(3)
    return {"vlq/encode.jsonl": enc.encode(), "vlq/decode.jsonl": dec.encode()}


# ---- section cmd (task P1.10): Klipper's own MessageParser.create_command on invented commands -----------------------------------------

CMD_DICT = ROOT / "host" / "test" / "kc" / "golden" / "skr2_dict.h"
CMD_RANDOM = 380          # random valid-looking commands drawn after the one per message name
CMD_PT_NAME = {"PT_uint32": "U32", "PT_int32": "I32", "PT_uint16": "U16", "PT_int16": "I16", "PT_byte": "Byte"}
CMD_EDGE_INTS = [0, 1, 2, 127, 128, 255, 256, 65535, 65536, 2**31 - 1, 2**31, 2**32 - 1, 2**32, 2**35, 7127679999, 168000000, 2**62, I64_MAX]


def load_skr2_dictionary_json():
    """The dictionary JSON text inside host/test/kc/golden/skr2_dict.h: the raw string between R"KCD( and )KCD"."""
    text = CMD_DICT.read_text()
    a = text.index('R"KCD(') + len('R"KCD(')
    b = text.index(')KCD"', a)
    return text[a:b].encode()


def cmd_int_text(rng, v):
    """A notation that int(text, 0) reads as v: decimal (plain or with underscores), hex in either case, octal, binary, an optional '+'."""
    m = abs(v)
    k = rng.next() % 10
    if k < 4:
        body = str(m)
    elif k == 4:
        body = f"{m:_}"
    elif k in (5, 6):
        body = "0x" + format(m, "x")
    elif k == 7:
        body = "0X" + format(m, "X")
    elif k == 8:
        body = "0o" + format(m, "o")
    else:
        body = "0b" + format(m, "b")
    if v < 0:
        return "-" + body
    return ("+" if rng.next() % 12 == 0 else "") + body


def cmd_int_value(rng, tname):
    """An integer for a parameter of integer type tname: no range check in Klipper, so clocks above 2^32 and negative values are in."""
    k = rng.next() % 12
    if k == 0:
        v = CMD_EDGE_INTS[rng.next() % len(CMD_EDGE_INTS)]
    elif k <= 2 and tname in ("U32", "I32"):
        v = rng.next() >> (64 - (33 + rng.next() % 30))            # a clock of 33 to 62 bits
    elif k == 3:
        v = rng.next() % 16
    else:
        width = {"Byte": 8, "U16": 16, "I16": 15, "U32": 32, "I32": 31}[tname]
        v = rng.next() >> (64 - (1 + rng.next() % width))
    if (tname in ("I32", "I16") and rng.next() & 1) or rng.next() % 15 == 0:
        v = -v
    return v


def cmd_buffer_text(rng):
    """The hex text of a buffer argument: empty, even or odd digit counts, upper case, 0x prefix, a minus sign, underscores between bytes."""
    k = rng.next() % 12
    if k == 0:
        return ""
    n = 1 + rng.next() % (6 if k < 8 else 40)
    if k == 11:
        n = 100 + rng.next() % 56
    digits = "".join("0123456789abcdef"[rng.next() & 15] for _ in range(2 * n))
    form = rng.next() % 8
    if form == 0:
        digits = digits.upper()
    elif form == 1:
        digits = digits[1:]
    elif form == 2:
        digits = "0x" + digits
    elif form == 3:
        digits = "-" + digits
    elif form == 4:
        digits = "_".join(digits[i:i + 2] for i in range(0, len(digits), 2))
    return digits


def cmd_random_command(mp, p, rng, name):
    m = p.messages_by_name[name]
    args = []
    for pname, t in m.param_names:
        if isinstance(t, mp.Enumeration):
            keys = sorted(k for k in t.enums if not any(c.isspace() for c in k))   # a key with a space cannot be written in a text command
            val = keys[rng.next() % len(keys)] if keys else "x"
        elif t.is_dynamic_string:
            val = cmd_buffer_text(rng)
        else:
            val = cmd_int_text(rng, cmd_int_value(rng, CMD_PT_NAME[type(t).__name__]))
        args.append(f"{pname}={val}")
    for i in range(len(args) - 1, 0, -1):                               # Fisher-Yates: the order of arguments is free
        j = rng.next() % (i + 1)
        args[i], args[j] = args[j], args[i]
    if args and rng.next() % 10 == 0:                                   # an earlier value of the same name, replaced by the later one
        k = rng.next() % len(args)
        pname = args[k].split("=", 1)[0]
        args.insert(0, f"{pname}=zz")
    sep = (" ", " ", " ", "  ", "\t", " \t ")[rng.next() % 6]
    text = name + sep + sep.join(args) if args else name
    if rng.next() % 12 == 0:
        text = " " + text + " \n"
    return text


def file_cmd(mp):
    p = mp.MessageParser()
    p.process_identify(load_skr2_dictionary_json(), decompress=False)
    rng = XorShift(PYNUM_SEED + 2)
    lines, seen, first_token_with_bytes = [], set(), set()

    def emit(cmd):
        if cmd in seen:
            return
        seen.add(cmd)
        try:
            cmdlist = p.create_command(cmd)
            if any(b > 255 for b in cmdlist):                           # a buffer over 255 bytes: Klipper returns a list holding its length (above 255), not bytes
                return
            data = bytes(cmdlist)
            rec = {"cmd": cmd, "bytes": data.hex()}
            parts = cmd.split()
            if parts:
                first_token_with_bytes.add(parts[0])
        except mp.error as e:
            rec = {"cmd": cmd, "err": str(e)}
        lines.append(json.dumps(rec, separators=(",", ":")) + "\n")

    # the cases the unit tests name, and the empty texts
    for c in ["allocate_oids count=29", "allocate_oids count=0", "allocate_oids count=0x1d", "finalize_config crc=3912464276",
              "finalize_config crc=942140474", "trsync_set_timeout oid=7 clock=7127679999", "queue_step oid=3 interval=12345 count=4 add=0",
              "config_stepper oid=1 step_pin=PB5 dir_pin=PB4 invert_step=-1 step_pulse_ticks=0",
              "trsync_start oid=7 report_clock=7085679999 report_ticks=12600000 expire_reason=4", "", "   ", " \t \n"]:
        emit(c)
    # the pinned integer notations (int(value, 0)) and the rest of the grammar, on a one-argument command
    for lit in ["010", "0_1", "5_0", "+5", "0x", "0b11", "0o17", "29", "0B11", "0O17", "0X1F", "0x_1f", "0x1_f", "0b_1", "-1", "-0x1f", "00", "0_0",
                "-0", "0", "-010", "0b", "0o", "0b2", "0o8", "0x1g", "1_", "_1", "1__0", "0x1_", "0x__1", "0x_", "5.0", "1e3", "abc", "", "+", "-",
                "++5", "+-5", "0_x1", "1_000", "1_0_0", "0b1_0", "0o7_7", "0xA_b", "9223372036854775807", "-9223372036854775808",
                "0x7fffffffffffffff", "-0x8000000000000000", "4294967295", "4294967296", "-4294967296", "000000", "-0_0", "0x00", "0X0",
                "1 0", "1\x1c2"]:
        emit("allocate_oids count=" + lit)
    # buffers: int(value, 16) written as len(value)//2 bytes
    head = "config_spi_shutdown oid=2 spi_oid=1 shutdown_msg="
    for b in ["abc", "", "0x1f", "0a0b", "0X1F", "-1f", "-0001", "1", "0a_0b", "zz", "0x", "1_", "_ab", "0x_ab", "+ab", "-", "0x0", "00", "000",
              "ABCDEF", "dead_beef", "00112233445566778899aabbccddeeff0102030405", "f" * 510, "f" * 511, "f" * 512, "f" * 509, "0" * 600,
              "-" + "f" * 20, "-" + "0" * 20, "1" + "0" * 40]:
        emit(head + b)
    emit("debug_ping data=0a0b")
    emit("identify_response offset=0 data=0a0b")
    emit("identify offset=0 count=40")
    # errors of every kind
    for c in ["nosuch oid=1", "NOSUCH", "#output x", "queue_step oid=abc", "queue_step foo=1", "queue_step oid", "queue_step =1", "queue_step oid=1",
              "queue_step", "queue_step oid=1 interval=2 count=3 add=4 extra=5", "queue_step oid=1 oid=2 interval=2 count=3 add=4",
              "queue_step oid=zz oid=2 interval=2 count=3 add=4", "queue_step oid=2 oid=zz interval=2 count=3 add=4",
              "queue_step oid==1 interval=2 count=3 add=4", "queue_step oid= 1 interval=2 count=3 add=4",
              "queue_step oid=1 interval=2 count=3 add=4 ", "  queue_step\toid=1\x1cinterval=2\x1fcount=3 add=4\n",
              "config_stepper oid=1 step_pin=PZ9 dir_pin=PB4 invert_step=0 step_pulse_ticks=0",
              "config_stepper oid=1 step_pin=PB5 dir_pin=PZ9 invert_step=0 step_pulse_ticks=0",
              "config_stepper oid=1 step_pin=pb5 dir_pin=PB4 invert_step=0 step_pulse_ticks=0",
              "config_stepper oid=1 step_pin=5 dir_pin=PB4 invert_step=0 step_pulse_ticks=0",
              "config_stepper oid=1 step_pin= dir_pin=PB4 invert_step=0 step_pulse_ticks=0",
              "config_stepper oid=1 step_pin=PZ9 dir_pin=PB4 invert_step=x step_pulse_ticks=0",
              "config_stepper oid=1 step_pin=PI15 dir_pin=PA0 invert_step=1 step_pulse_ticks=2",
              "config_stepper oid=1 step_pin=ADC_TEMPERATURE dir_pin=PE7 invert_step=1 step_pulse_ticks=2",
              "shutdown clock=1 static_string_id=Invalid command", "shutdown clock=1 static_string_id=Invalid", "shutdown clock=1 static_string_id=",
              "allocate_oids count=1 count=29", "allocate_oids count=zz count=29", "allocate_oids count=29 count=zz", "allocate_oids foo=1",
              "allocate_oids count", "allocate_oids count=29 foo", "allocate_oids oid=1", "allocate_oids   ", "allocate_oids\x1ccount=29",
              "allocate_oids count=\x1c29"]:
        emit(c)
    # one random valid-looking line per message (commands and responses), then random draws
    names = sorted(p.messages_by_name)
    for name in names:
        emit(cmd_random_command(mp, p, rng, name))
    for _ in range(CMD_RANDOM):
        emit(cmd_random_command(mp, p, rng, names[rng.next() % len(names)]))
    return "".join(lines), first_token_with_bytes


def section_cmd():
    mp = load_msgproto()
    text, encoded = file_cmd(mp)
    commands = json.loads(load_skr2_dictionary_json())["commands"]
    missing = sorted(k.split()[0] for k in commands if k.split()[0] not in encoded)
    if missing or text.count("\n") < 400:
        sys.stderr.write(f"gen_vectors: cmd section: {text.count(chr(10))} lines, commands without an encoded line: {missing}\n")
        sys.exit(3)
    return {"vlq/cmd_encode.jsonl": text.encode()}


SECTIONS = {"libm": section_libm, "pynum": section_pynum, "sum": section_sum, "round": section_round, "vlq": section_vlq, "cmd": section_cmd}
MANIFESTS = {"vlq": VEC_DIR / "vlq.sha256", "cmd": VEC_DIR / "vlq.sha256"}   # vlq and cmd share one manifest; the others use MANIFEST


def sha256(b):
    return hashlib.sha256(b).hexdigest()


def read_manifest(path):
    """Return (header lines, {key: sha})."""
    head, ent = [], {}
    if path.exists():
        for line in path.read_text().splitlines():
            if line.startswith("#"):
                head.append(line)
            elif line.strip():
                h, _, k = line.partition("  ")
                ent[k] = h
    return head, ent


def write_manifest(path, head, ent):
    head = [h for h in head if h != MANIFEST_FIRST]
    text = "\n".join([MANIFEST_FIRST] + head + [f"{ent[k]}  {k}" for k in sorted(ent, key=lambda s: s.encode())]) + "\n"
    path.write_text(text)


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
    manifest = MANIFESTS.get(a.section, MANIFEST)
    files = SECTIONS[a.section]()
    nlines = {k: v.count(b"\n") for k, v in files.items()}
    if a.update:
        head, ent = read_manifest(manifest)
        for k, v in files.items():
            (VEC_DIR / k).parent.mkdir(parents=True, exist_ok=True)
            (VEC_DIR / k).write_bytes(v)
            ent[k] = sha256(v)
        write_manifest(manifest, head, ent)
        print(f"updated: {a.section} {len(files)} files, {sum(nlines.values())} lines")
        return 0
    if a.check:
        _, ent = read_manifest(manifest)
        bad = []
        for k, v in files.items():
            p = VEC_DIR / k
            if not p.exists():
                bad.append(f"{k}: missing")
            elif p.read_bytes() != v:
                bad.append(f"{k}: differs from the regenerated file")
            if ent.get(k) != sha256(v):
                bad.append(f"{k}: manifest line missing or not the sha256 of the regenerated file")
        if not manifest.exists() or manifest.read_text().splitlines()[:1] != [MANIFEST_FIRST]:
            bad.append(f"{manifest.name}: first line is not '{MANIFEST_FIRST}'")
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
