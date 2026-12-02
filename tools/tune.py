"""Texel-style tuning of the linear evaluation.

usage: py -3 tools/tune.py --data data/feat1.bin --init weights/w.txt --out weights/w_new.txt
Binary records: int32 NF header, then [NF floats features][score stm][result stm] per position.
Target = lam * result + (1-lam) * sigmoid(score / K). Prediction = sigmoid(x.w / K).
"""
import argparse
import numpy as np


def load(paths):
    xs, ss, rs = [], [], []
    nf = None
    for p in paths:
        raw = np.fromfile(p, dtype=np.float32, offset=4)
        with open(p, "rb") as fh:
            nf_ = int(np.frombuffer(fh.read(4), dtype=np.int32)[0])
        nf = nf_ if nf is None else nf
        assert nf == nf_
        raw = raw.reshape(-1, nf + 2)
        xs.append(raw[:, :nf])
        ss.append(raw[:, nf])
        rs.append(raw[:, nf + 1])
    return np.concatenate(xs), np.concatenate(ss), np.concatenate(rs), nf


def sig(z):
    return 1.0 / (1.0 + np.exp(-z))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", nargs="+", required=True)
    ap.add_argument("--init", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--lam", type=float, default=0.75)
    ap.add_argument("--epochs", type=int, default=300)
    ap.add_argument("--lr", type=float, default=2.0)
    ap.add_argument("--l2", type=float, default=1e-6)
    ap.add_argument("--freeze", default="0,1,2", help="indices kept fixed (material anchors scale)")
    ap.add_argument("--K", type=float, default=0, help="fixed sigmoid scale (0 = fit)")
    ap.add_argument("--max-n", type=int, default=4000000, help="random subsample cap")
    a = ap.parse_args()

    X, S, R, nf = load(a.data)
    if len(X) > a.max_n:
        sel = np.random.default_rng(7).choice(len(X), a.max_n, replace=False)
        X, S, R = X[sel], S[sel], R[sel]
    w0 = np.array([float(v) for v in open(a.init).read().split()], dtype=np.float64)
    assert len(w0) == nf, (len(w0), nf)
    n = len(X)
    print(f"positions {n}, features {nf}, mean result {R.mean():.3f}")

    # fit K so that sigmoid(eval/K) best matches results with the initial weights
    e0 = (X @ w0.astype(np.float32)).astype(np.float64)
    bestK, bestErr = None, 1e9
    for K in np.linspace(50, 800, 151):
        err = np.mean((sig(e0 / K) - R) ** 2)
        if err < bestErr:
            bestK, bestErr = K, err
    K = a.K if a.K > 0 else bestK
    print(f"K={K:.1f} initial result-mse {bestErr:.5f}")
    T = a.lam * R + (1 - a.lam) * sig(np.clip(S, -3000, 3000) / K)

    perm = np.random.default_rng(1).permutation(n)
    nval = max(1000, n // 10)
    val, tr = perm[:nval], perm[nval:]
    Xt, Tt = X[tr], T[tr]
    Xv, Tv = X[val], T[val]
    frozen = set(int(i) for i in a.freeze.split(",") if i.strip().isdigit())
    mask = np.array([0.0 if i in frozen else 1.0 for i in range(nf)])

    # Adam on full batch, gradients normalized per feature scale
    w = w0.copy()
    m = np.zeros(nf)
    v = np.zeros(nf)
    b1, b2, eps = 0.9, 0.999, 1e-8

    def loss(Xm, Tm, w):
        p = sig(Xm @ w / K)
        return np.mean((p - Tm) ** 2)

    print(f"start train {loss(Xt, Tt, w):.6f} val {loss(Xv, Tv, w):.6f}")
    bs = min(len(tr), 200000)
    rng = np.random.default_rng(2)
    for ep in range(1, a.epochs + 1):
        idx = rng.choice(len(tr), bs, replace=False) if bs < len(tr) else np.arange(len(tr))
        Xb, Tb = Xt[idx], Tt[idx]
        p = sig(Xb @ w / K)
        g = (2.0 / len(idx)) * (Xb.T @ ((p - Tb) * p * (1 - p))) / K
        g += a.l2 * (w - w0)
        g *= mask
        m = b1 * m + (1 - b1) * g
        v = b2 * v + (1 - b2) * g * g
        mh = m / (1 - b1 ** ep)
        vh = v / (1 - b2 ** ep)
        w -= a.lr * mh / (np.sqrt(vh) + eps)
        if ep % 25 == 0 or ep == a.epochs:
            print(f"ep {ep} train {loss(Xt, Tt, w):.6f} val {loss(Xv, Tv, w):.6f}", flush=True)
    wi = np.rint(w).astype(int)
    with open(a.out, "w") as fh:
        for i, x in enumerate(wi):
            fh.write(str(x) + ("\n" if i % 15 == 14 else " "))
        fh.write("\n")
    big = np.argsort(-np.abs(wi - w0))[:15]
    print("largest changes:", [(int(i), int(w0[i]), int(wi[i])) for i in big])
    print(f"final val {loss(Xv, Tv, wi.astype(float)):.6f} (init {loss(Xv, Tv, w0):.6f})")


if __name__ == "__main__":
    main()
