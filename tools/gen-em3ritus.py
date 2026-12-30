#!/usr/bin/env python3
"""gen-em3ritus.py ART_DIR [OUT.inc [THEME_DIR]]: bakes the EM3RITUS living art into ui/v2/em3_art.inc (and the theme folder files).

ART_DIR holds the owner's pictures (kept out of the repository): full-art.png, halo.png, terminal-badge.png.
Everything is an 8-bit index whose value says which part a pixel belongs to and how bright it is; ui/v2/em3.cpp turns
the live state into a 256 colour table each frame, so drawing is one lookup per pixel (the C5 has no FPU).

DAEMON  312x296, index = part + shade (the ranges are written out below as constants)
HALO    320x320, index = angle (32 steps, clockwise from the top) << 3 | shade (0 clear .. 7)
SIGIL   96x96,   index = stroke order (32 steps) << 3 | coverage (0 .. 7)
FLAME   112x128, how much fire a pixel may hold (0..255), the sigil smeared upwards
NOISE   64x64,   tileable, 0..255
Deterministic: the same pictures give the same file.
"""
import sys, heapq, math
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd
from scipy.cluster.vq import kmeans2

D = sys.argv[1].rstrip('/') + '/'
OUT = sys.argv[2] if len(sys.argv) > 2 else 'ui/v2/em3_art.inc'
W, H, S, OX, OY = 480, 320, .30, 52, 11
X0, DW, DH = 84, 312, 296
rng = np.random.default_rng(3)

# ---- the daemon, as the approved drawing (private/agent/notes/em3ritus-theme-sketches/e.py) laid it out
art = Image.open(D + 'full-art.png').convert('RGB'); w = int(1254 * S)
im = Image.new('RGB', (W, H)); im.paste(art.resize((w, w), Image.LANCZOS), (OX, OY))
A = np.asarray(im).astype(float) * 1.18
yy, xx = np.mgrid[0:H, 0:W]; sx = (xx - OX) / S; sy = (yy - OY) / S; mx = np.where(sx > 627, 1254 - sx, sx)
side = np.minimum(xx, W - 1 - xx)
fade = np.clip((296 - yy) / 16, 0, 1) * (1 - np.clip((102 - side) / 18, 0, 1))
r, g, b = A[..., 0], A[..., 1], A[..., 2]
gm = np.clip((g - np.maximum(r, b) * 1.12) / 28, 0, 1)
am = np.clip((np.minimum(r, g * 1.7) - b * 1.55) / 45, 0, 1) * (1 - gm) * (r > 60)
col = gm + am
sig = (abs(sx - 627) < 130) & (sy > 540) & (sy < 810) & (col > .3)
smoke = ((mx < 262) & (sy > 200) & (sy < 565) | (mx > 205) & (mx < 505) & (sy > 10) & (sy < 213)) & (gm > .25)
halo = (am > .1) & (sy < 262) & (mx > 335)
BX = [(277, 455, 322, 552), (312, 350, 360, 452), (538, 235, 567, 292), (338, 463, 368, 499), (233, 515, 265, 550), (133, 610, 171, 656)]
box, ctr = [], []
for x0, y0, x1, y1 in BX:
    for s in (0, 1):
        box.append((mx >= x0 - 2) & (mx <= x1 + 2) & (sy >= y0 - 2) & (sy <= y1 + 2) & ((sx < 627) if s == 0 else (sx >= 627)) & (col > .3))
        X = (x0 + x1) / 2; ctr.append((int(round((1254 - X if s else X) * S + OX)), int(round((y0 + y1) / 2 * S + OY))))
anyb = np.any(box, 0)
trace = ((mx > 130) & (mx < 275) & (sy > 455) & (sy < 660) | (mx > 335) & (mx < 445) & (sy > 525) & (sy < 750)) & (col > .3) & ~anyb & ~sig
smoke &= ~anyb
sil = [(627, 5), (616, 95), (600, 118), (583, 112), (572, 150), (560, 140), (545, 195), (538, 175), (520, 235), (497, 250), (470, 235), (430, 212),
       (385, 198), (330, 206), (262, 216), (215, 195), (197, 150), (208, 95), (250, 50), (300, 28), (300, -40), (627, -40)]
