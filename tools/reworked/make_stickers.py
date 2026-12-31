"""Draws the stickers of the garage: make_stickers.py <out folder> [preview.png]. Everything is drawn here; nothing is copied.
A name is <group>-<name>.png: fx (light and fire), tat (tattoos), sym (symbols), flag (countries). White ones take the colour the player picks."""
import math, os, sys, random
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont
S = 3
def bez(p, n=36):
    out = []
    for i in range(0, len(p) - 1, 3):
        a, b, c, d = map(np.array, p[i:i + 4])
        for k in range(n):
            t = k / n; u = 1 - t
            out.append(tuple(a * u**3 + 3 * b * u * u * t + 3 * c * u * t * t + d * t**3))
    out.append(tuple(p[-1])); return out
def blade(p, width, power=0.8, peak=0.35, n=60):  # a stroke that is thin at both ends
    c = np.array(bez(p, n)); d = np.gradient(c, axis=0); d /= np.maximum(np.hypot(*d.T), 1e-6)[:, None]
    t = np.linspace(0, 1, len(c)); s = np.where(t < peak, t / peak, (1 - t) / (1 - peak)); w = width / 2 * np.sin(s * math.pi / 2) ** power
    n_ = np.stack([-d[:, 1], d[:, 0]], 1) * w[:, None]
    return [tuple(x) for x in np.concatenate([c + n_, (c - n_)[::-1]])]
def mask(w, h, polys, holes=()):
    im = Image.new('L', (w * S, h * S), 0); dr = ImageDraw.Draw(im)
    for p in polys: dr.polygon([(x * S, y * S) for x, y in p], fill=255)
    for p in holes: dr.polygon([(x * S, y * S) for x, y in p], fill=0)
    return im.resize((w, h), Image.LANCZOS)
def grow(m, r): return Image.fromarray(np.clip((np.asarray(m.filter(ImageFilter.GaussianBlur(r * .6)), float) - 20) * 6, 0, 255).astype('uint8'))
def blank(w, h): return np.zeros((h, w, 4), float)
def over(im, colour, m, k=1.0):  # colour: (r,g,b) or an array h,w,3
    a = np.asarray(m, float)[..., None] / 255 * k; c = np.broadcast_to(np.array(colour, float), im.shape[:2] + (3,))
    A = a + im[..., 3:] / 255 * (1 - a); rgb = (c * a + im[..., :3] * im[..., 3:] / 255 * (1 - a)) / np.maximum(A, 1e-6)
    return np.concatenate([rgb, A * 255], 2)
def ramp(w, h, stops, t):  # t: h,w from 0 to 1
    xs = [s[0] for s in stops]; return np.stack([np.interp(t, xs, [s[1][k] for s in stops]) for k in range(3)], 2)
def grid(w, h): y, x = np.mgrid[0:h, 0:w]; return x / w, y / h
def circle(x, y, r, ry=None, n=72): return [(x + r * math.cos(i * 2 * math.pi / n), y + (ry or r) * math.sin(i * 2 * math.pi / n)) for i in range(n)]
OUT = {}
def save(name, im): OUT[name] = Image.fromarray(np.clip(im, 0, 255).astype('uint8'), 'RGBA')
def white(name, w, h, polys, holes=()): save(name, over(blank(w, h), (255, 255, 255), mask(w, h, polys, holes)))

# ---- fire: the front to the right, tongues to the left, round where two of them part
def flames(w, h, tongues, seed, wave):
    r = random.Random(seed); n = len(tongues); band = h * .86 / n; top = h * .07; front = w * .985
    pts = [(front, h * .5), (front, h * .22), (w * .9, h * .03), (w * .72, h * .05)]
    y = top
    for i, (length, lift) in enumerate(tongues):
        tip = (w * (1 - length), top + band * (i + .5) + lift * h)
        root = w * (.72 if i == 0 else crotch)
        x0, y0 = pts[-1]
        s = wave * h * (1 if i % 2 else -1)
        L = x0 - tip[0]
        pts += [(x0 - L * .38, y0 + s * .5), (x0 - L * .62, tip[1] + s), tip]
        if i == n - 1:
            pts += [(tip[0] + L * .35, tip[1] + s * .9 + band * .35), (w * .62, h * .98), (w * .76, h * .95), (w * .92, h * .95), (front, h * .78), (front, h * .5)]
        else:
            crotch = .60 + r.uniform(-.09, .07)
            cy = top + band * (i + 1); g = band * .20
            a = (w * crotch, cy - g); b = (w * crotch, cy + g)
            pts += [(tip[0] + L * .35, tip[1] + s + band * .30), (a[0] - L * .30, a[1] + s * .25), a, (a[0] + g * 2.3, a[1]), (b[0] + g * 2.3, b[1]), b]
    return bez(pts, 40)
def fire(name, w, h, tongues, stops, edge, seed=1, wave=.10):
    p = flames(w - 24, h - 24, tongues, seed, wave); p = [(x + 12, y + 12) for x, y in p]; m = mask(w, h, [p]); x, y = grid(w, h)
    im = blank(w, h); im = over(im, edge, grow(m, 9)); im = over(im, ramp(w, h, stops, 1 - x), m)
    inner = Image.fromarray(np.clip(255 - (255 - np.asarray(m.filter(ImageFilter.GaussianBlur(13)), float)) * 2.1, 0, 255).astype('uint8'))
    im = over(im, ramp(w, h, [(0, stops[0][1]), (.55, stops[1][1]), (1, stops[-1][1])], np.clip((1 - x) * .75, 0, 1)) * .5 + 127, inner, .55)
    n = np.asarray(Image.fromarray(np.random.default_rng(seed).random((9, 9)).astype('float32')).resize((w, h), Image.BICUBIC))
    im[..., 3] *= np.clip((.93 + .10 * (n - .5) - x) / .34, 0, 1) ** .8; save(name, im)  # the front melts into the paint
