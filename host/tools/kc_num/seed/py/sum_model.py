import random, math, sys
class F(float): pass
def model(items):
    items = list(items); n = len(items); pos = 0
    i_result = 0
    while pos < n and (type(items[pos]) is int or type(items[pos]) is bool):
        i_result += items[pos]; pos += 1
    result = i_result
    if pos == n: return result
    result = result + items[pos]; pos += 1
    if type(result) is float:
        f = result; c = 0.0
        fell = False
        while pos < n:
            item = items[pos]
            if type(item) is float:
                x = item; t = f + x
                if abs(f) >= abs(x): c += (f - t) + x
                else: c += (x - t) + f
                f = t; pos += 1; continue
            if isinstance(item, int):   # PyLong_Check (int, bool, subclasses); small ints only here
                f += float(int(item)); pos += 1; continue
            fell = True; break
        if c and math.isfinite(c): f += c
        result = f
        if not fell: return result
    for item in items[pos:]:
        result = result + item
    return result
def same(a, b):
    if type(a) is not type(b): return False
    if isinstance(a, float):
        return (math.isnan(a) and math.isnan(b)) or (a == b and math.copysign(1, a) == math.copysign(1, b))
    return a == b
rng = random.Random(7)
def rf():
    k = rng.random()
    if k < 0.55: return rng.uniform(-1, 1) * 10 ** rng.uniform(-8, 12)
    if k < 0.65: return rng.choice([0.0, -0.0, 1e100, -1e100, 1e308, -1e308, 5e-324, 1.0, -1.0, 0.1, 0.2, 0.3])
    if k < 0.70: return rng.choice([float('inf'), float('-inf'), float('nan')])
    if k < 0.85: return rng.randint(-5, 5)
    if k < 0.90: return True
    return F(rng.uniform(-3, 3))
bad = 0; N = 300000
for i in range(N):
    L = [rf() for _ in range(rng.randint(0, 7))]
    a = sum(L); b = model(L)
    if not same(a, b):
        bad += 1
        if bad <= 8: print("MISMATCH", L, repr(a), repr(b))
print("random lists", N, "mismatches", bad)
# the typical Klipper shape: three squares, floats only
bad = 0
for i in range(2000000):
    L = [rng.uniform(-300, 300) ** 2 for _ in range(3)]
    if not same(sum(L), model(L)): bad += 1
print("three-square lists 2e6, mismatches", bad)
print("tail naive after fallthrough:", sum([1e100, 1.0, -1e100, F(0.0), 1e100, 1.0, -1e100]), model([1e100, 1.0, -1e100, F(0.0), 1e100, 1.0, -1e100]))