pm = Image.new('L', (W, H), 0); dr = ImageDraw.Draw(pm)
for f in (0, 1): dr.polygon([(((1254 - x) if f else x) * S + OX, y * S + OY) for x, y in sil], fill=255)
sky = np.asarray(pm) > 127
lum = A.max(2)
sky &= halo | (lum < 26)                       # where the turning halo shows through

# ---- the sigil's strokes, in the order they are drawn, from the clean badge
Q = 200
bd = Image.open(D + 'terminal-badge.png').convert('RGB').crop((95, 245, 540, 690)).resize((Q, Q), Image.LANCZOS)
sg = np.asarray(bd).astype(float); bri = sg.max(2); alpha = np.clip((bri - 45) / 90, 0, 1)
gold = (sg[..., 0] > sg[..., 1] * 1.05) & (bri > 70); green = ~gold & (bri > 70)
def order(mask):
    lab, k = nd.label(mask, np.ones((3, 3))); o = np.full(mask.shape, 9.)
    for i in range(1, k + 1):
        ys, xs = np.where(lab == i)
        if len(ys) < 14: o[lab == i] = .5; continue
        j = np.argmin(ys * 3 + abs(xs - Q / 2)); dist = {(ys[j], xs[j]): 0}; q = [(0, ys[j], xs[j])]
        while q:
            d, y, x = heapq.heappop(q)
            if d > dist[(y, x)]: continue
            for a in (-1, 0, 1):
                for c in (-1, 0, 1):
                    Y, X = y + a, x + c
                    if 0 <= Y < Q and 0 <= X < Q and lab[Y, X] == i:
                        e = d + math.hypot(a, c)
                        if e < dist.get((Y, X), 1e9): dist[(Y, X)] = e; heapq.heappush(q, (e, Y, X))
        m = max(dist.values())
        for (y, x), d in dist.items(): o[y, x] = d / m
    return o
od = np.minimum(order(green), order(gold)); ink = od <= 1
ix = nd.distance_transform_edt(~ink, return_indices=True)[1]; odn = od[ix[0], ix[1]]
ys, xs = np.where(ink); bb = (xs.min(), xs.max(), ys.min(), ys.max())
u = np.clip(bb[0] + (sx - 499) / (755 - 499) * (bb[1] - bb[0]), 0, Q - 1).astype(int)
v = np.clip(bb[2] + (sy - 546) / (806 - 546) * (bb[3] - bb[2]), 0, Q - 1).astype(int)
chest = np.minimum((odn[v, u] * 12).astype(int), 11)

# ---- indices
N_STATIC, N_SMOKE, SM_SH, N_WIN, WN_SH, N_TR, TR_SH, N_SIG, SG_SH = 55, 8, 5, 12, 6, 8, 4, 12, 4
P_SKY = 1; P_STATIC = 2; P_SMOKE = P_STATIC + N_STATIC; P_WIN = P_SMOKE + N_SMOKE * SM_SH; P_TRACE = P_WIN + N_WIN * WN_SH; P_SIGIL = P_TRACE + N_TR * TR_SH
TOTAL = P_SIGIL + N_SIG * SG_SH
assert TOTAL <= 256, TOTAL
idx = np.zeros((H, W), int); pal = np.zeros((256, 3))
C = A * fade[..., None]; live = (C.max(2) >= 7)
def quantise(mask, n, base, per):              # n colours for the pixels in mask, dark to light, at base
    px = C[mask]
    if not len(px): return
    k = min(n, len(np.unique(px.astype(int), axis=0)))
    if k < n: pal[base:base + n] = px.mean(0)
    cen, lab = kmeans2(px, k, minit='++', seed=7, iter=25)
    o = np.argsort(cen.sum(1)); inv = np.argsort(o); pal[base:base + k] = cen[o]
    if k < n: pal[base + k:base + n] = cen[o][-1]
    idx[mask] = base + inv[lab]
def shared(mask, bucket, nb, sh, base):        # one set of shades for every bucket of a part (they move together)
    px = C[mask]; cen, lab = kmeans2(px, sh, minit='++', seed=7, iter=30); o = np.argsort(cen.sum(1)); inv = np.argsort(o)
    for k in range(nb): pal[base + k * sh:base + k * sh + sh] = cen[o]
    idx[mask] = base + bucket[mask] * sh + inv[lab]