T = [(.90, .07), (.70, .02), (.99, .02), (.74, -.02), (.96, -.01), (.66, -.02), (.88, -.07)]
hot = [(0, (255, 236, 90)), (.35, (255, 170, 20)), (.7, (238, 66, 16)), (1, (150, 12, 20))]
ice = [(0, (235, 252, 255)), (.35, (110, 220, 255)), (.7, (30, 120, 240)), (1, (20, 30, 130))]
acid = [(0, (245, 255, 150)), (.35, (150, 240, 40)), (.7, (30, 170, 60)), (1, (5, 70, 60))]
vio = [(0, (255, 220, 255)), (.35, (240, 110, 250)), (.7, (130, 40, 220)), (1, (45, 10, 110))]
fire('fx-chamas', 1024, 420, T, hot, (30, 6, 8)); fire('fx-chamas-azuis', 1024, 420, T, ice, (6, 12, 40))
fire('fx-chamas-verdes', 1024, 420, [(.9, .08), (.99, .0), (.66, 0), (.95, -.03), (.80, -.05)], acid, (4, 26, 14), 4)
fire('fx-chamas-roxas', 1024, 420, [(.9, .08), (.99, .0), (.66, 0), (.95, -.03), (.80, -.05)], vio, (24, 6, 44), 4)
fire('fx-chamas-longas', 1024, 220, [(.99, .10), (.76, .0), (.95, -.10)], hot, (30, 6, 8), 3, .13)

# ---- lightning
def bolt_line(a, b, r, rough, depth=7):
    pts = [np.array(a, float), np.array(b, float)]
    for _ in range(depth):
        out = [pts[0]]
        for p, q in zip(pts, pts[1:]):
            d = q - p; m = (p + q) / 2 + np.array([-d[1], d[0]]) * r.uniform(-rough, rough); out += [m, q]
        pts = out
    return pts
