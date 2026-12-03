import random, math, sys, platform
print(sys.version.split()[0], platform.libc_ver())
rng = random.Random(2026)
C = 134217729.0  # 2**27 + 1 (Veltkamp)
def err_sq(x, r):
    # exact x*x - r (Dekker), valid when no overflow/underflow
    t = C * x; xh = t - (t - x); xl = x - xh
    return ((xh * xh - r) + 2.0 * xh * xl) + xl * xl
N = 6_000_000
diff = 0; diff_inside = 0; inside = 0; maxfrac = 0.0
frac_when_diff = 1.0
for i in range(N):
    k = i % 4
    if k == 0: x = rng.uniform(0.0, 1000.0)
    elif k == 1: x = rng.uniform(0.0, 1.0)
    elif k == 2: x = 10.0 ** rng.uniform(-6, 4)
    else: x = rng.uniform(0, 300) * rng.uniform(0, 1)
    r = x * x
    e = err_sq(x, r)
    u = math.ulp(r)
    f = abs(e) / u
    if f < 0.45: inside += 1
    if x ** 2 != r:
        diff += 1
        if f < 0.45: diff_inside += 1
        frac_when_diff = min(frac_when_diff, f)
print("N", N, "x**2 != x*x:", diff, " of those with |e| < 0.45 ulp (shortcut would be WRONG):", diff_inside, " min |e|/ulp among differing:", frac_when_diff)
print("fraction of inputs inside the 0.45 ulp shortcut:", inside / N)
