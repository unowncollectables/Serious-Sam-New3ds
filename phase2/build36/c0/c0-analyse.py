import numpy as np, json, collections, os, itertools
from PIL import Image

SRC = '/tmp/c0/frames/frame-8-001937.png'
OUT = '/home/hatch/workspace/sam-3ds-port/phase2/build36/c0'
os.makedirs(OUT, exist_ok=True)
im = Image.open(SRC)
assert im.mode == 'RGB', im.mode
W, H = im.size
px = np.asarray(im).astype(np.uint32)
print('size', W, H, 'pixels', W * H)

def exp5(v): return (v << 3) | (v >> 2)
def exp6(v): return (v << 2) | (v >> 4)
assert all(exp5(v) >> 3 == v for v in range(32))
assert all(exp6(v) >> 2 == v for v in range(64))
rvals = set(np.unique(px[:, :, 0]).tolist()); gvals = set(np.unique(px[:, :, 1]).tolist()); bvals = set(np.unique(px[:, :, 2]).tolist())
img5 = {exp5(v) for v in range(32)}; img6 = {exp6(v) for v in range(64)}
print('R values subset of exp5 image:', rvals <= img5, '| G subset of exp6 image:', gvals <= img6, '| B subset of exp5 image:', bvals <= img5)
print('distinct 8-bit values R,G,B:', len(rvals), len(gvals), len(bvals))

r5 = (px[:, :, 0] >> 3).astype(np.uint32); g6 = (px[:, :, 1] >> 2).astype(np.uint32); b5 = (px[:, :, 2] >> 3).astype(np.uint32)
words = ((r5 << 11) | (g6 << 5) | b5).astype(np.uint32)
re = np.stack([(((words >> 11) & 31) << 3 | (((words >> 11) & 31) >> 2)),
               (((words >> 5) & 63) << 2 | (((words >> 5) & 63) >> 4)),
               (((words & 31)) << 3 | ((words & 31) >> 2))], axis=2).astype(np.uint32)
mismatch = int(np.count_nonzero(np.any(re != px, axis=2)))
print('INVERSION VERIFY: mismatched pixels =', mismatch, 'of', W * H, 'exact =', mismatch == 0)
np.save('/tmp/c0/words.npy', words.astype(np.uint16))
with open('/tmp/c0/words-le.bin', 'wb') as f:
    f.write(words.astype('<u2').tobytes())

def fields(w):
    return ((w >> 11) & 31, (w >> 5) & 63, w & 31)

def expand(r, g, b):
    return np.stack([(r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)], axis=2).astype(np.uint8)

def census(name, w):
    r, g, b = fields(w)
    n = w.size
    flat = (r * 2048 + g * 32 + b).ravel()
    cc = collections.Counter(flat.tolist())
    top = [{'rgb565': [int(c // 2048), int((c // 32) % 64), int(c % 32)], 'count': int(n_), 'pct': round(100 * n_ / n, 2)} for c, n_ in cc.most_common(6)]
    res = {
        'name': name,
        'pct_R_nonzero': round(100 * float(np.mean(r > 0)), 2),
        'pct_G_nonzero': round(100 * float(np.mean(g > 0)), 2),
        'pct_B_nonzero': round(100 * float(np.mean(b > 0)), 2),
        'pct_RorB_nonzero': round(100 * float(np.mean((r > 0) | (b > 0))), 2),
        'mean_565': [round(float(x), 2) for x in (r.mean(), g.mean(), b.mean())],
        'pct_R_strongest': round(100 * float(np.mean((r > (g >> 1)) & (r > b))), 2),
        'exact_white_px': int(np.count_nonzero((r == 31) & (g == 63) & (b == 31))),
        'near_white_px': int(np.count_nonzero((r >= 28) & (g >= 56) & (b >= 28))),
        'top_colours_565': top,
    }
    Image.fromarray(expand(r, g, b), 'RGB').save(os.path.join(OUT, name + '.png'))
    return res

def rotl(w, k): return ((w << k) | (w >> (16 - k))) & 0xFFFF
def rotr(w, k): return ((w >> k) | (w << (16 - k))) & 0xFFFF

w = words
results = []
results.append(census('00-original-textbook', w))
results.append(census('01-rotl5', rotl(w, 5)))
results.append(census('02-rotr5', rotr(w, 5)))

R, G, B = fields(w)
F = {'R': (R, 5), 'G': (G, 6), 'B': (B, 5)}
def adapt(val, fb, tb):
    if fb == tb: return val
    if fb == 6 and tb == 5: return val >> 1
    return (val << 1) | (val >> 4)

names = {('R','B','G'): 'swap-GB', ('G','R','B'): 'swap-RG',
         ('G','B','R'): 'cycle-GBR', ('B','R','G'): 'cycle-BRG', ('B','G','R'): 'swap-RB'}
for p in itertools.permutations('RGB'):
    if p == ('R', 'G', 'B'):
        continue
    slots = [(5), (6), (5)]
    chans = []
    for tb, src in zip(slots, p):
        v, fb = F[src]
        chans.append(adapt(v, fb, tb))
    nr, ng, nb = chans
    pw = (nr << 11) | (ng << 5) | nb
    results.append(census('03-perm-' + names[p] + '-' + ''.join(p), pw))

print(json.dumps(results, indent=1))
with open('/tmp/c0/census.json', 'w') as f:
    json.dump(results, f, indent=1)
