import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
import hf
xs, ys = hf.grid()
X, Y = np.meshgrid(xs, ys)
H = hf.height(X, Y)
sdf = hf.sea_sdf(X, Y)
land = sdf < -14
print("land cells", land.sum(), "of", land.size)
for nm in ("sand", "scrub", "wood", "wetland", "built"):
    v = hf.landcover(nm, X, Y)
    print(nm, "mean on land %.3f" % v[land].mean(), "frac>0.5 %.3f" % (v[land] > 0.5).mean())
sandterm = hf.sstep(5.5, 1.6, H - hf.OFFSET) * hf.sstep(-80.0, -5.0, sdf)
print("beach-height sand term mean on land %.3f" % sandterm[land].mean())
print("low term mean", hf.sstep(0.6, -2.0, H - hf.OFFSET)[land].mean())
for lo, hi in ((0, 10), (10, 30), (30, 60), (60, 120), (120, 500)):
    m = land & (H - hf.OFFSET >= lo) & (H - hf.OFFSET < hi)
    if m.sum():
        print("h %d-%d: cells %d scrub %.2f sand %.2f" % (lo, hi, m.sum(), hf.landcover('scrub', X, Y)[m].mean(), hf.landcover('sand', X, Y)[m].mean()))
print("OFFSET", hf.OFFSET)