def lightning(name, w, h, core, mid, far, seed):
    r = random.Random(seed); im = Image.new('L', (w * 2, h * 2), 0); dr = ImageDraw.Draw(im)
    def go(a, b, width, level):
        p = bolt_line(a, b, r, .17)
        for i in range(len(p) - 1):
            k = 1 - i / len(p) * .85; dr.line([tuple(p[i] * 2), tuple(p[i + 1] * 2)], fill=255, width=max(2, int(width * 2 * k)))
        if level:
            for _ in range(4 if level == 2 else 2):
                at = p[r.randrange(len(p) // 8, len(p) * 3 // 4)]; L = w * (.26 if level == 2 else .12) * r.uniform(.6, 1.2); s = r.choice([-1, 1]) * r.uniform(.25, .8)
                go(at, (max(12, at[0] - L * math.cos(s)), min(h - 14, max(14, at[1] + L * math.sin(s)))), width * .5, level - 1)
    go((w * .985, h * .5), (w * .02, h * .46), 20, 2)
    m = im.resize((w, h), Image.LANCZOS); x, y = grid(w, h); fade = np.clip(np.minimum(np.minimum(x, 1 - x) * 14, np.minimum(y, 1 - y) * 7), 0, 1)
    g1 = np.clip(np.asarray(m.filter(ImageFilter.GaussianBlur(16)), float) * 3.0, 0, 255) * fade; g2 = np.clip(np.asarray(m.filter(ImageFilter.GaussianBlur(5)), float) * 2.4, 0, 255) * fade
    o = over(blank(w, h), far, g1, .75); o = over(o, mid, g2, .95); save(name, over(o, core, m))
lightning('fx-raio-azul', 1024, 400, (255, 255, 255), (90, 200, 255), (20, 70, 255), 11)
lightning('fx-raio-roxo', 1024, 400, (255, 245, 255), (215, 110, 255), (110, 20, 230), 23)
lightning('fx-raio-dourado', 1024, 400, (255, 255, 235), (255, 210, 60), (255, 110, 0), 37)

# ---- water, ink
def splash(name, w, h, seed, stops, edge, flat=False):
    r = random.Random(seed); cx, cy = w * .72, h * .52; polys = []; n = 34
    for i in range(n):
        a = i / n * 2 * math.pi + r.uniform(-.07, .07); left = max(0, -math.cos(a)); L = h * (.22 + .10 * r.random() + left ** 3 * 1.05 * r.uniform(.45, 1.1)); wd = h * r.uniform(.05, .10)
        e = (cx + L * math.cos(a), cy + L * math.sin(a) * .9); c = (cx, cy); q = (cx + L * .6 * math.cos(a), cy + L * .6 * math.sin(a) + r.uniform(-14, 14))
        d = np.array([-math.sin(a), math.cos(a)]); polys.append([c + d * wd * 1.3, np.array(q) + d * wd * .28, np.array(e) + d * wd * .2, np.array(e) - d * wd * .2, np.array(q) - d * wd * .28, c - d * wd * 1.3])
        polys.append(circle(*e, wd * r.uniform(.25, .62)))
        for _ in range(2):
            k = L * r.uniform(1.08, 1.5); s = wd * r.uniform(.07, .34); X, Y = cx + k * math.cos(a), cy + k * math.sin(a) * .9
            if 14 < X < w - 14 and 14 < Y < h - 14: polys.append(circle(X, Y, s * 1.35, s))
    polys.append(circle(cx, cy, h * .235, h * .215)); m = mask(w, h, polys); b = m.filter(ImageFilter.GaussianBlur(4)); m = Image.fromarray(np.clip((np.asarray(b, float) - 100) * 5, 0, 255).astype('uint8'))
    if flat: return save(name, over(blank(w, h), (255, 255, 255), m))
    x, y = grid(w, h); a = np.asarray(m.filter(ImageFilter.GaussianBlur(7)), float); gy, gx = np.gradient(a); shine = np.clip((gy * .8 + gx * .5) * 7, -110, 130)[..., None]
    o = over(blank(w, h), edge, grow(m, 5)); save(name, over(o, np.clip(ramp(w, h, stops, np.clip(1 - x, 0, 1)) + shine, 0, 255), m))
splash('fx-respingo-agua', 1024, 560, 5, [(0, (200, 245, 255)), (.4, (70, 180, 245)), (1, (15, 80, 200))], (8, 40, 110))
splash('fx-respingo-lava', 1024, 560, 9, [(0, (255, 235, 120)), (.4, (255, 130, 20)), (1, (190, 20, 10))], (60, 6, 4))
splash('fx-tinta', 1024, 560, 17, None, None, True)
def smoke():
    w, h = 1024, 420; r = np.random.default_rng(4); n = np.zeros((h, w))
    for k, amp in ((5, 1), (10, .55), (22, .3), (48, .16)):
        n += amp * np.asarray(Image.fromarray(r.random((max(2, k * h // w + 2), k)).astype('float32')).resize((w, h), Image.BICUBIC))
    n = (n - n.min()) / np.ptp(n); x, y = grid(w, h); body = np.clip(1 - np.abs(y - .5 - .1 * np.sin(x * 7)) / (.12 + .36 * (1 - x) ** .8), 0, 1) * np.clip(x * 5, 0, 1) * np.clip((1 - x) * 12, 0, 1)
    a = np.clip((body * 1.5 + n - .95) * 2.0, 0, 1) ** 1.2; o = blank(w, h); o[..., :3] = 255 - 70 * (1 - n[..., None]); o[..., 3] = a * 235; save('fx-fumaca', o)
smoke()

# ---- claws: torn metal
def claws():
    w, h = 760, 520; r = random.Random(3); im = blank(w, h); P = []
    for i in range(4):
        x = 90 + i * 150; c = [(x + 130, 24 + abs(i - 1.4) * 34), (x + 70, 170), (x + 30, 330), (x - 50, 496 - abs(i - 1.6) * 44)]
        p = np.array(blade(c, 62, .9, .4, 44)); p += np.array([[r.uniform(-5, 5), r.uniform(-3, 3)] for _ in p]); P.append([tuple(q) for q in p])
    m = mask(w, h, P); lip = grow(m, 11); a = np.asarray(lip.filter(ImageFilter.GaussianBlur(3)), float); gy, gx = np.gradient(a); s = np.clip(150 + (gx + gy) * 5, 60, 255)
    im = over(im, np.repeat(s[..., None], 3, 2), lip); im = over(im, (12, 13, 18), m); save('fx-garras', im)
claws()

# ---- shark mouth, with the eye
def mouth():
    w, h = 1024, 470; up = bez([(1000, 120), (800, 170), (420, 150), (40, 30)], 60); low = bez([(40, 30), (260, 330), (640, 470), (1000, 300)], 60); lips = up + low + [(1000, 120)]
    m = mask(w, h, [lips]); im = over(blank(w, h), (14, 14, 18), grow(m, 26)); im = over(im, (120, 10, 18), m); x, y = grid(w, h)
    im = over(im, ramp(w, h, [(0, (40, 2, 8)), (1, (190, 26, 30))], x), Image.fromarray(np.minimum(np.asarray(m), 255 - np.asarray(grow(Image.fromarray(255 - np.asarray(m)), 8)))))
    tongue = mask(w, h, [bez([(1000, 250), (800, 250), (560, 260), (430, 300), (640, 420), (860, 380), (1000, 300)], 40)]); im = over(im, (226, 82, 92), Image.fromarray(np.minimum(np.asarray(tongue), np.asarray(m)))); T = []
    def teeth(line, side, n):
        L = len(line)
        for i in range(n):
            a = line[int((i + .04) / n * (L - 1))]; b = line[int((i + .96) / n * (L - 1))]; mx, my = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2; k = i / n if side > 0 else 1 - i / n
            tall = (104 - 62 * abs(k * 1.5 - .45) ** 1.1); T.append(bez([a, (a[0] + (mx - a[0]) * .5, a[1] + side * tall * .42), (mx - 4, my + side * tall * .7), (mx - 12, my + side * tall), (mx + 6, my + side * tall * .7), (b[0] + (mx - b[0]) * .4, b[1] + side * tall * .42), b], 10))
    teeth(up, 1, 11); teeth(low, -1, 10); tm = mask(w, h, T); im = over(im, (14, 14, 18), grow(tm, 4)); im = over(im, ramp(w, h, [(0, (255, 255, 255)), (1, (214, 220, 226))], y), tm); save('tat-boca-tubarao', im)
    w, h = 420, 260; e = bez([(400, 150), (300, 20), (120, 10), (16, 60), (90, 210), (290, 250), (400, 150)], 40); m = mask(w, h, [e]); im = over(blank(w, h), (14, 14, 18), grow(m, 16)); im = over(im, (250, 248, 240), m)
    x, y = grid(w, h); d = np.hypot((x * w - 238), (y * h - 118)); im = over(im, ramp(w, h, [(0, (255, 210, 40)), (1, (220, 40, 10))], np.clip(d / 82, 0, 1)), Image.fromarray(np.minimum(np.asarray(m), np.asarray(mask(w, h, [circle(238, 118, 82)])))))
    im = over(im, (10, 10, 14), mask(w, h, [circle(238, 118, 20, 66)])); im = over(im, (255, 255, 255), mask(w, h, [circle(262, 84, 13)])); im = over(im, (14, 14, 18), mask(w, h, [bez([(412, 120), (300, 0), (120, -14), (4, 40), (120, 40), (300, 60), (412, 120)], 30)])); save('tat-olho-tubarao', im)
mouth()

# ---- tribal tattoos: blades with hooks
def flip(polys, h): return [[(x, h - y) for x, y in p] for p in polys]
def tribal1():
    B = [([(1000, 215), (760, 60), (420, 330), (20, 120)], 88), ([(930, 190), (720, 0), (520, 150), (300, 40)], 46), ([(780, 245), (600, 420), (360, 250), (120, 380)], 62), ([(620, 190), (540, 60), (380, 90), (210, 20)], 34),
         ([(560, 275), (430, 260), (300, 340), (330, 420)], 36), ([(900, 240), (820, 380), (650, 330), (560, 410)], 40), ([(330, 205), (230, 130), (160, 230), (60, 220)], 34), ([(420, 225), (330, 170), (260, 100), (90, 60)], 26)]
    return [blade(p, k) for p, k in B]
white('tat-tribal-lamina', 1024, 440, tribal1())
def tribal2():  # both sides alike, for a deck or a bow
    H = 560; B = [([(990, 280), (820, 130), (560, 270), (380, 60)], 74), ([(800, 215), (640, 60), (470, 100), (300, 14)], 40), ([(690, 225), (560, 330), (360, 160), (130, 190)], 58), ([(420, 185), (330, 90), (220, 120), (90, 70)], 36), ([(520, 235), (380, 270), (240, 220), (30, 268)], 30), ([(600, 180), (560, 90), (470, 60), (420, 10)], 24)]
    P = [blade(p, k) for p, k in B]; return P + flip(P, H)
white('tat-tribal-simetrico', 1024, 560, tribal2())
def tribal3():  # a wave of hooks
    P = []
    for i in range(6):
        x = 990 - i * 158; k = 1 - i * .09
        P += [blade([(x, 250), (x - 60 * k, 60), (x - 190 * k, 40), (x - 215 * k, 170)], 58 * k), blade([(x - 30, 255), (x - 120 * k, 330), (x - 210 * k, 300), (x - 250 * k, 235)], 34 * k), blade([(x - 215 * k, 170), (x - 215 * k, 120), (x - 170 * k, 110), (x - 150 * k, 150)], 20 * k)]
    P.append(blade([(1010, 270), (700, 230), (350, 320), (10, 230)], 40)); return P
white('tat-tribal-onda', 1024, 340, tribal3())
def tribal_sun():
    P = []; c = 300
    for i in range(12):
        a = i * math.pi / 6; R = lambda r, d: (c + r * math.cos(a + d), c + r * math.sin(a + d))
        P += [blade([R(150, 0), R(210, .05), R(250, .22), R(290, .10)], 48, .7, .3), blade([R(150, .26), R(185, .28), R(205, .36), R(222, .26)], 24, .7, .3)]
    P.append(circle(c, c, 140)); H = [circle(c, c, 118)]; m = mask(600, 600, P, H); im = over(blank(600, 600), (255, 255, 255), m)
    Q = [blade([(c + 84 * math.cos(b), c + 84 * math.sin(b)), (c + 120 * math.cos(b + .9), c + 120 * math.sin(b + .9)), (c + 60 * math.cos(b + 1.7), c + 60 * math.sin(b + 1.7)), (c + 8 * math.cos(b + 2), c + 8 * math.sin(b + 2))], 44) for b in (0, 2.094, 4.189)]
    save('tat-sol-maori', over(im, (255, 255, 255), mask(600, 600, Q)))
tribal_sun()
def wing():
    P = []
    for row, (n, L, W, dy) in enumerate(((9, 700, 74, 0), (8, 470, 62, 34), (6, 280, 52, 62))):
        for i in range(n):
            t = i / (n - 1); a = math.radians(-34 + 58 * t); l = L * (1 - .42 * t ** 1.4); x0, y0 = 960 - 90 * t - row * 14, 250 + dy * .3 + t * 86
            e = (x0 - l * math.cos(a) * 1.18, y0 + l * math.sin(a) * .78); q = (x0 - l * .5, y0 + l * .5 * math.sin(a) - 46 * (1 - t)); P.append((row, blade([(x0, y0), (x0 - l * .2, y0 - 40 * (1 - t)), q, e], W * (1 - .25 * t), .55, .55)))
    w, h = 1024, 520; im = blank(w, h)
    for row, p in P:
        m = mask(w, h, [p]); im = over(im, (16, 18, 24), grow(m, 4)); im = over(im, (255 - row * 14,) * 3, m)
    save('tat-asa', im)
wing()
def wave_tattoo():
    w, h = 1024, 420; P = []; F = []
    for i, (x, k) in enumerate(((760, 1.0), (450, .8), (190, .62))):
        for j in range(4): P.append(blade([(x + 260 * k, 400), (x + 190 * k, (110 + j * 58) * 1.0 + (1 - k) * 170), (x - 40 * k + j * 12, 20 + j * 50 + (1 - k) * 190), (x - 120 * k + j * 30 * k, 180 + j * 26 + (1 - k) * 110)], (60 - j * 9) * k, .7, .4))
        for j in range(7):
            a = j / 6; F.append(circle(x - 120 * k + 60 * k * math.sin(a * 3), 170 + (1 - k) * 118 + a * 66 * k, (17 - 7 * abs(a - .4)) * k))
    m = mask(w, h, P); im = over(blank(w, h), (8, 30, 70), grow(m, 7)); x, y = grid(w, h); im = over(im, ramp(w, h, [(0, (190, 240, 255)), (.4, (50, 150, 225)), (1, (14, 60, 150))], y), m); f = mask(w, h, F); im = over(im, (8, 30, 70), grow(f, 5)); save('tat-onda', over(im, (255, 255, 255), f))
wave_tattoo()
def scales():
    w, h = 1024, 420; im = blank(w, h); x, y = grid(w, h)
    for r in range(9, -1, -1):
        for c in range(-1, 18):
            cx = c * 66 + (r % 2) * 33; cy = r * 46 + 14; f = 1 - cx / w; k = np.clip(min((cx - 20) / 300, 1), 0, 1); lim = .5 - .42 * (cx / w); 
            if abs(cy / h - .5) > .08 + .42 * max(cx / w, 0) ** .7: continue
            m = mask(w, h, [bez([(cx + 33, cy - 34), (cx - 10, cy - 34), (cx - 46, cy - 10), (cx - 48, cy + 0), (cx - 46, cy + 10), (cx - 10, cy + 34), (cx + 33, cy + 34)], 10)]); im = over(im, (10, 16, 20), grow(m, 3)); base = np.array((30, 200, 160)) * (1 - f) + np.array((20, 60, 140)) * f; im = over(im, np.clip(base * (1.25 - .7 * np.abs(y * h - cy)[..., None] / 34), 0, 255), m)
    im[..., 3] *= np.clip(np.minimum(x * 4, (1 - x) * 3), 0, 1); save('tat-escamas', im)
scales()

# ---- symbols
def skull():
    w, h = 460, 520; c = 230
    head = bez([(c, 20), (60, 14), (8, 170), (44, 268), (56, 330), (96, 330), (112, 350), (112, 420), (120, 470), (150, 490), (180, 504), (c, 504), (c, 504), (c, 504), (280, 504), (310, 490), (340, 470), (348, 420), (348, 350), (364, 330), (404, 330), (416, 268), (452, 170), (400, 14), (c, 20)], 24)
    eye = bez([(200, 262), (190, 196), (110, 190), (84, 232), (76, 300), (150, 330), (186, 304), (200, 290), (202, 276), (200, 262)], 16); H = [eye, [(460 - x, y) for x, y in eye], bez([(c, 300), (212, 330), (200, 360), (206, 372), (216, 376), (224, 366), (c, 360), (236, 366), (244, 376), (254, 372), (260, 360), (248, 330), (c, 300)], 12)]
    for i in range(6): x = 142 + i * 35; H.append([(x - 3, 412), (x + 3, 412), (x + 4, 494), (x - 4, 494)])
    H.append([(120, 446), (340, 446), (340, 453), (120, 453)]); m = mask(w, h, [head], H); full = mask(w, h, [head]); im = over(blank(w, h), (14, 14, 18), grow(full, 12)); y = grid(w, h)[1]; x = grid(w, h)[0]
    save('sym-caveira', over(im, ramp(w, h, [(0, (255, 255, 255)), (1, (176, 184, 194))], np.clip(np.hypot(x - .42, y - .28) * 1.3, 0, 1)), m))
skull()
def star(cx, cy, r, inner=.382, n=5, turn=-90): return [(cx + (r if i % 2 == 0 else r * inner) * math.cos(math.radians(turn + i * 180 / n)), cy + (r if i % 2 == 0 else r * inner) * math.sin(math.radians(turn + i * 180 / n))) for i in range(2 * n)]
def compass():
    c = 256; im = over(blank(512, 512), (255, 255, 255), mask(512, 512, [circle(c, c, 200)], [circle(c, c, 186)])); im = over(im, (255, 255, 255), mask(512, 512, [circle(c, c, 150)], [circle(c, c, 145)]))
    im = over(im, (210, 216, 226), mask(512, 512, [star(c, c, 176, .22, 4, -45)])); im = over(im, (16, 18, 26), grow(mask(512, 512, [star(c, c, 246, .2, 4)]), 5)); im = over(im, (255, 255, 255), mask(512, 512, [star(c, c, 246, .2, 4)]))
    D = []
    for i in range(4):
        a = math.radians(i * 90 - 90); D.append([(c, c), (c + 246 * math.cos(a), c + 246 * math.sin(a)), (c + 49 * math.cos(a + math.pi / 4), c + 49 * math.sin(a + math.pi / 4))])
    save('sym-rosa-dos-ventos', over(im, (40, 48, 66), mask(512, 512, D)))
compass()
def anchor():
    w = h = 512; c = 256; ring = [circle(c, 74, 50)], [circle(c, 74, 27)]; shaft = [(c - 17, 116), (c + 17, 116), (c + 22, 440), (c - 22, 440)]; bar = [(150, 158), (362, 158), (362, 188), (150, 188)]
    arm = blade([(60, 300), (80, 480), (432, 480), (452, 300)], 74, .45, .5); tips = [[(24, 330), (66, 238), (118, 318), (74, 322)], [(488, 330), (446, 238), (394, 318), (438, 322)]]; white('sym-ancora', w, h, [*ring[0], shaft, bar, arm, circle(150, 173, 18), circle(362, 173, 18), *tips], ring[1])
anchor()
def trident():
    w, h = 340, 640; c = 170; side = bez([(c - 14, 330), (60, 330), (26, 250), (34, 60), (56, 110), (78, 150), (92, 158), (70, 160), (66, 170), (72, 230), (80, 280), (120, 290), (c - 14, 290)], 14)
    white('sym-tridente', w, h, [[(c - 13, 120), (c + 13, 120), (c + 12, 620), (c, 636), (c - 12, 620)], [(c, 8), (c + 40, 140), (c + 13, 122), (c - 13, 122), (c - 40, 140)], side, [(w - x, y) for x, y in side], [(c - 46, 352), (c + 46, 352), (c + 36, 376), (c - 36, 376)]])
trident()
def shark():
    w, h = 1024, 420; body = bez([(1010, 214), (900, 120), (740, 108), (640, 112), (600, 40), (540, 14), (500, 10), (520, 50), (520, 90), (510, 124), (380, 140), (250, 170), (170, 188), (120, 130), (70, 80), (16, 52), (50, 130), (70, 190), (96, 222), (70, 250), (50, 300), (40, 352), (90, 310), (140, 270), (186, 250), (280, 270), (360, 288), (470, 296), (440, 330), (410, 370), (400, 410), (490, 390), (580, 340), (640, 292), (780, 286), (920, 262), (1010, 214)], 20)
    H = [circle(900, 178, 9), bez([(985, 236), (930, 232), (890, 236), (860, 262), (900, 246), (940, 246), (985, 236)], 12)] + [blade([(748 - i * 24, 160), (738 - i * 24, 190), (738 - i * 24, 216), (752 - i * 24, 244)], 8) for i in range(5)]; white('sym-tubarao', w, h, [body], H)
shark()
white('sym-estrela', 400, 400, [star(200, 212, 192)]); white('sym-raio', 300, 420, [[(200, 8), (40, 232), (138, 232), (84, 412), (264, 164), (160, 164), (240, 8)]])
def stripes():
    w, h = 1024, 200; white('sym-faixas', w, h, [[(1000, 30), (1015, 90), (10, 78), (60, 60)], [(1015, 104), (1000, 132), (90, 104), (10, 92)], [(1000, 146), (985, 166), (260, 122), (160, 112)]])
    white('sym-xadrez', 1024, 256, [[(x * 64 - y * 10 + 30, y * 64), ((x + 1) * 64 - y * 10 + 30, y * 64), ((x + 1) * 64 - (y + 1) * 10 + 30, (y + 1) * 64), (x * 64 - (y + 1) * 10 + 30, (y + 1) * 64)] for y in range(4) for x in range(15) if (x + y) % 2 == 0])
    white('sym-divisas', 640, 240, [[(x, 10), (x + 80, 10), (x + 170, 120), (x + 80, 230), (x, 230), (x + 90, 120)] for x in (20, 170, 320, 450)])
stripes()
white('sym-coroa', 512, 340, [bez([(60, 320), (60, 320), (30, 100), (20, 90), (90, 170), (130, 180), (150, 180), (190, 130), (230, 60), (256, 10), (282, 60), (322, 130), (362, 180), (382, 180), (422, 170), (492, 90), (482, 100), (452, 320), (452, 320), (452, 320), (60, 320), (60, 320)], 12), circle(20, 84, 18), circle(492, 84, 18), circle(256, 18, 17)], [[(64, 268), (448, 268), (447, 280), (65, 280)]])

# ---- flags, 600 wide, on a brushed shape like the paint of a hull
def cloth(w, h, seed):  # strokes that end ragged
    r = random.Random(seed); P = []; n = 13
    for i in range(n):
        y = h * (i + .5) / n; a = 26 + r.uniform(0, 46); b = w - 26 - r.uniform(0, 46); t = h / n * .78; P.append([(a - 12, y - t * .3), (a + 10, y - t), (b - 8, y - t), (b + 14, y + t * .2), (b - 6, y + t), (a + 6, y + t)])
        for x, s in ((a, -1), (b, 1)):
            for _ in range(5): yy = y + r.uniform(-t, t); P.append(blade([(x - s * 20, yy), (x, yy), (x + s * 10, yy + r.uniform(-2, 2)), (x + s * r.uniform(10, 40), yy + r.uniform(-3, 3))], r.uniform(3, 8), .5, .2, 10))
    return mask(w, h, P)
def flag(code, ratio, paint):
    w = 600; h = round(w * ratio / 2) * 2; im = Image.new('RGB', (w * S, h * S), (255, 255, 255)); d = ImageDraw.Draw(im)
    def poly(c, p): d.polygon([(x * w * S, y * h * S) for x, y in p], fill=c)
    def rect(c, x0, y0, x1, y1): d.rectangle([round(x0 * w * S), round(y0 * h * S), round(x1 * w * S) - 1, round(y1 * h * S) - 1], fill=c)
    def disc(c, x, y, r): d.ellipse([(x * w - r * h) * S, (y * h - r * h) * S, (x * w + r * h) * S, (y * h + r * h) * S], fill=c)
    def stars(c, x, y, r, turn=-90, n=5, inner=.382): d.polygon([(a * S, b * S) for a, b in star(x * w, y * h, r * h, inner, n, turn)], fill=c)
    paint(poly, rect, disc, stars, d, w, h); f = np.asarray(im.resize((w, h), Image.LANCZOS), float); x, y = grid(w, h)
    f = f * (1 + .10 * np.sin(x * 11 + y * 1.5))[..., None]; r = np.random.default_rng(abs(hash(code)) % 1 + sum(map(ord, code))); n = np.asarray(Image.fromarray(r.random((h, 14)).astype('float32')).resize((w, h), Image.BICUBIC)); f = np.clip(f * (.93 + .12 * n[..., None]), 0, 255)
    m = np.asarray(cloth(w, h, sum(map(ord, code))), float); o = blank(w, h); save('flag-' + code, over(o, f, m))
def bands(cols, up=False, parts=None):
    parts = parts or [1] * len(cols); tot = sum(parts)
    def p(poly, rect, disc, stars, d, w, h):
        at = 0
        for c, k in zip(cols, parts): (rect(c, 0, at / tot, 1, (at + k) / tot) if not up else rect(c, at / tot, 0, (at + k) / tot, 1)); at += k
    return p
def cross(bg, c, inner=None, x=.36, t=.125):
    def p(poly, rect, disc, stars, d, w, h):
        k = t * h / w; rect(bg, 0, 0, 1, 1); rect(c, 0, .5 - t, 1, .5 + t); rect(c, x - k, 0, x + k, 1)
        if inner: rect(inner, 0, .5 - t / 2, 1, .5 + t / 2); rect(inner, x - k / 2, 0, x + k / 2, 1)
    return p
R_, W_, B_ = (206, 17, 38), (255, 255, 255), (0, 40, 104)
def jack(poly, rect, disc, stars, d, w, h, x1=1.0, y1=1.0):  # the union of the United Kingdom in the corner 0..x1, 0..y1
    W, H = round(w * S * x1), round(h * S * y1); im = Image.new('RGB', (W, H), (1, 33, 105)); e = ImageDraw.Draw(im); u = H / 30; L = math.hypot(W, H); nx, ny = H / L, W / L
    def diag(c, a, b, t0, t1): dx, dy = b[0] - a[0], b[1] - a[1]; k = math.hypot(dx, dy); px, py = -dy / k, dx / k; e.polygon([(a[0] + px * t0, a[1] + py * t0), (b[0] + px * t0, b[1] + py * t0), (b[0] + px * t1, b[1] + py * t1), (a[0] + px * t1, a[1] + py * t1)], fill=c)
    C = (W / 2, H / 2)
    for p in ((0, 0), (W, 0), (0, H), (W, H)): diag((255, 255, 255), C, p, -3 * u, 3 * u)
    for p in ((0, 0), (W, 0), (0, H), (W, H)): diag((200, 16, 46), C, p, 0, 2 * u)
    e.rectangle([W / 2 - 5 * u, 0, W / 2 + 5 * u, H], fill=(255, 255, 255)); e.rectangle([0, H / 2 - 5 * u, W, H / 2 + 5 * u], fill=(255, 255, 255)); e.rectangle([W / 2 - 3 * u, 0, W / 2 + 3 * u, H], fill=(200, 16, 46)); e.rectangle([0, H / 2 - 3 * u, W, H / 2 + 3 * u], fill=(200, 16, 46)); d._image.paste(im, (0, 0))
def brazil(poly, rect, disc, stars, d, w, h):
    rect((0, 151, 57), 0, 0, 1, 1); m = .085; poly((254, 221, 0), [(m, .5), (.5, m * w / h), (1 - m, .5), (.5, 1 - m * w / h)]); disc((1, 33, 105), .5, .5, .25)
    r = .25 * h; cx, cy = w / 2, h / 2; band = Image.new('L', d._image.size, 0); b = ImageDraw.Draw(band); X, Y = cx - r * 1.14, cy + r * 2.0 * .985
    for R, c in ((r * 2.43, 255), (r * 2.14, 0)): b.ellipse([(X - R) * S, (cy + r * 2.0 - R) * S, (X + R) * S, (cy + r * 2.0 + R) * S], fill=c)
    dm = Image.new('L', d._image.size, 0); ImageDraw.Draw(dm).ellipse([(cx - r) * S, (cy - r) * S, (cx + r) * S, (cy + r) * S], fill=255); d._image.paste((255, 255, 255), (0, 0), Image.fromarray(np.minimum(np.asarray(band), np.asarray(dm))))
    for x, y, k in ((.12, -.36, .05), (-.62, .10, .05), (-.40, .24, .035), (-.72, .32, .04), (-.50, .42, .045), (-.30, .52, .04), (-.05, .40, .05), (-.02, .74, .055), (.12, .56, .04), (-.10, .58, .035), (.02, .92, .03), (.38, .40, .045), (.52, .30, .05), (.62, .46, .04), (.48, .56, .045), (.60, .60, .04), (.34, .68, .04), (.44, .74, .04), (.74, .30, .035), (.26, .30, .04)): stars((255, 255, 255), .5 + x * r / w, .5 + y * r / h, k * r / h * 1.5)
def usa(poly, rect, disc, stars, d, w, h):
    for i in range(13): rect((178, 34, 52) if i % 2 == 0 else W_, 0, i / 13, 1, (i + 1) / 13)
    X = .4; rect((60, 59, 110), 0, 0, X, 7 / 13)
    for r in range(9):
        for c in range(6 if r % 2 == 0 else 5): stars(W_, X * (2 * c + 1 + r % 2) / 12, 7 / 13 * (r + 1) / 10, .0308)
def china(poly, rect, disc, stars, d, w, h):
    rect((222, 41, 16), 0, 0, 1, 1); Y = (255, 222, 0); stars(Y, 5 / 30, 5 / 20, .15)
    for x, y in ((10, 2), (12, 4), (12, 7), (10, 9)): stars(Y, x / 30, y / 20, .05, math.degrees(math.atan2(5 - y, 5 - x)))
def chile(poly, rect, disc, stars, d, w, h): rect(W_, 0, 0, 1, .5); rect((213, 43, 30), 0, .5, 1, 1); rect((0, 57, 166), 0, 0, 1 / 3, .5); stars(W_, 1 / 6, .25, .125)
def argentina(poly, rect, disc, stars, d, w, h):
    bands([(116, 172, 223), W_, (116, 172, 223)])(poly, rect, disc, stars, d, w, h); stars((246, 180, 14), .5, .5, .145, -90, 16, .62); disc((246, 180, 14), .5, .5, .085); disc((255, 200, 60), .5, .5, .07)
def uruguay(poly, rect, disc, stars, d, w, h):
    for i in range(9): rect((0, 56, 168) if i % 2 else W_, 0, i / 9, 1, (i + 1) / 9)
    rect(W_, 0, 0, 1 / 3, 5 / 9); stars((252, 209, 22), 1 / 6, 5 / 18, .2, -90, 16, .6); disc((252, 209, 22), 1 / 6, 5 / 18, .11)
def paraguay(poly, rect, disc, stars, d, w, h): bands([(213, 43, 30), W_, (0, 56, 168)])(poly, rect, disc, stars, d, w, h); disc((0, 122, 61), .5, .5, .12); disc(W_, .5, .5, .10); stars((254, 209, 0), .5, .5, .06)
def canada(poly, rect, disc, stars, d, w, h):
    rect((216, 6, 33), 0, 0, .25, 1); rect((216, 6, 33), .75, 0, 1, 1)
    leaf = [(0, -1), (.13, -.74), (.21, -.70), (.36, -.78), (.27, -.33), (.33, -.29), (.52, -.50), (.57, -.38), (.62, -.36), (.85, -.41), (.77, -.13), (.80, -.05), (.90, 0), (.50, .32), (.48, .38), (.53, .52), (.10, .45), (.035, .50), (.05, .98)]
    k = .40; P = [(x * k * h / w, y * k) for x, y in leaf]; poly((216, 6, 33), [(.5 + x, .5 + y) for x, y in P] + [(.5 - x, .5 + y) for x, y in P[::-1]])
def portugal(poly, rect, disc, stars, d, w, h):
    rect((4, 106, 56), 0, 0, .4, 1); rect((218, 41, 28), .4, 0, 1, 1); disc((255, 233, 0), .4, .5, .25); disc((150, 130, 0), .4, .5, .215); disc((255, 233, 0), .4, .5, .20); a = .15 * h / w
    def shield(c, k): poly(c, [(.4 - a * k, .5 - .17 * k), (.4 + a * k, .5 - .17 * k), (.4 + a * k, .5 + .05 * k), (.4 + a * .7 * k, .5 + .14 * k), (.4, .5 + .19 * k), (.4 - a * .7 * k, .5 + .14 * k), (.4 - a * k, .5 + .05 * k)])
    shield((218, 41, 28), 1); shield(W_, .66)
    for x, y in ((0, -.05), (0, .02), (0, .09), (-.055, .02), (.055, .02)): rect((0, 51, 153), .4 + x * h / w - .012, .5 + y - .026, .4 + x * h / w + .012, .5 + y + .026)
def korea(poly, rect, disc, stars, d, w, h):
    c = (w / 2 * S, h / 2 * S); r = h / 4 * S; a = math.degrees(math.atan2(2, 3)); im = d._image; q = Image.new('RGB', im.size, W_); e = ImageDraw.Draw(q); box = [c[0] - r, c[1] - r, c[0] + r, c[1] + r]; e.pieslice(box, 180, 360, fill=(205, 46, 58)); e.pieslice(box, 0, 180, fill=(0, 71, 160)); e.ellipse([c[0] - r, c[1] - r / 2, c[0], c[1] + r / 2], fill=(205, 46, 58)); e.ellipse([c[0], c[1] - r / 2, c[0] + r, c[1] + r / 2], fill=(0, 71, 160)); im.paste(q.rotate(-a, Image.BICUBIC, center=c, fillcolor=W_))
    for sx, sy, bars in ((-1, -1, (1, 1, 1)), (1, 1, (0, 0, 0)), (1, -1, (0, 1, 0)), (-1, 1, (1, 0, 1))):
        ux, uy = np.array((sx * 3, sy * 2)) / math.sqrt(13); vx, vy = -uy, ux; D = h * 23 / 48
        for i, whole in enumerate(bars):
            m = D + (i - 1) * h / 16; hw = h / 48; L = h / 8
            for s0, s1 in (((-L, L),) if whole else ((-L, -h / 96), (h / 96, L))): d.polygon([((w / 2 + ux * p + vx * s) * S, (h / 2 + uy * p + vy * s) * S) for p, s in ((m - hw, s0), (m + hw, s0), (m + hw, s1), (m - hw, s1))], fill=(0, 0, 0))
def turkey(poly, rect, disc, stars, d, w, h): rect((227, 10, 23), 0, 0, 1, 1); disc(W_, 1 / 3, .5, .25); disc((227, 10, 23), 1 / 3 + .0625 * h / w, .5, .2); stars(W_, .485, .5, .125, 180)
def greece(poly, rect, disc, stars, d, w, h):
    B = (13, 94, 175)
    for i in range(9): rect(B if i % 2 == 0 else W_, 0, i / 9, 1, (i + 1) / 9)
    k = 5 / 9 * h / w; rect(B, 0, 0, k, 5 / 9); rect(W_, 0, 2 / 9, k, 3 / 9); rect(W_, 2 / 9 * h / w, 0, 3 / 9 * h / w, 5 / 9)
def south_africa(poly, rect, disc, stars, d, w, h):
    q = h / w; rect((224, 60, 49), 0, 0, 1, 1 / 3); rect(W_, 0, 1 / 3, 1, 2 / 3); rect((0, 20, 137), 0, 2 / 3, 1, 1); G = (0, 119, 73)
    def band(c, t): poly(c, [(0, -.0 - t + .0), (0, t * 1.2), (.5 * q, .5 + t * .0 + .0), (0, 1 - t * 1.2), (0, 1 + t)]); 
    d.line([(0, 0), (.5 * h * S, .5 * h * S), (0, h * S)], fill=W_, width=int(h * S / 3)); rect(G, .3 * q, .4, 1, .6); d.line([(-h * .1 * S, -h * .1 * S), (.5 * h * S, .5 * h * S), (-h * .1 * S, h * 1.1 * S)], fill=G, width=int(h * S / 5)); poly((255, 184, 28), [(0, .10), (.44 * q, .5), (0, .90)]); poly((0, 0, 0), [(0, .18), (.36 * q, .5), (0, .82)])
def australia(poly, rect, disc, stars, d, w, h):
    rect((1, 33, 105), 0, 0, 1, 1); jack(poly, rect, disc, stars, d, w, h, .5, .5); stars(W_, .25, .75, .15, -90, 7, .45)
    for x, y in ((.75, 5 / 6), (.625, 27 / 60), (.75, 1 / 6), (.861, 74 / 200)): stars(W_, x, y, 1 / 14, -90, 7, .45)
    stars(W_, .8, .5417, 1 / 24)
def india(poly, rect, disc, stars, d, w, h):
    bands([(255, 153, 51), W_, (19, 136, 8)])(poly, rect, disc, stars, d, w, h); disc((0, 0, 128), .5, .5, .135); disc(W_, .5, .5, .118); disc((0, 0, 128), .5, .5, .025)
    for i in range(24): a = i * math.pi / 12; d.line([(w * S / 2, h * S / 2), (w * S / 2 + .12 * h * S * math.cos(a), h * S / 2 + .12 * h * S * math.sin(a))], fill=(0, 0, 128), width=S + 1)
def jamaica(poly, rect, disc, stars, d, w, h): rect((0, 155, 58), 0, 0, 1, 1); poly((0, 0, 0), [(0, 0), (.5, .5), (0, 1)]); poly((0, 0, 0), [(1, 0), (.5, .5), (1, 1)]); [d.line([(0, a * h * S), (w * S, (1 - a) * h * S)], fill=(254, 209, 0), width=int(h * S / 6)) for a in (0, 1)]
def czech(poly, rect, disc, stars, d, w, h): rect(W_, 0, 0, 1, .5); rect((215, 20, 26), 0, .5, 1, 1); poly((17, 69, 126), [(0, 0), (.5, .5), (0, 1)])
def cape_verde(poly, rect, disc, stars, d, w, h):
    rect((0, 56, 147), 0, 0, 1, 1); rect(W_, 0, .5, 1, .75); rect((207, 32, 39), 0, 7 / 12, 1, 8 / 12)
    for i in range(10): a = math.radians(-90 + i * 36); stars((247, 209, 22), .375 + .25 * h / w * math.cos(a), .625 + .25 * math.sin(a), .05)
def swiss(poly, rect, disc, stars, d, w, h): rect((218, 41, 28), 0, 0, 1, 1); q = h / w; rect(W_, .5 - .3 * q, .4, .5 + .3 * q, .6); rect(W_, .5 - .1 * q, .2, .5 + .1 * q, .8)
def israel(poly, rect, disc, stars, d, w, h):
    B = (0, 56, 184); rect(B, 0, .10, 1, .25); rect(B, 0, .75, 1, .90)
    for t in (-90, 90): p = [(w / 2 + .19 * h * math.cos(math.radians(t + i * 120)), h / 2 + .19 * h * math.sin(math.radians(t + i * 120))) for i in range(4)]; d.line([(x * S, y * S) for x, y in p + p[1:2]], fill=B, width=int(.034 * h * S), joint='curve')
for code, ratio, how in (('br', .7, brazil), ('pt', .667, portugal), ('ar', .625, argentina), ('uy', .667, uruguay), ('py', .6, paraguay), ('cl', .667, chile), ('co', .667, bands([(252, 209, 22), (0, 56, 147), R_], parts=[2, 1, 1])), ('pe', .667, bands([(217, 16, 35), W_, (217, 16, 35)], True)),
    ('us', .58, usa), ('ca', .5, canada), ('jm', .5, jamaica), ('gb', .5, jack), ('ie', .5, bands([(22, 155, 98), W_, (255, 136, 62)], True)), ('fr', .667, bands([(0, 35, 149), W_, (237, 41, 57)], True)), ('es', .667, bands([(170, 21, 27), (241, 191, 0), (170, 21, 27)], parts=[1, 2, 1])),
    ('it', .667, bands([(0, 146, 70), W_, (206, 43, 55)], True)), ('de', .6, bands([(0, 0, 0), (221, 0, 0), (255, 206, 0)])), ('nl', .667, bands([(174, 28, 40), W_, (33, 70, 139)])), ('be', .72, bands([(0, 0, 0), (250, 224, 66), (237, 41, 57)], True)), ('ch', .8, swiss), ('at', .667, bands([(237, 41, 57), W_, (237, 41, 57)])),
    ('se', .625, cross((0, 106, 167), (254, 204, 0), t=.1)), ('no', .727, cross((186, 12, 47), W_, (0, 32, 91))), ('dk', .757, cross((198, 12, 48), W_, t=.07)), ('fi', .611, cross(W_, (0, 53, 128), t=.136)), ('pl', .625, bands([W_, (220, 20, 60)])), ('cz', .667, czech), ('ua', .667, bands([(0, 87, 183), (255, 221, 0)])), ('gr', .667, greece), ('tr', .667, turkey),
    ('jp', .667, lambda p, r, disc, s, d, w, h: disc((188, 0, 45), .5, .5, .3)), ('kr', .667, korea), ('cn', .667, china), ('in', .667, india), ('au', .5, australia), ('za', .667, south_africa), ('ng', .5, bands([(0, 135, 81), W_, (0, 135, 81)], True)), ('cv', .588, cape_verde), ('il', .727, israel), ('ru', .667, bands([W_, (0, 57, 166), (213, 43, 30)]))): flag(code, ratio, how)

if __name__ == '__main__':
    out = sys.argv[1]; os.makedirs(out, exist_ok=True); total = 0
    for name, im in OUT.items():
        a = np.asarray(im).copy(); a[a[..., 3] < 3] = (0, 0, 0, 0); im = OUT[name] = Image.fromarray(a, 'RGBA'); f = os.path.join(out, name + '.png'); im.save(f, optimize=True); total += os.path.getsize(f)
    print(len(OUT), 'stickers,', total // 1024, 'KB')
    if len(sys.argv) > 2:
        cols = 7; cw, ch = 226, 140; page = Image.new('RGB', (cols * cw, ch * -(-len(OUT) // cols)), (52, 92, 140))
        for i, (n, im) in enumerate(OUT.items()): t = im.copy(); t.thumbnail((cw - 14, ch - 14)); page.paste(t, (i % cols * cw + (cw - t.width) // 2, i // cols * ch + (ch - t.height) // 2), t)
        page.save(sys.argv[2])
