import numpy as np, collections, hashlib
from PIL import Image

w = np.load('/tmp/c0/words.npy').astype(np.uint32)
R, G, B = (w >> 11) & 31, (w >> 5) & 63, w & 31
print('md5 frame8 vs frame10 PNG:',
      hashlib.md5(open('/tmp/c0/frames/frame-8-001937.png','rb').read()).hexdigest(),
      hashlib.md5(open('/tmp/c0/frames/frame-10-001947.png','rb').read()).hexdigest())
print('stored: R>0 only:', int(np.count_nonzero((R>0)&(B==0))), ' B>0 only:', int(np.count_nonzero((B>0)&(R==0))),
      ' both>0:', int(np.count_nonzero((R>0)&(B>0))), ' R==B px:', int(np.count_nonzero(R==B)), 'of', w.size)
print('stored G min/max:', int(G.min()), int(G.max()), ' G>=2 px:', int(np.count_nonzero(G>=2)))
print('stored R==B among RorB>0:', int(np.count_nonzero((R==B)&((R>0)|(B>0)))), 'of', int(np.count_nonzero((R>0)|(B>0))))

def adapt(v, fb, tb):
    if fb == tb: return v
    if fb == 6 and tb == 5: return v >> 1
    return (v << 1) | (v >> 4)
# cycle-GBR: new=(G,B,R); swap-RG: new=(G,R,B)
cyc = (adapt(G,6,5), adapt(B,5,6), R)
swp = (adapt(G,6,5), adapt(R,5,6), B)
diff = (cyc[0]!=swp[0]) | (cyc[1]!=swp[1]) | (cyc[2]!=swp[2])
print('cycle-GBR vs swap-RG differing pixels:', int(np.count_nonzero(diff)))
ys, xs = np.nonzero(diff)
if len(ys): print('  diff bbox: x', xs.min(), xs.max(), ' y', ys.min(), ys.max())
# where stored R != stored B at all
d2 = R != B
print('stored R!=B pixels:', int(np.count_nonzero(d2)))
ys, xs = np.nonzero(d2)
if len(ys): print('  bbox: x', xs.min(), xs.max(), ' y', ys.min(), ys.max())

def census_region(name, chans, y0, y1, x0, x1):
    r,g,b = [c[y0:y1, x0:x1] for c in chans]
    flat = (r*2048 + g*32 + b).ravel()
    cc = collections.Counter(flat.tolist())
    print(name, 'top:', [([int(c//2048), int((c//32)%64), int(c%32)], n) for c, n in cc.most_common(5)],
          ' mean:', [round(float(x.mean()),1) for x in (r,g,b)],
          ' R-strongest%:', round(100*float(np.mean((r > (g>>1)) & (r > b))),1))
# Logo/title band: brightest stored-G cluster is top-centre; take y 0..50, x 40..160
print('--- title/logo band y0-50 x40-160 ---')
census_region('stored ', (R,G,B), 0, 50, 40, 160)
census_region('cycle  ', cyc, 0, 50, 40, 160)
census_region('swapRG ', swp, 0, 50, 40, 160)
census_region('rotl   ', ((( ((w<<5)|(w>>11)) & 0xFFFF) >> 11) & 31, ((( ((w<<5)|(w>>11)) & 0xFFFF) >> 5) & 63), (((w<<5)|(w>>11)) & 0xFFFF) & 31), 0, 50, 40, 160)
# brightest stored pixels (logo core): stored G >= 40
mask = G >= 40
print('stored G>=40 px:', int(np.count_nonzero(mask)))
for nm, chans in [('cycle', cyc), ('swapRG', swp)]:
    r,g,b = [c[mask] for c in chans]
    print(nm, 'on stored-bright px: mean', [round(float(x.mean()),1) for x in (r,g,b)],
          ' R-strongest%:', round(100*float(np.mean((r > (g>>1)) & (r > b))),1))
# original exact whites stay white under cycle?
white_orig = (R==31)&(G==63)&(B==31)
cw = (cyc[0]==31)&(cyc[1]==63)&(cyc[2]==31)
print('orig exact-white px:', int(np.count_nonzero(white_orig)), ' still white under cycle:', int(np.count_nonzero(white_orig & cw)), ' cycle exact-white total:', int(np.count_nonzero(cw)))
# ROTL artefact quantification: pixels whose stored neighbours... simpler: count px with G_rotl>=16 (mid-green+) 
wr = ((w<<5)|(w>>11)) & 0xFFFF
gr = (wr>>5)&63
print('ROTL5 px with G>=16:', int(np.count_nonzero(gr>=16)), ' (stored G>=32 px:', int(np.count_nonzero(G>=32)), ')')
# stored-value continuity: ROTL maps stored (0,4,0)->? and (0,3,0)->?
for v565 in [(0,4,0),(0,3,0),(0,5,0)]:
    v = (v565[0]<<11)|(v565[1]<<5)|v565[2]
    r5 = ((v<<5)|(v>>11)) & 0xFFFF
    print('stored', v565, '-> ROTL5', (int((r5>>11)&31), int((r5>>5)&63), int(r5&31)), ' -> cycle-GBR', (v565[1]>>1, 0, v565[0]))
# upscale crops of logo band for both candidates
def expand(r,g,b):
    return np.stack([(r<<3)|(r>>2), (g<<2)|(g>>4), (b<<3)|(b>>2)], axis=2).astype(np.uint8)
for nm, chans in [('cycle', cyc), ('swapRG', swp)]:
    img = Image.fromarray(expand(*[c.astype(np.uint32) for c in chans]), 'RGB')
    img.resize((800, 480), Image.NEAREST).save(f'/tmp/c0/big-{nm}.png')
    img.crop((40,0,160,50)).resize((480,200), Image.NEAREST).save(f'/tmp/c0/crop-{nm}.png')
