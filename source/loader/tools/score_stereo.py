"""Read-only second opinion on library sound-clean rows, especially 'shift'.
Run from build/claude with the rig venv: python3 -B src/tools/score_stereo.py CASE ...
Uses the worker's scorer with just the normalized correlation corrected, in this
process only. Do not import this in a running library worker.
"""
import sys
from pathlib import Path
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
import soundclean


def best_lag(x, y, span=64):
    # Keep both channels. Summing first erases opposite-phase stereo. A zero
    # denominator isn't perfect correlation unless both operands are silent.
    a, b = x.astype(np.float64), y.astype(np.float64)
    best = (0, -2.)
    for lag in sorted(range(-min(span, len(a)-1), min(span, len(a)-1)+1), key=abs):
        u, v = soundclean.lagged(a, b, lag)
        p, q = (u*u).sum(), (v*v).sum()
        corr = (u*v).sum() / np.sqrt(p*q) if p and q else float(p == q)
        if corr > best[1]:
            best = lag, float(corr)
    return best


def score(path):
    old = soundclean.best_lag
    try:
        soundclean.best_lag = best_lag
        return soundclean.score(path)
    finally:
        soundclean.best_lag = old


def test():
    wave = np.arange(4096, dtype=np.int32) % 37
    opposite = np.stack((wave,-wave),axis=1)
    silent = np.zeros_like(opposite)
    assert best_lag(opposite, silent) == (0,0)
    assert best_lag(silent, opposite) == (0,0)
    assert best_lag(silent, silent) == (0,1)
    assert best_lag(opposite, opposite) == (0,1)
    assert best_lag(np.roll(opposite,3,axis=0), opposite) == (3,1)
    print('5 stereo checks passed')


if __name__ == '__main__':
    test()
    for path in sys.argv[1:]:
        s = score(path)
        print(path, s.get('tier'), s.get('fail'), s.get('late_correlation'), s.get('why',''), flush=True)
