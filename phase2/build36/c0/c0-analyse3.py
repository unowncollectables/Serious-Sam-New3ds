import numpy as np
from PIL import Image

w = np.load('/tmp/c0/words.npy').astype(np.uint32)
R, G, B = (w >> 11) & 31, (w >> 5) & 63, w & 31
for gv in (3, 4, 5):
    m = (G == gv) & (R == 0) & (B == 0)
    rows = np.count_nonzero(m, axis=1)
    cols = np.count_nonzero(m, axis=0)
    print(f'stored (0,{gv},0): n={int(m.sum())} rows nonzero={int(np.count_nonzero(rows))}/120 cols nonzero={int(np.count_nonzero(cols))}/200')
    print('   row counts (every 10th row):', rows[::10].tolist())
    print('   col counts (every 20th col):', cols[::20].tolist())
# ASCII map of G==3 mask, downsampled 4x4 blocks (fraction)
m = ((G == 3) & (R == 0) & (B == 0)).astype(float)
blk = m.reshape(30, 4, 50, 4).mean(axis=(1, 3))
chars = ' .:-=+*#%@'
for row in blk:
    print(''.join(chars[min(9, int(v * 10))] for v in row))

# Cross-check other frames: invert their PNGs the same way, census ROTL vs cycle
def invert(path):
    px = np.asarray(Image.open(path)).astype(np.uint32)
    return ((px[:, :, 0] >> 3) << 11) | ((px[:, :, 1] >> 2) << 5) | (px[:, :, 2] >> 3)
def adapt(v, fb, tb):
    if fb == tb: return v
    if fb == 6 and tb == 5: return v >> 1
    return (v << 1) | (v >> 4)
for fn in ['frame-1-001902.png', 'frame-7-001932.png', 'frame-12-002002.png']:
    ww = invert('/tmp/c0/frames/' + fn).astype(np.uint32)
    r, g, b = (ww >> 11) & 31, (ww >> 5) & 63, ww & 31
    wr = ((ww << 5) | (ww >> 11)) & 0xFFFF
    gr = (wr >> 5) & 63
    cyc_g = adapt(b, 5, 6)
    print(fn, 'stored RorB>0 %:', round(100 * float(np.mean((r > 0) | (b > 0))), 2),
          '| ROTL5 G>=16 %:', round(100 * float(np.mean(gr >= 16)), 2),
          '| cycle G>=32 %:', round(100 * float(np.mean(cyc_g >= 32)), 2),
          '| cycle mean RGB:', [round(float(x.mean()), 1) for x in (adapt(g, 6, 5), cyc_g, r)])
