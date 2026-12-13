#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""CPython side of the numerics streams (contract 4.7, V2 and V3). Never run on the laptop: through jogelab-py.sh, or kc_noble.sh for the
modes that need glibc 2.39 or kc_libm_ref.

    gen_streams.py pow2cpy|sum|round|degrees|radians --dist D0..D3 --seed S --n N [--block B=1000000] [--variant none|fma]
    gen_streams.py batch --in FILE --out FILE
    gen_streams.py hash-stdin [--block B=1000000]
    gen_streams.py recorded --in <jsonl>
    gen_streams.py hexfloat --seed S --n N --out FILE

The first form prints the V2 block lines "<block-index>\\t<count>\\t<sha256>" of the stream of kc_num_stream (host/test/kc/p1/numstream.h states
the generator and the rules; the rules are written out again in contract 4.7): the SHA-256 of the 8-byte little-endian bit patterns of B
consecutive results. Every NaN result is hashed as 0x7ff8000000000000; pow2cpy hashes eight 0xff bytes where CPython's x**2 raises
OverflowError. pow2cpy is x**2 under the CPython of the machine, so it equals the stream of kc_num_stream --fn pow2 --variant fma only on glibc
2.39 with the FMA variant of pow (the noble sandbox of kc_noble.sh); gen_streams.py pow2cpy confirms in noble that CPython's x**2 is exactly
kc_libm_ref's pow(x, 2.0). sum is sum() of a list of 2 + next()%3 terms, round is round(x, next()%6); both need CPython 3.12.3 (Neumaier sum).
degrees and radians (plan 3, num NU.4) are math.degrees(x) and math.radians(x) of one draw x per input (CPython's x * (180.0 / pi) and
x * (pi / 180.0)). --variant is accepted for the callers that spell it (none for sum, round, degrees and radians, fma or none for pow2cpy) and
changes nothing.

batch reads task lines "<fn> <dist> <seed> <n> <block>" (fn sum, round, degrees or radians; blank lines are skipped, an empty file gives an empty
output) and writes, for each, the block lines of the first form prefixed "stream <fn> none <dist> <seed> ", the line format of the gate stage 4
(G1), where every line is unique because it carries the dist, the seed and the block index. jogelab-shard.sh runs it as one shard per few task
lines.

hash-stdin reads raw 8-byte little-endian results on stdin (kc_libm_ref stream through run_ref.sh) and prints the same block lines.

recorded prints one line per V3 line of the file: the 16 lowercase hex digits of the result's bit pattern (NaN as 7ff8000000000000, an
OverflowError of pow2 or pow3 as ffffffffffffffff), CPython for pow2 pow3 sum round, kc_libm_ref (fma variant, through run_ref.sh vec) for log exp
mathpow (math.pow(x, 1/3)), whose raw libm value is printed also where CPython would raise. Run it in noble: it needs KC_WORK. --variant sse2
runs the libm kinds through the sse2 variant of kc_libm_ref (the same binary under GLIBC_TUNABLES) and rejects every other kind, because
CPython's own pow, sum and round cannot be switched to another libm variant; the default is fma (contract 4.7 V3 checks log, exp and mathpow in
both variants). Plan 3 (num, NU.3) adds the kinds int, sqrt, degrees and radians, whose x is a hex-float string or a JSON integer (variants.py
_enc): int prints the two's-complement int64 of int(x), and a result outside int64, a NaN or an infinity exits 3; sqrt prints math.sqrt(x) and,
where it raises ValueError, the canonical NaN; degrees and radians print math.degrees(x) and math.radians(x). Plan 3 (num, NU.7) adds tan and
acos (x as for int): kc_libm_ref's tan(x) and acos(x) through run_ref.sh vec, the path of log and exp (the raw libm value also where CPython
raises), and --variant sse2 takes them too (the five libm kinds log, exp, mathpow, tan, acos).

hexfloat writes the SHA-256 (64 lowercase hex digits and a newline) of the text "<x.hex()>\\n" of N consecutive D3 draws (xorshift64* from SEED, the
distribution of kc_num_stream: the bits of the next output, skipped when nan or inf) to FILE, creating its directory. It is the CPython side of the
unit test chanm_hexfloat_matches_cpython (golden/num/hexfloat-1.sha is seed 1, n 100000), which hashes the same lines made by hexfloat() of chan_m.h.