base = rng.random((64, 64)); noi = nd.gaussian_filter(np.tile(base, (8, 8)), 5, mode='wrap')[:H, :W]; noi = (noi - noi.min()) / np.ptp(noi)
used = sig | smoke | anyb | trace | sky
quantise(live & ~used, N_STATIC, P_STATIC, 0)
sm_b = np.floor((yy / 42. + noi * 1.9) * N_SMOKE).astype(int) % N_SMOKE    # rises when the phase runs
shared(live & smoke & ~sky, sm_b, N_SMOKE, SM_SH, P_SMOKE)
for k in range(12): quantise(live & box[k], WN_SH, P_WIN + k * WN_SH, 0)
tr_b = np.floor((sy + mx * .5 - 520) / 420 * N_TR).astype(int).clip(0, N_TR - 1)
shared(live & trace, tr_b, N_TR, TR_SH, P_TRACE)
shared(live & sig, chest, N_SIG, SG_SH, P_SIGIL)
idx[sky & (fade > .5)] = P_SKY
daemon = idx[0:DH, X0:X0 + DW].astype(np.uint8)

# ---- the halo: the red and olive fringe left by its cut-out removed, 320 px across
h = np.asarray(Image.open(D + 'halo.png').convert('RGBA')).astype(float); hr, hg, hb = h[..., 0], h[..., 1], h[..., 2]; ha = h[..., 3] / 255
bad = ((hr > 150) & (hg < 60) & (hb < 60)) | ((abs(hr - hg) < 25) & (hb < 25) & (hr < 150) & (hr > 60)); ha = np.where(bad, 0, ha)
hp = Image.fromarray((h[..., :3] * ha[..., None]).clip(0, 255).astype(np.uint8)).resize((320, 320), Image.LANCZOS)
hl = np.asarray(hp).astype(float)[..., 0] / 255
bay = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16.
Y, X = np.mgrid[0:320, 0:320]
sh = np.floor(np.clip(hl * 1.02, 0, 1) * 7 + bay[Y % 4, X % 4] * .9).astype(int).clip(0, 7); sh[hl < .06] = 0
an = ((np.arctan2(X - 159.5, 159.5 - Y) / (2 * math.pi)) % 1 * 32).astype(int) % 32
halo_ix = np.where(sh > 0, an << 3 | sh, 0).astype(np.uint8)

