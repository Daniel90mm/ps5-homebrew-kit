"""A float matrix as the sum of two ternary matrices, each with an FP16 scale for every 128 columns of a row.

Nine values a weight for 3.2 bits, and the console runs it with the shaders of the trunk's ternary matrices. Used by
bonsai_convert.py (the file the engine loads).
"""
import numpy as np

GROUP = 128
ROUNDS = 6
# How the two are combined for each of the values 0, b, a - b, a, a + b of |weight|.
P = np.array([0, 0, 1, 1, 1], np.int8)
Q = np.array([0, 1, -1, 0, 1], np.int8)


def turn(w, signs, block=4096):
    """Each row times the signs, then the normalized Walsh-Hadamard transform block by block (as hadamard.s)."""
    shape = w.shape
    x = (w * np.resize(signs, shape[-1])).reshape(-1, block)
    span = 1
    while span < block:
        pairs = x.reshape(-1, block // (2 * span), 2, span)
        x = np.stack([pairs[:, :, 0] + pairs[:, :, 1], pairs[:, :, 0] - pairs[:, :, 1]], 2)
        span *= 2
    return (x / np.float32(np.sqrt(block))).reshape(shape)


def fit(w):
    """w [rows, columns] float32: ternary [2, rows, columns] int8 and scales [2, rows, columns / 128] FP16, least
    squares: the best values for the scales and the best scales for the values, by turns."""
    part = w.reshape(-1, GROUP)
    size = np.abs(part)
    spread = np.sqrt((part * part).mean(-1, keepdims=True)) + 1e-20
    a, b = 1.35 * spread, 0.45 * spread
    for step in range(ROUNDS + 1):
        if step == ROUNDS:
            a, b = a.astype(np.float16).astype(np.float32), b.astype(np.float16).astype(np.float32)
        which = np.zeros(size.shape, np.int8)
        error = size.copy()
        for n in range(1, 5):
            now = np.abs(size - (P[n] * a + Q[n] * b))
            better = now < error
            error[better], which[better] = now[better], n
        p, q = P[which].astype(np.float32), Q[which].astype(np.float32)
        if step < ROUNDS:
            pp, qq, pq = ((x * y).sum(-1, keepdims=True) for x, y in ((p, p), (q, q), (p, q)))
            wp, wq = (size * p).sum(-1, keepdims=True), (size * q).sum(-1, keepdims=True)
            det = pp * qq - pq * pq
            fine = det > 1e-3
            det = np.where(fine, det, 1)
            a, b = np.where(fine, (wp * qq - wq * pq) / det, a), np.where(fine, (wq * pp - wp * pq) / det, b)
    sign = np.sign(part)
    ternary = np.stack([sign * p, sign * q]).astype(np.int8).reshape(2, *w.shape)
    return ternary, np.stack([a, b]).astype(np.float16).reshape(2, len(w), -1)


def split(codes):
    """The two ternaries p and q [2, rows, columns] of codes 3 p + q, as bonsai_mtp_train.py writes them."""
    q = (codes + 4) % 3 - 1
    return np.stack([(codes - q) // 3, q]).astype(np.int8)