Exit 0; 2 usage; 3 a wrong Python version, an unevaluable input or a failed reference run.
"""
import argparse
import hashlib
import json
import math
import os
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
RUN_REF = HERE / "run_ref.sh"
M64 = (1 << 64) - 1
NAN_BYTES = struct.pack("<Q", 0x7FF8000000000000)
FF_BYTES = b"\xff" * 8
pack_d = struct.Struct("<d").pack
pack_q = struct.Struct("<Q").pack
unpack_d_from_q = struct.Struct("<d").unpack
BATCH_FNS = ("sum", "round", "degrees", "radians")   # the variant-none streams: batch tasks and G1 stage 4's CPython shards


class XorShift:
    """xorshift64* of contract 4.7."""

    __slots__ = ("s",)

    def __init__(self, seed):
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


def draw(rng, dist):
    """D0: u; D1: u * 1000; D2: u * 2^(k-20), k = next() % 41; D3: the bits of the next output, skipped when nan or inf."""
    if dist == 0:
        return rng.u()
    if dist == 1:
        return rng.u() * 1000.0
    if dist == 2:
        u = rng.u()
        k = rng.next() % 41
        return u * 2.0 ** (k - 20)
    while True:
        x = unpack_d_from_q(pack_q(rng.next()))[0]
        if x == x and abs(x) != math.inf:
            return x


def result_bytes(r):
    """Eight bytes of a result: every NaN is the same."""
    return NAN_BYTES if r != r else pack_d(r)


class BlockHasher:
    def __init__(self, block, out=None, prefix=""):
        self.out = out if out is not None else sys.stdout
        self.prefix = prefix
        self.block = block
        self.h = hashlib.sha256()
        self.count = 0
        self.index = 0
        self.pending = []
        self.lines = []

    def add(self, b8):
        self.pending.append(b8)
        self.count += 1
        if self.count == self.block:
            self.end_block()
        elif len(self.pending) >= 4096:
            self.h.update(b"".join(self.pending))
            self.pending = []

    def end_block(self):
        if self.count == 0:
            return
        self.h.update(b"".join(self.pending))
        print(f"{self.prefix}{self.index}\t{self.count}\t{self.h.hexdigest()}", file=self.out)
        self.index += 1
        self.h = hashlib.sha256()
        self.count = 0
        self.pending = []


def need_python():
    if sys.version_info[:3] != (3, 12, 3):
        sys.stderr.write("gen_streams: CPython 3.12.3 is required, got %d.%d.%d\n" % sys.version_info[:3])
        sys.exit(3)


def pow2_bytes(x):
    try:
        return result_bytes(x ** 2)
    except OverflowError:
        return FF_BYTES


def stream_item(mode, rng, dist):
    if mode == "pow2cpy":
        return pow2_bytes(draw(rng, dist))
    if mode == "sum":
        n = 2 + rng.next() % 3
        terms = [draw(rng, dist) for _ in range(n)]
        if rng.next() & 3 == 0:
            terms[-1] = -terms[0]
        return result_bytes(float(sum(terms)))
    if mode == "degrees":
        return result_bytes(math.degrees(draw(rng, dist)))
    if mode == "radians":
        return result_bytes(math.radians(draw(rng, dist)))
    x = draw(rng, dist)                       # round
    nd = rng.next() % 6
    return result_bytes(round(x, nd))


def cmd_stream(a):
    need_python()
    if a.seed == 0:
        sys.stderr.write("gen_streams: --seed must be nonzero\n")
        return 2
    if a.block < 1 or a.n < 0:
        sys.stderr.write("gen_streams: --block must be positive and --n not negative\n")
        return 2
    allowed = {"pow2cpy": ("none", "fma"), "sum": ("none",), "round": ("none",), "degrees": ("none",), "radians": ("none",)}[a.mode]
    if a.variant is not None and a.variant not in allowed:
        sys.stderr.write(f"gen_streams: --variant {a.variant} is not allowed for {a.mode}\n")
        return 2
    emit_stream(a.mode, int(a.dist[1]), a.seed, a.n, a.block, sys.stdout, "")
    return 0


def emit_stream(mode, dist, seed, n, block, out, prefix):
    """The block lines of one stream (seed nonzero, block positive, n not negative: the callers check), each preceded by `prefix`."""
    rng = XorShift(seed)
    bh = BlockHasher(block, out, prefix)
    for _ in range(n):
        bh.add(stream_item(mode, rng, dist))
    bh.end_block()


def cmd_batch(a):
    """One line per task "<fn> <dist> <seed> <n> <block>" (fn sum, round, degrees or radians); the output of every task is prefixed
    `stream <fn> none <dist> <seed> `."""
    need_python()
    tasks = []
    for lineno, text in enumerate(Path(a.inp).read_text().splitlines(), 1):
        if not text.strip():
            continue
        w = text.split()
        try:
            if len(w) != 5 or w[0] not in BATCH_FNS or w[1] not in ("D0", "D1", "D2", "D3"):
                raise ValueError("want '<sum|round|degrees|radians> <D0..D3> <seed> <n> <block>'")
            seed, n, block = int(w[2]), int(w[3]), int(w[4])
            if seed < 1 or n < 0 or block < 1:
                raise ValueError("seed and block must be positive and n not negative")
        except ValueError as e:
            sys.stderr.write(f"gen_streams: batch line {lineno}: {e}: {text!r}\n")
            return 2
        tasks.append((w[0], w[1], seed, n, block))
    out = Path(a.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    with open(out, "w") as f:
        for fn, dist, seed, n, block in tasks:
            emit_stream(fn, int(dist[1]), seed, n, block, f, f"stream {fn} none {dist} {seed} ")
    return 0


def cmd_hash_stdin(a):
    if a.block < 1:
        sys.stderr.write("gen_streams: --block must be positive\n")
        return 2
    inp = sys.stdin.buffer
    size = a.block * 8
    index = 0
    while True:                              # whole blocks are streamed into the hasher: no per-result work in Python
        h = hashlib.sha256()
        got = 0
        while got < size:
            chunk = inp.read(min(1 << 20, size - got))
            if not chunk:
                break
            h.update(chunk)
            got += len(chunk)
        if got == 0:
            return 0
        if got % 8:
            sys.stderr.write(f"gen_streams: stdin holds {got % 8} bytes beyond a multiple of 8\n")
            return 3
        print(f"{index}\t{got // 8}\t{h.hexdigest()}")
        index += 1
        if got < size:
            return 0


def run_ref(fn, lines, variant="fma"):
    """kc_libm_ref results (bit patterns as ints) for hex-float input lines, variant (fma or sse2)."""
    p = subprocess.run(["sh", str(RUN_REF), "vec", "--fn", fn, "--variant", variant], input="".join(l + "\n" for l in lines),
                       capture_output=True, text=True, check=False)
    if p.returncode != 0:
        sys.stderr.write(p.stderr)
        sys.stderr.write(f"gen_streams: run_ref.sh vec --fn {fn} exited {p.returncode}\n")
        sys.exit(3)
    out = p.stdout.split()
    if len(out) != len(lines):
        sys.stderr.write(f"gen_streams: run_ref.sh returned {len(out)} results for {len(lines)} inputs ({fn})\n")
        sys.exit(3)
    return [int(w, 16) for w in out]


def canon16(bits):
    """16 hex digits of a result given as a 64-bit pattern, NaN canonical."""
    if (bits >> 52) & 0x7FF == 0x7FF and bits & ((1 << 52) - 1):
        bits = 0x7FF8000000000000
    return "%016x" % bits


def rec_x(x):
    """The x of an int, sqrt, degrees or radians record (variants.py _enc): a hex-float string as a float, a JSON integer as it is."""
    if isinstance(x, str):
        return float.fromhex(x)
    if isinstance(x, int) and not isinstance(x, bool):
        return x
    raise TypeError("x must be a hex-float string or a JSON integer")


def cmd_recorded(a):
    need_python()
    if "KC_WORK" not in os.environ:
        sys.stderr.write("gen_streams: KC_WORK is not set (run recorded through kc_noble.sh)\n")
        return 3
    third = 1 / 3
    out = []                       # one 16-digit string per line, or None while it waits for kc_libm_ref
    ref_in = {"log": [], "exp": [], "pow": [], "tan": [], "acos": []}
    ref_at = {"log": [], "exp": [], "pow": [], "tan": [], "acos": []}
    for lineno, text in enumerate(Path(a.inp).read_text().splitlines(), 1):
        if not text.strip() or text.lstrip().startswith("#"):
            continue
        try:
            j = json.loads(text)
            fn = j["fn"]
            if a.variant != "fma" and fn not in ("log", "exp", "mathpow", "tan", "acos"):
                raise ValueError(f"--variant {a.variant} takes only log, exp, mathpow, tan and acos lines, not {fn!r}")
            if fn in ("pow2", "pow3"):
                x = float.fromhex(j["x"])
                try:
                    r = x ** (2 if fn == "pow2" else 3)
                    out.append(canon16(struct.unpack("<Q", pack_d(r))[0]))
                except OverflowError:
                    out.append("ffffffffffffffff")
            elif fn == "sum":
                r = float(sum(float.fromhex(e) for e in j["xs"]))
                out.append(canon16(struct.unpack("<Q", pack_d(r))[0]))
            elif fn == "round":
                r = round(float.fromhex(j["x"]), j["n"])
                out.append(canon16(struct.unpack("<Q", pack_d(r))[0]))
            elif fn in ("log", "exp"):
                ref_in[fn].append(j["x"])
                ref_at[fn].append(len(out))
                out.append(None)
            elif fn == "mathpow":
                ref_in["pow"].append(j["x"] + " " + third.hex())
                ref_at["pow"].append(len(out))
                out.append(None)
            elif fn in ("tan", "acos"):                          # x as for int (variants.py _enc), given to kc_libm_ref as a hex float
                ref_in[fn].append(float(rec_x(j["x"])).hex())
                ref_at[fn].append(len(out))
                out.append(None)
            elif fn == "int":
                v = int(rec_x(j["x"]))
                if not -(1 << 63) <= v < (1 << 63):
                    raise ValueError("int: result outside int64")
                out.append("%016x" % (v & M64))
            elif fn == "sqrt":
                try:
                    r = math.sqrt(rec_x(j["x"]))
                except ValueError:
                    r = math.nan
                out.append(canon16(struct.unpack("<Q", pack_d(r))[0]))
            elif fn in ("degrees", "radians"):
                r = (math.degrees if fn == "degrees" else math.radians)(rec_x(j["x"]))
                out.append(canon16(struct.unpack("<Q", pack_d(r))[0]))
            else:
                raise ValueError("unknown kind " + repr(fn))
        except (KeyError, ValueError, TypeError, OverflowError, json.JSONDecodeError) as e:
            sys.stderr.write(f"gen_streams: recorded line {lineno}: {type(e).__name__}: {e}\n")
            return 3
    for fn in ("log", "exp", "pow", "tan", "acos"):
        if ref_in[fn]:
            for pos, bits in zip(ref_at[fn], run_ref(fn, ref_in[fn], a.variant)):
                out[pos] = canon16(bits)
    for s in out:
        print(s)
    return 0


def cmd_hexfloat(a):
    need_python()
    if a.seed == 0:
        sys.stderr.write("gen_streams: --seed must be nonzero\n")
        return 2
    if a.n < 0:
        sys.stderr.write("gen_streams: --n must not be negative\n")
        return 2
    rng = XorShift(a.seed)
    h = hashlib.sha256()
    pending = []
    for _ in range(a.n):
        pending.append(draw(rng, 3).hex() + "\n")
        if len(pending) >= 4096:
            h.update("".join(pending).encode("ascii"))
            pending = []
    h.update("".join(pending).encode("ascii"))
    out = Path(a.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(h.hexdigest() + "\n")
    return 0


def main():
    ap = argparse.ArgumentParser(description="CPython side of the numerics streams")
    sub = ap.add_subparsers(dest="mode", required=True)
    for m in ("pow2cpy",) + BATCH_FNS:
        p = sub.add_parser(m)
        p.add_argument("--dist", required=True, choices=["D0", "D1", "D2", "D3"])
        p.add_argument("--seed", required=True, type=int)
        p.add_argument("--n", required=True, type=int)
        p.add_argument("--block", type=int, default=1000000)
        p.add_argument("--variant")
    p = sub.add_parser("batch")
    p.add_argument("--in", dest="inp", required=True)
    p.add_argument("--out", required=True)
    p = sub.add_parser("hash-stdin")
    p.add_argument("--block", type=int, default=1000000)
    p = sub.add_parser("recorded")
    p.add_argument("--in", dest="inp", required=True)
    p.add_argument("--variant", choices=["fma", "sse2"], default="fma")
    p = sub.add_parser("hexfloat")
    p.add_argument("--seed", required=True, type=int)
    p.add_argument("--n", required=True, type=int)
    p.add_argument("--out", required=True)
    a = ap.parse_args()
    if a.mode == "hash-stdin":
        return cmd_hash_stdin(a)
    if a.mode == "batch":
        return cmd_batch(a)
    if a.mode == "hexfloat":
        return cmd_hexfloat(a)
    if a.mode == "recorded":
        return cmd_recorded(a)
    return cmd_stream(a)


if __name__ == "__main__":
    sys.exit(main())