# ---- the alert's sigil and its fire
PX = 96
am_ = np.asarray(Image.fromarray((alpha * 255).astype(np.uint8)).resize((PX, PX), Image.LANCZOS)).astype(float) / 255
oo = odn[(np.arange(PX) * Q // PX)[:, None], (np.arange(PX) * Q // PX)[None]]
cv = np.round(am_ * 7).astype(int).clip(0, 7); sigil = np.where(cv > 0, (oo * 31.9).astype(int).clip(0, 31) << 3 | cv, 0).astype(np.uint8)
fl = np.zeros((128, 112)); fl[30:30 + PX, 8:8 + PX] = am_
up = np.maximum.reduce([np.roll(fl, -j, 0) * (1 - j / 26) for j in range(0, 26, 2)]); flame = (nd.gaussian_filter(up, 2) * 1.5 + nd.gaussian_filter(fl, 6) * .6).clip(0, 1) * 255
nz = nd.gaussian_filter(rng.random((64, 64)), (4.5, 2), mode='wrap'); nz = ((nz - nz.mean()) / nz.std() * .24 + .5).clip(0, 1) * 255

def arr(name, a, per=32):
    a = np.asarray(a).astype(np.uint8).ravel(); t = [f'const uint8_t {name}[{len(a)}] = {{']
    for i in range(0, len(a), per): t.append(','.join(map(str, a[i:i + per])) + ',')
    return '\n'.join(t) + '\n};\n'
with open(OUT, 'w') as f:
    f.write('// Generated by tools/gen-em3ritus.py from the owner\'s art. Do not edit. Included by ui/v2/em3.cpp only.\n')
    f.write(f'constexpr int P_SKY={P_SKY},P_STATIC={P_STATIC},N_STATIC={N_STATIC},P_SMOKE={P_SMOKE},N_SMOKE={N_SMOKE},SM_SH={SM_SH},P_WIN={P_WIN},WN_SH={WN_SH},P_TRACE={P_TRACE},N_TRACE={N_TR},TR_SH={TR_SH},P_SIGIL={P_SIGIL},N_SIGIL={N_SIG},SG_SH={SG_SH},P_END={TOTAL};\n')
    f.write('constexpr int16_t kNodeAt[12][2] = {' + ','.join(f'{{{a},{b_}}}' for a, b_ in ctr) + '};\n')
    f.write(arr('kDaemonPal', pal.clip(0, 255).round()[:TOTAL]))
    for n, a in (('kDaemon', daemon), ('kHalo', halo_ix), ('kSigil', sigil), ('kFlame', flame), ('kNoise', nz)): f.write(arr(n, a))
print('indices', TOTAL, 'bytes', daemon.size + halo_ix.size + sigil.size + flame.size + nz.size)
# --- part 2

# ---- pictures (the artpack format, 16 colours, colour 0 clear) and fonts (fontpack version 2: 2 bits a pixel), drawn at 4x
import random, struct, subprocess
from PIL import ImageFont, ImageFilter, ImageChops
K = 4
GR, GD, DG, TK, CR, MU, DK = (84, 226, 146), (214, 164, 84), (96, 74, 40), (168, 120, 58), (238, 230, 207), (150, 143, 126), (74, 62, 44)
def artfile(img, ncol=16):                      # an RGB picture on black -> .art bytes
    a = np.asarray(img.convert('RGB')).astype(int); H_, W_ = a.shape[:2]; on = a.max(2) >= 10; px = a[on].astype(float)
    n = min(ncol - 1, max(1, len(np.unique(px, axis=0)))); cen, lab = kmeans2(px, n, minit='++', seed=5, iter=25)
    ix = np.zeros((H_, W_), int); ix[on] = lab + 1
    p = [(0, 0, 0)] + [tuple(int(v) for v in c.clip(0, 255)) for c in cen]
    while len(p) < 2: p.append((0, 0, 0))
    f = ix.ravel(); f = np.append(f, 0) if len(f) & 1 else f
    b = b'UVAR' + bytes([1, 1]) + struct.pack('<HHH', W_, H_, 1) + bytes([len(p), 0, 0, 0])
    return b + b''.join(struct.pack('<H', (c[0] >> 3) << 11 | (c[1] >> 2) << 5 | c[2] >> 3) for c in p) + struct.pack('<H', 1000) + bytes((f[0::2] << 4 | f[1::2]).astype(np.uint8))
FP = '/usr/share/fonts/opentype/linux-libertine/LinLibertine_DR.otf'   # Linux Libertine Display O, SIL OFL 1.1
def fntfile(size, track=0, caps=False):         # chars 32..126 at `size` px, 4 levels
    f = ImageFont.truetype(FP, int(round(size * 8))); asc, desc = f.getmetrics()
    top = min(f.getbbox(chr(c), anchor='ls')[1] for c in range(33, 127) if c not in (64, 95, 106, 124) and (not caps or c < 97)); bot = max(f.getbbox(c, anchor='ls')[3] for c in ('Q', ',') + (() if caps else ('g', 'p', 'j')))
    up = int(math.ceil(-top / 8)); dn = int(math.ceil(bot / 8)); h_ = up + dn; meta, bits, seen = b'', b'', {}
    for c in range(32, 127):
        ch = chr(c - 32) if caps and 97 <= c <= 122 else chr(c)
        if ch in seen: meta += seen[ch]; continue
        ad = int(round(f.getlength(ch) / 8)); bb = f.getbbox(ch, anchor='ls'); lsb = max(0, -bb[0]); gw = 0 if c == 32 else min(32, int(math.ceil((bb[2] + lsb) / 8)))
        if gw:
            im = Image.new('L', (gw * 8, h_ * 8)); ImageDraw.Draw(im).text((lsb, up * 8), ch, font=f, fill=255, anchor='ls')
            v = np.asarray(im.resize((gw, h_), Image.BOX)).astype(float) / 255; q = np.clip(np.round(v ** .8 * 3), 0, 3).astype(int)
            st = (gw * 2 + 7) // 8; row = np.zeros((h_, st * 4), int); row[:, :gw] = q; g_ = bytes((row[:, 0::4] << 6 | row[:, 1::4] << 4 | row[:, 2::4] << 2 | row[:, 3::4]).astype(np.uint8).ravel())
        else: g_ = b''
        e = bytes([max(ad, 1) + track, gw]) + struct.pack('<H', len(bits)); seen[ch] = e; meta += e; bits += g_
    out = b'UVFN' + bytes([2, h_, up, 32, 95, 0, 0, 0]) + meta + bits
    assert len(out) <= 12800, (size, len(out)); return out
def canvas(w_, h_): im = Image.new('RGB', (w_ * K, h_ * K)); return im, ImageDraw.Draw(im)
def down(im): return im.resize((im.size[0] // K, im.size[1] // K), Image.LANCZOS)
def dia(d, x, y, r, c): d.polygon([(x * K, (y - r) * K), ((x + r) * K, y * K), (x * K, (y + r) * K), ((x - r) * K, y * K)], fill=c)
# the seal frame: one side (mirrored for the other) and the bottom, open in the middle for the find or the sigil
im, d = canvas(14, 296); r = random.Random(5); y = 6                       # x 4..17, y 10..305
d.line((1 * K, 0, 1 * K, 296 * K), fill=GD, width=3); d.line((11 * K, 0, 11 * K, 286 * K), fill=DG, width=2)
while y < 284:
    if r.random() < .5: d.rectangle((3 * K, y * K, 9 * K, (y + 1.6) * K), fill=TK)
    else: d.ellipse((4.8 * K, (y - .4) * K, 7.2 * K, (y + 2) * K), fill=TK)
    y += 6
A_SIDE = down(im)
im, d = canvas(240, 14); r = random.Random(3); x = 16                      # x 0..239, y 293..306; mirrored for the right half
d.line((5 * K, 12 * K, 240 * K, 12 * K), fill=GD, width=3); d.line((15 * K, 2 * K, 240 * K, 2 * K), fill=DG, width=2)
while x < 236:
    if r.random() < .5: d.rectangle((x * K, 4 * K, (x + 1.6) * K, 10 * K), fill=TK)
    else: d.ellipse(((x - 1.2) * K, 5.8 * K, (x + 1.2) * K, 8.2 * K), fill=TK)
    x += 6
A_BOTTOM = down(im)
# the sigil in green light
SGc = Image.open(D + 'terminal-badge.png').convert('RGB').crop((95, 245, 540, 690)); SGa = Image.fromarray((np.clip((np.asarray(SGc).astype(float).max(2) - 45) / 90, 0, 1) * 255).astype(np.uint8))
def sigil_art(px, pad, blur, c=(70, 232, 142), g=(14, 110, 56)):
    im, _ = canvas(px + 2 * pad, px + 2 * pad); mk = Image.new('L', im.size); mk.paste(SGa.resize((px * K,) * 2, Image.LANCZOS), (pad * K, pad * K)); im.paste(g, (0, 0), mk.filter(ImageFilter.GaussianBlur(blur))); im.paste(c, (0, 0), mk); return down(im)
# the eight symbols of the round seal
rs = Image.open(D + 'round-seal.png').convert('RGBA'); bk = Image.new('RGB', rs.size); bk.paste(rs, mask=rs.split()[3])
MC = [('fork', 500, 65), ('tri', 808, 192), ('cross', 935, 500), ('tree', 808, 808), ('term', 500, 935), ('key', 192, 808), ('gate', 65, 500), ('bind', 192, 192)]
def medal(k, r_, c, rim, glow=0):
    half = int(math.ceil(r_ * 1.2)) + glow; im, d = canvas(2 * half, 2 * half); X_, Y_ = MC[k][1] * 1.8, MC[k][2] * 1.8; x = y = half * K; R_ = r_ * K
    if glow: g_ = Image.new('L', im.size); ImageDraw.Draw(g_).ellipse((x - R_ * 1.15, y - R_ * 1.15, x + R_ * 1.15, y + R_ * 1.15), fill=200); im.paste((40, 220, 120), (0, 0), g_.filter(ImageFilter.GaussianBlur(glow * 2.2)))
    g_ = bk.crop((int(X_ - 36), int(Y_ - 36), int(X_ + 36), int(Y_ + 36))).resize((int(2 * R_),) * 2, Image.LANCZOS).convert('L').point(lambda v: max(0, min(255, int((v - 40) * 1.6))))
    d.ellipse((x - R_, y - R_, x + R_, y + R_), fill=(4, 9, 7), outline=rim, width=int(1.2 * K)); d.ellipse((x - R_ * 1.16, y - R_ * 1.16, x + R_ * 1.16, y + R_ * 1.16), outline=tuple(v // 3 for v in rim), width=2)
    mk = Image.new('L', g_.size); ImageDraw.Draw(mk).ellipse((R_ * .13, R_ * .13, R_ * 1.87, R_ * 1.87), fill=255); im.paste(c, (int(x - R_), int(y - R_)), ImageChops.multiply(g_, mk)); return down(im)
# twelve node marks in the seal's own language: lines, rings, diamonds
G = [([(0,-.6,0,.75),(-.5,.1,.5,.1)],[(0,-.75)],[(0,.75)]),([(-.6,-.6,0,0),(.6,-.6,0,0),(0,0,0,.6)],[(-.65,-.65),(.65,-.65),(0,.72)],[]),
([(0,-.8,0,.8),(-.55,-.35,0,.15),(.55,-.35,0,.15)],[(-.62,-.42),(.62,-.42)],[(0,.8)]),([(-.6,-.55,.6,.55),(.6,-.55,-.6,.55)],[(-.67,-.62),(.67,.62)],[(0,0)]),
([(-.7,.45,0,-.65),(0,-.65,.7,.45),(-.7,.45,.7,.45),(0,.45,0,.8)],[(0,-.72)],[]),([(-.45,-.8,-.45,.6),(.45,-.6,.45,.8),(-.45,.3,.45,-.3)],[(-.45,.72),(.45,-.72)],[]),
([(0,-.35,0,.6),(-.5,.6,.5,.6)],[(-.6,.6),(.6,.6)],[(0,-.5)]),([(-.7,0,.7,0),(0,-.7,0,.7)],[(0,-.75),(0,.75)],[(-.7,0),(.7,0)]),
([(-.55,-.7,.55,-.7),(.55,-.7,-.55,.55),(-.55,.55,.55,.55)],[(-.62,-.7),(.62,.55)],[]),([(0,-.8,0,.5),(-.6,-.1,0,-.8),(.6,-.1,0,-.8)],[(0,.62),(-.65,0),(.65,0)],[]),
([(-.6,-.5,-.6,.2),(.6,-.5,.6,.2),(-.6,.2,0,.7),(.6,.2,0,.7),(0,.7,0,-.4)],[(0,-.52)],[]),([(-.5,-.65,.5,0),(.5,0,-.5,.65),(-.5,-.65,-.5,.65)],[(.62,0)],[(-.5,-.65)])]
def node_disc(k, state):                        # 0 dark, 1 lit, 2 chosen
    im, d = canvas(36, 36); x = y = 18; r_ = 13; c = ((74, 62, 44), GR, (150, 255, 195))[state]; rim = ((74, 62, 44), GD, (130, 255, 185))[state]
    if state == 2: g_ = Image.new('L', im.size); ImageDraw.Draw(g_).ellipse((4 * K, 4 * K, 32 * K, 32 * K), fill=170); im.paste((40, 220, 120), (0, 0), g_.filter(ImageFilter.GaussianBlur(10)))
    d.ellipse(((x - r_) * K, (y - r_) * K, (x + r_) * K, (y + r_) * K), fill=(3, 8, 6), outline=rim, width=int(1.2 * K)); q = r_ * .66; ln, rg, dm = G[k]
    P = lambda a, b_: ((x + a * q) * K, (y + b_ * q) * K)
    for a, b_, a2, b2 in ln: d.line([P(a, b_), P(a2, b2)], fill=c, width=int(1.5 * K))
    for a, b_ in rg: X_, Y_ = P(a, b_); s_ = 1.9 * K; d.ellipse((X_ - s_, Y_ - s_, X_ + s_, Y_ + s_), fill=(3, 8, 6), outline=c, width=int(1.1 * K))
    for a, b_ in dm: X_, Y_ = P(a, b_); s_ = 2.3 * K; d.polygon([(X_, Y_ - s_), (X_ + s_, Y_), (X_, Y_ + s_), (X_ - s_, Y_)], fill=c)
    return down(im)
WM = Image.open(D + 'wordmark.png').convert('RGB').resize((448, 224), Image.LANCZOS)
wa = np.asarray(WM).astype(float).max(2) / 255; Yw = np.linspace(0, 1, 224)[:, None]; WM = Image.fromarray((wa[..., None] * ((1 - Yw)[..., None] * np.array((120, 255, 180)) + Yw[..., None] * np.array((214, 190, 120)))).clip(0, 255).astype(np.uint8))
PICS = [('kSide', A_SIDE), ('kBottom', A_BOTTOM), ('kSigilS', sigil_art(42, 7, 14)), ('kSigilL', sigil_art(92, 10, 18)), ('kSigilG', sigil_art(42, 7, 14, (247, 190, 96), (110, 62, 10))), ('kWordmark', WM)]
PICS += [(f'kTitle{k}', medal(k, 14, GR, GD)) for k in range(8)] + [(f'kMedal{k}', medal(k, 19, CR, GD)) for k in range(8)] + [(f'kMedalOn{k}', medal(k, 19, (130, 255, 185), (130, 255, 185), 5)) for k in range(8)]
PICS += [(f'kNode{k}_{s_}', node_disc(k, s_)) for k in range(12) for s_ in range(3)]
FONTS = [('kFLabel', fntfile(10.5, 1)), ('kFSmall', fntfile(12)), ('kFBody', fntfile(15)), ('kFTitle', fntfile(22, 1)), ('kFNum', fntfile(26)), ('kFBig', fntfile(33, 1, True))]
import zlib
with open(OUT, 'a') as f:
    for n, p in PICS: f.write(arr(n, np.frombuffer(artfile(p), np.uint8)))
    for n, b_ in FONTS: f.write(arr(n, np.frombuffer(b_, np.uint8)))
    f.write('const uint8_t* const kTitles[8] = {' + ','.join(f'kTitle{k}' for k in range(8)) + '};\nconst uint8_t* const kMedals[2][8] = {{' + ','.join(f'kMedal{k}' for k in range(8)) + '},{' + ','.join(f'kMedalOn{k}' for k in range(8)) + '}};\n')
    f.write('const uint8_t* const kNodes[12][3] = {' + ','.join('{' + ','.join(f'kNode{k}_{s_}' for s_ in range(3)) + '}' for k in range(12)) + '};\n')
print('pictures', sum(len(artfile(p)) for _, p in PICS), 'fonts', {n: (len(b_), b_[5]) for n, b_ in FONTS})

# ---- the theme's own files (docs/v2/examples/em3ritus): fonts and the faint art behind the lists
if len(sys.argv) > 3:
    import os
    T = sys.argv[3].rstrip('/') + '/'; os.makedirs(T + 'fonts', exist_ok=True); os.makedirs(T + 'art', exist_ok=True)
    for n, b_ in (('label', FONTS[0][1]), ('small', FONTS[1][1]), ('body', FONTS[2][1]), ('title', FONTS[3][1]), ('num', FONTS[4][1])): open(T + f'fonts/{n}.fnt', 'wb').write(b_)
    full = Image.open(D + 'full-art.png').convert('RGB')
    def soft(im, l, t, r_, b_):
        w_, h_ = im.size; x = np.linspace(0, 1, w_)[None]; y = np.linspace(0, 1, h_)[:, None]; e = lambda v, n: np.clip(v / n, 0, 1) if n else np.ones_like(v); return e(x, l) * e(1 - x, r_) * e(y, t) * e(1 - y, b_)
    def piece(box_, w_, gain, fd, flip=False):
        im = full.crop(box_); im = im.resize((w_, int(w_ * im.size[1] / im.size[0])), Image.LANCZOS); im = im.transpose(Image.FLIP_LEFT_RIGHT) if flip else im
        return Image.fromarray((np.asarray(im).astype(float) * gain * soft(im, *fd)[..., None]).clip(0, 255).astype(np.uint8))
    B = {'horn': piece((760, 20, 1110, 500), 170, .32, (.25, .2, .25, .2)), 'claws': piece((40, 690, 480, 980), 190, .28, (.1, .35, .4, .1)), 'circuit': piece((120, 440, 335, 672), 190, .32, (.35, .15, .2, .25)),
         'mark': piece((499, 540, 755, 810), 150, .20, (.1, .1, .1, .1)), 'hood': piece((425, 20, 829, 508), 190, .62, (.12, 0, .25, .25))}
    im, d_ = canvas(9, 9); dia(d_, 4.5, 4.5, 4.2, (214, 164, 84)); B['gem'] = down(im)   # a button's ends
    for n, p in B.items(): open(T + f'art/{n}.art', 'wb').write(artfile(p)); print(n, p.size)
