"""Generates every texture, model and sound HARDLINE uses. Nothing comes from Quake III's data."""
import math, os, struct, wave
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
import ui_art

rng = np.random.default_rng(7)
ROOT = ''

def path(p):
    full = os.path.join(ROOT, p)
    os.makedirs(os.path.dirname(full), exist_ok=True)
    return full

def save(name, arr):
    arr = np.clip(arr, 0, 255).astype(np.uint8)
    im = Image.fromarray(arr, 'RGBA' if arr.shape[2] == 4 else 'RGB')
    # the engine finds name.jpg / name.png when asked for name.tga
    if name.startswith(('textures/', 'env/')):
        if arr.shape[2] == 3 and not name.endswith('_n'):
            im.save(path(name + '.jpg'), quality=92)
        else:
            im.save(path(name + '.png'), optimize=True)
    else:
        im.save(path(name + '.tga'))

# ---------------------------------------------------------------- noise
def noise(size, cells):
    """tileable value noise in 0..1"""
    g = rng.random((cells, cells))
    t = np.arange(size) * cells / size
    i = t.astype(int)
    f = t - i
    f = f * f * (3 - 2 * f)
    a = g[np.ix_(i % cells, i % cells)]
    b = g[np.ix_(i % cells, (i + 1) % cells)]
    c = g[np.ix_((i + 1) % cells, i % cells)]
    d = g[np.ix_((i + 1) % cells, (i + 1) % cells)]
    return (a * (1 - f) + b * f) * (1 - f[:, None]) + (c * (1 - f) + d * f) * f[:, None]

def fbm(size, cells, octaves=4, gain=0.55):
    out = np.zeros((size, size)); amp = 1; tot = 0
    for o in range(octaves):
        out += noise(size, cells << o) * amp; tot += amp; amp *= gain
    return out / tot

def solid(size, color, var=18, cells=8, grain=8):
    n = fbm(size, cells, 5) - 0.5
    img = np.array(color, float)[None, None, :] + (n * var * 2)[:, :, None]
    img += (rng.random((size, size)) - 0.5)[:, :, None] * grain
    return img

# ---------------------------------------------------------------- textures
def blur(a, r):
    """wrap-around box blur, three passes"""
    for _ in range(3):
        for ax in (0, 1):
            c = np.cumsum(np.concatenate([a.take(range(-r - 1, 0), ax), a, a.take(range(0, r), ax)], ax), ax)
            n = a.shape[ax]
            a = (c.take(range(2 * r + 1, 2 * r + 1 + n), ax) - c.take(range(0, n), ax)) / (2 * r + 1)
    return a

def normal_map(height, strength):
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * strength
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * strength
    n = np.stack((-dx, -dy, np.ones_like(height)), -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n * 127.5 + 127.5

def material(name, col, height, spec=0.08, gloss=0.25, bump=2.0):
    """diffuse + _n (normal) + _s (specular colour, gloss in alpha) for the GL2 renderer"""
    cavity = np.clip((height - blur(height, 6)) * 0.35, -0.28, 0.16)
    save(name, col * (1 + cavity)[..., None])
    save(name + '_n', normal_map(height, bump))
    sp = np.zeros(height.shape + (4,))
    sp[..., :3] = np.asarray(spec * np.ones_like(height))[..., None] * 255
    sp[..., 3] = np.asarray(gloss * np.ones_like(height)) * 255
    save(name + '_s', sp)

def tint(size, color):
    return np.ones((size, size, 3)) * np.array(color, float)

def mix(a, b, m):
    m = np.clip(m, 0, 1)[..., None]
    return a * (1 - m) + np.array(b, float) * m

def speckle(img, height, count, rad, cols, lift):
    """scatter small stones / chips"""
    S = height.shape[0]
    for _ in range(count):
        r = int(rng.integers(rad[0], rad[1] + 1))
        cy, cx = rng.integers(0, S, 2)
        yy, xx = np.mgrid[-r:r + 1, -r:r + 1]
        d = np.clip(1 - (xx * xx + yy * yy) / (r * r + 0.5), 0, 1)
        iy, ix = (cy + yy) % S, (cx + xx) % S
        c = np.array(cols[rng.integers(len(cols))], float)
        m = (d > 0)[..., None] * 0.8
        img[iy, ix] = img[iy, ix] * (1 - m) + c * (0.8 + 0.35 * d[..., None]) * m
        height[iy, ix] += np.sqrt(d) * lift

def cracks(height, count, length):
    S = height.shape[0]
    mask = np.zeros((S, S))
    for _ in range(count):
        p = rng.random(2) * S; a = rng.random() * 6.283
        for i in range(length):
            a += (rng.random() - 0.5) * 0.7
            p += (math.cos(a), math.sin(a))
            mask[int(p[1]) % S, int(p[0]) % S] = 1
    return np.clip(blur(mask, 1) * 1.1, 0, 0.5)

def textures():
    S = 512
    y, x = np.mgrid[0:S, 0:S].astype(float)
    def grime(img, col=(52, 44, 34), amount=0.55, cells=4):
        return mix(img, col, (fbm(S, cells, 6) - 0.5) * 3 * amount)
    def fine():
        return fbm(S, 64, 3) - 0.5

    # asphalt
    img = solid(S, (72, 72, 74), 7, 8, 14); h = fbm(S, 32, 4) * 1.5
    speckle(img, h, 2200, (1, 2), [(96, 95, 92), (84, 82, 80), (58, 58, 60), (102, 97, 90)], 0.5)
    k = cracks(h, 4, 120); h -= k * 1.2; img = mix(img, (28, 28, 30), k)
    oil = np.clip((fbm(S, 3, 6) - 0.62) * 6, 0, 1)
    img = mix(img, (30, 30, 33), oil * 0.7)
    material('textures/hl/asphalt', grime(img, (96, 84, 64), 0.4), h, 0.05 + oil * 0.25, 0.2 + oil * 0.5, 0.8)

    # poured concrete panels
    img = solid(S, (138, 135, 127), 13, 6, 10); h = fbm(S, 24, 4) * 2.0
    speckle(img, h, 500, (1, 2), [(96, 94, 90), (165, 162, 152)], -1.0)
    seam = ((x % 256) < 4) | ((y % 256) < 4)
    img[seam] *= 0.55; h[seam] -= 4
    for px in (24, 232, 280, 488):
        for py in (24, 232, 280, 488):
            d = np.hypot(x - px, y - py)
            img = mix(img, (80, 78, 74), (d < 6) * 0.8); h -= (d < 6) * 2.0
    streak = np.clip(fbm(S, 48, 2)[0][None, :] - 0.45, 0, 1) * 2 * np.clip(1 - (y % 256) / 200, 0, 1)
    img = mix(img, (78, 72, 62), streak * 0.6)
    k = cracks(h, 2, 140); h -= k * 1.0; img = mix(img, (70, 68, 64), k)
    material('textures/hl/concrete', grime(img, amount=0.35), h, 0.07, 0.25, 1.6)

    # weathered stucco wall with exposed block
    img = solid(S, (164, 151, 128), 12, 8, 8); h = fbm(S, 40, 4) * 2.2
    peel = blur(np.clip((fbm(S, 5, 6) - 0.66) * 14, 0, 1), 2)
    bx = (x + (((y // 32) % 2) * 32)) % 64; mortar = (bx < 4) | ((y % 32) < 4)
    under = tint(S, (126, 116, 104)) * (1 + fine()[..., None] * 0.3); under[mortar] = (150, 144, 132)
    img = img * (1 - peel[..., None]) + under * peel[..., None]
    h += -peel * 4 + (~mortar) * peel * 1.5
    k = cracks(h, 3, 150); h -= k * 1.0; img = mix(img, (86, 78, 64), k)
    damp = np.clip((y - 330) / 180 + (fbm(S, 8, 5) - 0.5) * 1.4, 0, 1)
    img = mix(img, (96, 84, 62), damp * 0.55)
    material('textures/hl/plaster', grime(img, amount=0.3), h, 0.04, 0.15, 0.6)

    # brick
    img = tint(S, (148, 138, 120)) * (1 + fine()[..., None] * 0.5); h = fbm(S, 64, 3) * 1.5
    face = np.zeros((S, S)); shade = np.zeros((S, S, 3))
    for row in range(16):
        off = 32 if row % 2 else 0
        for c in range(4):
            x0 = c * 128 + off
            cols = np.arange(x0 + 4, x0 + 126) % S
            tone = np.array([(138, 88, 72), (150, 102, 80), (118, 76, 66), (132, 96, 82), (108, 74, 66)][rng.integers(5)], float)
            face[np.ix_(range(row * 32 + 4, row * 32 + 31), cols)] = 1
            shade[np.ix_(range(row * 32 + 4, row * 32 + 31), cols)] = tone
    bf = shade * (1 + (fbm(S, 24, 5) - 0.5)[..., None] * 0.55)
    img = img * (1 - face[..., None]) + bf * face[..., None]
    h += blur(face, 2) * 6 - np.clip((fbm(S, 32, 4) - 0.66) * 12, 0, 1) * face * 2
    material('textures/hl/brick', grime(img, amount=0.4), h, 0.05, 0.18, 0.8)

    # shipping containers: corrugated painted steel, chips, rust runs
    for name, col in (('red', (132, 46, 34)), ('blue', (38, 70, 112)), ('green', (58, 90, 62)), ('yellow', (174, 126, 36)), ('grey', (108, 114, 118))):
        phase = (x / 64.0) % 1
        ridge = np.clip(np.minimum(phase, 1 - phase) * 7 - 1.1, 0, 1)
        h = ridge * 9 + fbm(S, 6, 4) * 1.5
        img = tint(S, col) * (1 + fine()[..., None] * 0.14)
        img *= (1 + (fbm(S, 4, 5) - 0.5) * 0.5)[..., None]
        chip = np.clip((fbm(S, 20, 5) - 0.67) * 16, 0, 1)
        rust = np.clip((fbm(S, 6, 6) - 0.6) * 7 + np.clip((y - 430) / 80, 0, 1) * fbm(S, 24, 3), 0, 1)
        run = np.clip(fbm(S, 64, 2)[0][None, :] - 0.55, 0, 1) * 3 * np.clip(1 - y / 420, 0, 1)
        rtex = tint(S, (108, 60, 30)) * (1 + (fbm(S, 48, 4) - 0.5)[..., None] * 1.0)
        img = mix(img, (170, 168, 160), chip * 0.55)
        img = img * (1 - rust[..., None]) + rtex * rust[..., None]
        img = mix(img, (96, 54, 30), run * 0.5)
        band = (y < 22) | (y > 490)
        img[band] *= 0.68; h[band] = 11
        for bxp in range(32, S, 64):
            for byp in (11, 501):
                d = np.hypot(x - bxp, y - byp); h += np.clip(1 - d / 6, 0, 1) * 4
        if name in ('red', 'blue', 'grey'):
            mark = Image.new('L', (S, S), 0)
            d = ImageDraw.Draw(mark)
            f = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 46)
            d.text((60, 80), {'red': 'VKTR', 'blue': 'NORDLN', 'grey': 'CARGO'}[name], font=f, fill=255)
            f = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 22)
            d.text((62, 134), 'HLU 40%d218 7\nMAX GROSS 30480 KG' % rng.integers(10), font=f, fill=255)
            img = mix(img, (212, 210, 200), np.array(mark) / 255.0 * (1 - rust) * 0.85)
        material('textures/hl/container_' + name, img, h, 0.22 * (1 - rust) + 0.03, 0.5 * (1 - rust) + 0.1, 0.9)

    # crate
    grain = np.sin(y / 5.0 + fbm(S, 6, 4) * 14) * 0.5 + (fbm(S, 128, 2) - 0.5) * 0.3
    img = tint(S, (152, 112, 68)) * (1 + grain[..., None] * 0.22)
    h = grain * 0.8
    gap = (y % 102) < 4
    img[gap] *= 0.45; h[gap] -= 4
    frame = (x < 52) | (x >= 460) | (y < 52) | (y >= 460) | (np.abs(x - y) < 30)
    g2 = np.sin(x / 5.0 + fbm(S, 6, 4) * 22) * 0.5
    img[frame] = (tint(S, (134, 96, 56)) * (1 + g2[..., None] * 0.22))[frame]
    h[frame] = 6 + g2[frame] * 0.8
    edge = frame & ~np.roll(frame, 4, 0) | frame & ~np.roll(frame, 4, 1) | frame & ~np.roll(frame, -4, 0) | frame & ~np.roll(frame, -4, 1)
    img[edge] *= 0.6
    for px in (26, 486):
        for py in (26, 256, 486):
            d = np.hypot(x - px, y - py)
            img = mix(img, (70, 66, 62), d < 7); h += np.clip(1 - d / 8, 0, 1) * 3
    material('textures/hl/crate', grime(img, (60, 48, 34), 0.35), h, 0.04, 0.18, 0.3)

    # diamond plate
    img = solid(S, (102, 106, 110), 9, 8, 8); h = fbm(S, 20, 3) * 0.6
    u, v = x % 64 - 32, y % 64 - 32
    odd = ((x // 64 + y // 64) % 2) == 0
    a = np.where(odd, (u + v) / 1.414, (u - v) / 1.414); b = np.where(odd, (u - v) / 1.414, (u + v) / 1.414)
    d = np.clip(1.4 - ((a / 24) ** 2 + (b / 6) ** 2) * 1.4, 0, 1)
    h += d * 5
    img = mix(img, (168, 172, 176), d * 0.45)
    rust = np.clip((fbm(S, 5, 6) - 0.62) * 6, 0, 1) * (1 - d)
    img = mix(img, (104, 70, 46), rust)
    material('textures/hl/metal', grime(img, amount=0.35), h, 0.35 - rust * 0.3, 0.55 - rust * 0.4, 1.2)

    # sandbags
    img = solid(S, (122, 112, 88), 12, 12, 14); h = np.zeros((S, S))
    for row in range(8):
        off = 64 if row % 2 else 0
        u = ((x + off) % 128) / 128.0 * 2 - 1
        v = (y - row * 64) / 64.0 * 2 - 1
        m = (y >= row * 64) & (y < row * 64 + 64)
        dome = np.clip(1 - np.abs(u) ** 4 - np.abs(v) ** 2.4, 0, 1) ** 0.45
        h[m] = dome[m] * 9
        img[m] *= (0.55 + 0.55 * dome[m])[:, None]
    weave = (np.sin(x * 1.57) * np.sin(y * 1.57))
    h += weave * 0.5 + fbm(S, 8, 5) * 7
    img *= (1 + weave * 0.07)[..., None]
    material('textures/hl/sandbag', grime(img, (78, 62, 42), 0.5), h, 0.02, 0.1, 1.0)

    img = solid(S, (190, 150, 36), 8, 6, 10); h = fbm(S, 32, 3)
    stripe = ((x + y) // 64) % 2 == 0
    img[stripe] = (34, 32, 30)
    wear = np.clip((fbm(S, 8, 6) - 0.57) * 8, 0, 1)
    img = mix(img, (110, 108, 104), wear); h -= wear
    material('textures/hl/hazard', grime(img), h, 0.2, 0.4, 1.5)

    img = solid(S, (116, 96, 70), 24, 6, 26); h = fbm(S, 10, 6) * 6
    speckle(img, h, 1500, (1, 5), [(140, 124, 98), (98, 84, 66), (156, 142, 116), (80, 68, 52)], 1.8)
    material('textures/hl/dirt', grime(img, (64, 52, 36), 0.6, 3), h, 0.02, 0.1, 1.2)

    img = solid(S, (78, 74, 70), 10, 16, 20); h = fbm(S, 48, 3) * 2
    speckle(img, h, 2200, (1, 3), [(120, 114, 104), (60, 58, 56), (100, 92, 82)], 1.5)
    material('textures/hl/roof', grime(img), h, 0.04, 0.15, 1.3)

    img = solid(S, (74, 77, 80), 9, 8, 8); h = fbm(S, 24, 3) * 0.8
    rust = np.clip((fbm(S, 7, 6) - 0.6) * 6, 0, 1)
    img = mix(img, (112, 68, 40), rust)
    material('textures/hl/trim', grime(img), h, 0.25 - rust * 0.2, 0.45, 1.5)

    img = solid(S, (206, 196, 160), 10, 8, 14); h = fbm(S, 32, 3)
    wear = np.clip((fbm(S, 12, 6) - 0.5) * 7, 0, 1)
    img = mix(img, (70, 70, 72), wear)
    material('textures/hl/paint', img, h, 0.08, 0.3, 1.0)

    # clapboard siding for the houses
    for name, col in (('white', (196, 192, 178)), ('blue', (100, 126, 148)), ('yellow', (190, 164, 104))):
        lap = (y % 42) / 42.0
        h = lap * 5 + fbm(S, 40, 3)
        img = tint(S, col) * (1 + fine()[..., None] * 0.12) * (0.86 + 0.18 * lap)[..., None]
        img[(y % 42) < 3] *= 0.6
        material('textures/hl/siding_' + name, grime(img, amount=0.25), h, 0.05, 0.2, 0.8)

    img = solid(S, (84, 58, 52), 12, 8, 14); h = ((y % 48) / 48.0) * 5 + fbm(S, 32, 3)
    img[((y % 48) < 4) | (((x + (y // 48) * 32) % 64) < 3)] *= 0.55
    material('textures/hl/shingle', grime(img, amount=0.35), h, 0.05, 0.2, 1.0)

    img = tint(S, (44, 60, 74)) * (1 + (fbm(S, 3, 4) - 0.5)[..., None] * 0.8)
    material('textures/hl/glass', img, np.zeros((S, S)), 0.12, 0.6, 0.1)

    for name, col in (('red', (150, 34, 30)), ('blue', (36, 70, 140)), ('white', (188, 190, 192))):
        img = tint(S, col) * (1 + fine()[..., None] * 0.06)
        material('textures/hl/car_' + name, grime(img, amount=0.2), np.zeros((S, S)), 0.4, 0.7, 0.2)

    img = solid(S, (84, 100, 52), 18, 6, 24); h = fbm(S, 48, 4) * 3
    speckle(img, h, 2500, (1, 3), [(106, 122, 62), (70, 86, 42), (122, 116, 72)], 1.0)
    material('textures/hl/grass', grime(img, (96, 80, 52), 0.7, 3), h, 0.02, 0.1, 1.0)

    img = solid(S, (204, 200, 188), 5, 6, 6); h = fbm(S, 32, 3)
    img[(x % 64) < 3] *= 0.8
    material('textures/hl/whitewood', grime(img, amount=0.15), h, 0.05, 0.2, 0.6)

    img = solid(S, (20, 20, 22), 4, 4, 6)
    material('textures/hl/black', img, np.zeros((S, S)), 0.05, 0.2, 0.2)

    # ---- uniforms, 256px with cloth weave
    T = 256
    ty, tx = np.mgrid[0:T, 0:T].astype(float)
    weave = np.sin(tx * 2.1) * np.sin(ty * 2.1)
    def camo(name, base, c1, c2, c3):
        img = tint(T, base)
        for col, cells, th in ((c1, 5, 0.54), (c2, 8, 0.58), (c3, 13, 0.63)):
            img = mix(img, col, (fbm(T, cells, 4) - th) * 14)
        img *= (1 + weave * 0.06 + (rng.random((T, T)) - 0.5) * 0.12)[..., None]
        fold = fbm(T, 6, 3)
        material('textures/models/camo_' + name, img, fold * 14 + weave * 0.5, 0.03, 0.12, 0.7)
    camo('tan', (152, 130, 96), (116, 100, 68), (178, 162, 126), (84, 68, 46))
    camo('green', (96, 102, 70), (62, 70, 44), (132, 122, 86), (40, 40, 28))
    camo('red', (142, 62, 52), (96, 38, 32), (172, 104, 84), (58, 24, 22))
    camo('blue', (64, 88, 132), (36, 52, 86), (100, 124, 160), (22, 30, 50))
    save('textures/models/band_red', solid(16, (235, 45, 35), 4))
    save('textures/models/band_blue', solid(16, (40, 130, 255), 4))

    def mat(name, color, var=8, grain=10, spec=0.2, gloss=0.45, wear=0.0, scratch=0, bumps=None, straps=False):
        img = solid(T, color, var, 8, grain)
        h = fbm(T, 48, 3) * 1.0
        if bumps == 'stipple':
            st = fbm(T, 96, 2); h += st * 1.2; img *= (1 + (st - 0.5) * 0.12)[..., None]
        if bumps == 'cloth':
            h += weave * 0.6 + fbm(T, 6, 3) * 3; img *= (1 + weave * 0.07)[..., None]
        if straps:
            band = (ty % 42) < 18; stitch = band & ((tx % 32) < 3)
            h += band * 4 - stitch * 2
            img[band] *= 0.86; img[stitch] *= 0.6
            img[(ty % 42 == 0) | (ty % 42 == 18)] *= 0.55
        for _ in range(scratch):
            px, py = rng.integers(0, T - 30), rng.integers(0, T)
            img[py, px:px + rng.integers(5, 26)] += 34
        if wear:
            w = np.clip((fbm(T, 6, 4) - 0.66) * 5, 0, 1) * wear * 0.6
            img = mix(img, (150, 150, 154), w)
        material('textures/models/' + name, img, h, spec, gloss, 0.6)
    mat('gunmetal', (92, 95, 102), 7, 9, 0.32, 0.55, 0.7, 120)
    mat('polymer', (66, 68, 72), 5, 8, 0.12, 0.35, 0.15, 30, 'stipple')
    mat('steel', (128, 131, 136), 10, 8, 0.6, 0.7, 0.4, 220)
    mat('black', (42, 43, 46), 3, 4, 0.14, 0.4, 0.2, 20)
    mat('fde', (150, 122, 86), 9, 10, 0.14, 0.35, 0.5, 60, 'stipple')
    mat('wood', (116, 72, 40), 22, 6, 0.18, 0.5)
    mat('glove', (62, 58, 50), 8, 14, 0.06, 0.2, bumps='cloth')
    mat('sleeve', (112, 104, 78), 22, 16, 0.03, 0.12, bumps='cloth')
    mat('skin', (178, 132, 106), 12, 8, 0.1, 0.3)
    mat('gear', (88, 82, 58), 12, 16, 0.04, 0.15, bumps='cloth', straps=True)
    mat('pouch', (82, 76, 54), 12, 16, 0.04, 0.15, bumps='cloth')
    mat('boot', (56, 46, 36), 10, 14, 0.15, 0.35, bumps='stipple')
    mat('helmet', (98, 96, 70), 14, 18, 0.08, 0.25, bumps='cloth')
    mat('lens', (34, 62, 78), 6, 2, 0.8, 0.85)
    mat('brass', (182, 142, 66), 10, 6, 0.55, 0.65)
    mat('nade', (62, 78, 46), 8, 10, 0.2, 0.4, 0.4)
    mat('shell', (150, 40, 30), 6, 6, 0.3, 0.5)
    mat('optic_red', (255, 60, 40), 2, 2)
    gun_camos(T)

    sky()
    hud()

def snow_texture(S):
    drift = fbm(S, 5, 5); fine = fbm(S, 64, 3)
    img = tint(S, (214, 222, 233)) + (drift - 0.5)[..., None] * 46 + (fine - 0.5)[..., None] * 22
    tracks = np.clip((fbm(S, 9, 4) - 0.62) * 6, 0, 1)
    img = mix(img, (168, 176, 188), tracks * 0.7)
    sparkle = rng.random((S, S)) > 0.997
    img[sparkle] = (250, 252, 255)
    material('textures/hl/snow', img, drift * 2 + fine - tracks, 0.12, 0.3, 1.4)

def gun_camos(S):
    gold_reflection()
    snow_texture(S)
    def blobs(colors, cells, cover):
        img = tint(S, colors[0])
        for i, c in enumerate(colors[1:]):
            img = mix(img, c, (fbm(S, cells + i, 3) - cover) * 14)
        return img
    y, x = np.mgrid[0:S, 0:S]
    def put(name, col, spec=0.18, gloss=0.4):
        material('textures/models/gc_' + name, col + (rng.random((S, S)) - 0.5)[..., None] * 7, fbm(S, 48, 3), spec, gloss, 0.5)
    put('woodland', blobs([(92, 104, 62), (110, 82, 48), (48, 66, 36), (26, 28, 22)], 6, 0.56))
    put('desert', blobs([(196, 170, 122), (160, 128, 84), (222, 204, 164), (120, 96, 66)], 5, 0.57))
    q = S // 48
    dig = blobs([(128, 134, 140), (78, 86, 96), (178, 182, 184), (40, 46, 56)], 7, 0.55)
    put('digital', dig[(y // q) * q, (x // q) * q])
    stripes = np.sin((x + y * 0.45) / S * 2 * math.pi * 9 + (fbm(S, 5, 4) - 0.5) * 11)
    put('redtiger', mix(blobs([(178, 34, 26), (226, 92, 30)], 4, 0.55), (22, 14, 12), (stripes - 0.45) * 5), 0.3, 0.55)
    shine = np.sin((x - y) / S * 2 * math.pi * 3 + fbm(S, 3, 3) * 4)
    put('gold', tint(S, (214, 164, 52)) + shine[..., None] * np.array((38.0, 34.0, 18.0)), 0.75, 0.75)

def sky():
    S = 1024
    sun = np.array((0.45, 0.3, 0.84)); sun /= np.linalg.norm(sun)
    t = (np.arange(S) + 0.5) / S * 2 - 1
    u, v = np.meshgrid(t, -t)
    one = np.ones_like(u)
    # ioquake3 sky box orientation
    faces = {'rt': (one, -u, v), 'lf': (-one, u, v), 'bk': (u, one, v), 'ft': (-u, -one, v),
             'up': (-v, -u, one), 'dn': (v, -u, -one)}
    lat = rng.random((64, 64, 64))
    def n3(p):
        i = np.floor(p).astype(int); f = p - i; f = f * f * (3 - 2 * f); out = 0
        for dx in (0, 1):
            for dy in (0, 1):
                for dz in (0, 1):
                    w = (f[..., 0] if dx else 1 - f[..., 0]) * (f[..., 1] if dy else 1 - f[..., 1]) * (f[..., 2] if dz else 1 - f[..., 2])
                    out = out + w * lat[(i[..., 0] + dx) % 64, (i[..., 1] + dy) % 64, (i[..., 2] + dz) % 64]
        return out
    hills = 0.07 + 0.05 * np.sin(np.linspace(0, 6.283 * 3, 1440)) + 0.02 * np.sin(np.linspace(0, 6.283 * 11, 1440))
    city = np.full(1440, 0.03)
    at = 0
    while at < 1440:
        w = int(rng.integers(10, 34)); city[at:at + w] = 0.045 + rng.random() ** 2 * 0.15; at += w + int(rng.integers(0, 14))
    for c in (170, 610, 1100):          # cranes
        city[c:c + 3] = 0.29
        city[c - 34:c + 3][::6] = 0.285
    skyline = (hills, city)
    for name, d in faces.items():
        d = np.stack(d, -1); d = d / np.linalg.norm(d, axis=-1, keepdims=True)
        up = np.clip(d[..., 2], 0, 1)[..., None]
        col = np.array((196, 204, 208)) * (1 - up ** 0.6) + np.array((82, 126, 184)) * up ** 0.6
        p = d / (np.abs(d[..., 2:3]) + 0.25) * 2.2
        c = 0; amp = 0.55
        for o in range(5):
            c = c + n3(p * (1 << o) + o * 11.3) * amp; amp *= 0.5
        cloud = np.clip((c - 0.52) * 3.2, 0, 1)[..., None] * np.clip(d[..., 2:3] * 5, 0, 1)
        col = col * (1 - cloud) + np.array((232, 232, 230)) * cloud
        s = np.clip(d @ sun, 0, 1)[..., None]
        col = col + s ** 600 * 200 + s ** 12 * 30
        # distant city, hills and cranes around the horizon
        az = np.arctan2(d[..., 1], d[..., 0]); el = d[..., 2] / np.hypot(d[..., 0], d[..., 1]).clip(1e-6)
        ring = (az / (2 * math.pi) + 0.5) * 1440
        def layer(img, heights, colour):
            top = heights[ring.astype(int) % 1440]
            return np.where((el < top)[..., None], np.array(colour, float), img)
        col = layer(col, skyline[0], (148, 162, 176))
        col = layer(col, skyline[1], (112, 122, 132))
        win = ((ring * 2.2).astype(int) % 5 == 0) & ((el * 260).astype(int) % 4 == 0) & (el < skyline[1][ring.astype(int) % 1440] - 0.008) & (el > 0)
        col = np.where(win[..., None], col * 0.72, col)
        haze = np.clip(1 - np.abs(el) / 0.07, 0, 1)[..., None] * 0.35
        col = col * (1 - haze) + np.array((190, 196, 200)) * haze
        save('env/hl_' + name, col)
        # the same horizon under a heavy snow sky
        grey = np.array((186, 192, 200)) * (1 - up ** 0.6) + np.array((128, 138, 156)) * up ** 0.6
        grey = grey + (np.clip(c, 0, 1) - 0.5)[..., None] * 60 * np.clip(d[..., 2:3] * 5, 0, 1)
        grey = layer(grey, skyline[0], (158, 167, 180))
        grey = layer(grey, skyline[0] * 0.6, (198, 204, 214))
        haze = np.clip(1 - np.abs(el) / 0.09, 0, 1)[..., None] * 0.55
        grey = grey * (1 - haze) + np.array((190, 196, 206)) * haze
        save('env/hlsnow_' + name, grey)

def hud():
    # font sheet: 16 x 16 cells
    font = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf', 50)
    img = Image.new('L', (1024, 1024), 0)
    d = ImageDraw.Draw(img)
    for c in range(32, 127):
        cx, cy = (c % 16) * 64 + 32, (c // 16) * 64 + 32
        d.text((cx, cy), chr(c), font=font, fill=255, anchor='mm')
    a = np.array(img.resize((512, 512), Image.LANCZOS))
    rgba = np.full((512, 512, 4), 255.0); rgba[..., 3] = a
    Image.fromarray(rgba.astype(np.uint8), 'RGBA').save(path('gfx/2d/bigchars.tga'))

    def radial(size, fn, rgb=(255, 255, 255), name=''):
        t = (np.arange(size) + 0.5) / size * 2 - 1
        u, v = np.meshgrid(t, t)
        al = np.clip(fn(u, v, np.sqrt(u * u + v * v)), 0, 1)
        out = np.zeros((size, size, 4)); out[..., :3] = rgb; out[..., 3] = al * 255
        save(name, out)
    radial(64, lambda u, v, r: (0.62 - r) * 4, (255, 45, 35), 'gfx/hud/dot')
    radial(256, lambda u, v, r: (np.maximum(np.abs(u) ** 2.4, np.abs(v) ** 2.4) - 0.25) * 1.2, (255, 255, 255), 'gfx/hud/vignette')
    def scope(u, v, r):
        a = np.clip((r - 0.93) * 60, 0, 1)
        a = np.maximum(a, np.clip((r - 0.7) * 2.2, 0, 0.75))
        line = ((np.abs(u) < 0.0022) | (np.abs(v) < 0.0022)) & (r > 0.015)
        thick = (((np.abs(u) < 0.008) & (np.abs(v) > 0.3)) | ((np.abs(v) < 0.008) & (np.abs(u) > 0.3)))
        ticks = (np.abs(v - np.round(v * 14) / 14) < 0.003) & (np.abs(u) < 0.02) & (v > 0.02) & (v < 0.3)
        return np.maximum(a, (line | thick | ticks) * 1.0)
    radial(1024, scope, (4, 5, 6), 'gfx/hud/scope')
    def hit(u, v, r):
        d = np.minimum(np.abs(u - v), np.abs(u + v))
        return np.clip((0.09 - d) * 14, 0, 1) * ((r > 0.38) & (r < 1.05))
    radial(64, hit, (255, 255, 255), 'gfx/hud/hit')
    radial(32, lambda u, v, r: 1 - r, (255, 255, 255), 'gfx/hud/arrow')

    # effects (additive ones are black backed)
    def add(name, size, fn, color):
        t = (np.arange(size) + 0.5) / size * 2 - 1
        u, v = np.meshgrid(t, t)
        al = np.clip(fn(u, v, np.sqrt(u * u + v * v)), 0, 1)
        save('gfx/fx/' + name, al[..., None] * np.array(color, float))
    n = fbm(128, 8)
    add('flash', 128, lambda u, v, r: (1 - r) ** 2 * 1.6 + np.clip(1 - np.abs(u * v) * 30 - r, 0, 1) * n, (255, 214, 140))
    add('fire', 128, lambda u, v, r: (1 - r) * 2.4 * fbm(128, 6), (255, 150, 60))
    add('spark', 32, lambda u, v, r: (1 - r) * 2, (255, 210, 130))
    add('tracer', 64, lambda u, v, r: (1 - np.abs(v)) ** 2 * np.clip((1 - np.abs(u)) * 3, 0, 1), (255, 230, 170))
    radial(128, lambda u, v, r: (1 - r) * 2.2 * fbm(128, 6), (255, 255, 255), 'gfx/fx/smoke')
    radial(64, lambda u, v, r: (1 - r) * 3 * fbm(64, 8), (255, 255, 255), 'gfx/fx/blood')
    radial(64, lambda u, v, r: np.where(r < 0.3, 0.95, np.clip((0.85 - r) * 1.6, 0, 1) * fbm(64, 8)), (18, 16, 14), 'gfx/fx/hole')
    radial(128, lambda u, v, r: (1 - r) * 2.6 * fbm(128, 6), (12, 10, 9), 'gfx/fx/scorch')
    radial(64, lambda u, v, r: (1 - r) * 1.1, (0, 0, 0), 'gfx/fx/shadow')
    radial(32, lambda u, v, r: (1 - r) * 2.2, (255, 255, 255), 'gfx/fx/snow')

# ---------------------------------------------------------------- MD3 models
class Model:
    def __init__(self):
        self.surf = {}

    def poly(self, mat, pts, uvs=None):
        """convex polygon, counter clockwise seen from outside"""
        s = self.surf.setdefault(mat, ([], []))
        pts = [np.array(p, float) for p in pts]
        nrm = np.cross(pts[1] - pts[0], pts[2] - pts[0])
        ln = np.linalg.norm(nrm)
        if ln < 1e-6:
            return
        nrm /= ln
        base = len(s[0])
        ax = int(np.argmax(np.abs(nrm)))
        for i, p in enumerate(pts):
            uv = uvs[i] if uvs else (p[(ax + 1) % 3] / 14.0, p[(ax + 2) % 3] / 14.0)
            s[0].append((p, uv, nrm))
        for i in range(1, len(pts) - 1):
            s[1].append((base, base + i + 1, base + i))   # quake wants clockwise

    def quad_out(self, mat, pts, center):
        p = [np.array(q, float) for q in pts]
        n = np.cross(p[1] - p[0], p[2] - p[0])
        if np.dot(n, sum(p) / len(p) - np.array(center)) < 0:
            p = p[::-1]
        self.poly(mat, p)

    def mesh(self, mat, pts, nrms, uvs, faces):
        """smooth shaded triangles; winding is fixed up to face along the normals"""
        s = self.surf.setdefault(mat, ([], []))
        base = len(s[0])
        for p, n, t in zip(pts, nrms, uvs):
            n = np.array(n, float); n /= max(np.linalg.norm(n), 1e-9)
            s[0].append((np.array(p, float), t, n))
        for a, b, c in faces:
            pa, pb, pc = s[0][base + a][0], s[0][base + b][0], s[0][base + c][0]
            g = np.cross(pb - pa, pc - pa)
            if np.linalg.norm(g) < 1e-7:
                continue
            avg = s[0][base + a][2] + s[0][base + b][2] + s[0][base + c][2]
            if g @ avg > 0:
                b, c = c, b           # quake wants clockwise
            s[1].append((base + a, base + b, base + c))

    def grid(self, mat, P, N, U, flip=False):
        """(rows, cols) grid of vertices"""
        rows, cols = P.shape[:2]
        faces = []
        for i in range(rows - 1):
            for j in range(cols - 1):
                a = i * cols + j
                faces += [(a, a + 1, a + cols + 1), (a, a + cols + 1, a + cols)]
        self.mesh(mat, P.reshape(-1, 3), N.reshape(-1, 3), [tuple(t) for t in U.reshape(-1, 2)], faces)

    def box(self, mat, x0, x1, y0, y1, z0, z1, bevel=0.18, pitch=0.0, pivot=None):
        """rounded box, optionally pitched (degrees, positive raises +x) about pivot"""
        c = np.array(((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2))
        h = np.array(((x1 - x0) / 2, (y1 - y0) / 2, (z1 - z0) / 2))
        r = max(0.02, min(bevel, h.min() * 0.95))
        seg = 1 if r < 0.12 else 2 if r < 0.7 else 3
        inner = h - r
        piv = c if pivot is None else np.array(pivot, float)
        a = math.radians(pitch)
        R = np.array(((math.cos(a), 0, -math.sin(a)), (0, 1, 0), (math.sin(a), 0, math.cos(a))))
        def axis(ax):
            e = [-inner[ax] - r * math.tan(math.radians(45 * (seg - k) / seg)) for k in range(seg)]
            return e + [-inner[ax], inner[ax]] + [-q for q in e[::-1]] if inner[ax] > 1e-6 else e + [0.0] + [-q for q in e[::-1]]
        for ax in range(3):
            o1, o2 = (ax + 1) % 3, (ax + 2) % 3
            for s in (-1, 1):
                A, B = axis(o1), axis(o2)
                P = np.zeros((len(A), len(B), 3)); N = np.zeros_like(P); U = np.zeros((len(A), len(B), 2))
                for i, u in enumerate(A):
                    for j, v in enumerate(B):
                        q = np.zeros(3); q[ax] = s * h[ax]; q[o1] = u; q[o2] = v
                        core = np.clip(q, -inner, inner)
                        n = q - core; n /= np.linalg.norm(n)
                        p = c + core + n * r
                        P[i, j] = piv + R @ (p - piv); N[i, j] = R @ n
                        U[i, j] = (p[o1] / 9.0, p[o2] / 9.0)
                self.grid(mat, P, N, U)

    def loft(self, mat, rings, n=20, cap0=True, cap1=True, uscale=10.0):
        """skin elliptical cross sections. ring = (centre, a, b): point = c + a cos t + b sin t"""
        t = np.linspace(0, 2 * math.pi, n + 1)
        P = np.array([[np.array(c, float) + np.array(a, float) * math.cos(q) + np.array(b, float) * math.sin(q) for q in t] for c, a, b in rings])
        du = np.roll(P, -1, 1) - np.roll(P, 1, 1)
        du[:, 0] = du[:, -1] = P[:, 1] - P[:, -2]
        dv = np.gradient(P, axis=0)
        N = np.cross(du, dv)
        cen = np.array([c for c, _, _ in rings], float)[:, None]
        sign = np.sign(np.sum(N * (P - cen), axis=(1, 2)))
        overall = 1 if np.sum(sign) >= 0 else -1
        N *= overall
        N /= np.maximum(np.linalg.norm(N, axis=-1, keepdims=True), 1e-9)
        lens = np.concatenate(([0], np.cumsum(np.linalg.norm(np.diff(cen[:, 0], axis=0), axis=1))))
        girth = np.mean([np.linalg.norm(a) + np.linalg.norm(b) for _, a, b in rings]) * math.pi
        reps = max(1, round(girth / uscale))
        U = np.array([[(j / n * reps, lens[i] / uscale) for j in range(n + 1)] for i in range(len(rings))])
        self.grid(mat, P, N, U)
        for end, want in ((0, cap0), (-1, cap1)):
            if not want:
                continue
            c = cen[end, 0]
            out = cen[end, 0] - cen[1 if end == 0 else -2, 0]
            out = out / max(np.linalg.norm(out), 1e-9)
            ring = P[end][:-1]
            pts = [c] + list(ring)
            self.mesh(mat, pts, [out] * len(pts), [((p[1] - c[1]) / uscale, (p[2] - c[2]) / uscale) for p in pts],
                      [(0, 1 + j, 1 + (j + 1) % n) for j in range(n)])

    def cyl(self, mat, p0, p1, r0, r1=None, n=18, caps=True):
        r1 = r0 if r1 is None else r1
        p0, p1 = np.array(p0, float), np.array(p1, float)
        d = p1 - p0; d /= np.linalg.norm(d)
        a = np.cross(d, (0, 0, 1) if abs(d[2]) < 0.9 else (1, 0, 0)); a /= np.linalg.norm(a)
        b = np.cross(d, a)
        e = min(0.18, r0 * 0.3, r1 * 0.3, np.linalg.norm(p1 - p0) * 0.2)
        # small chamfer at each end catches the light
        rings = [(p0, a * (r0 - e), b * (r0 - e)), (p0 + d * e, a * r0, b * r0), (p1 - d * e, a * r1, b * r1), (p1, a * (r1 - e), b * (r1 - e))]
        self.loft(mat, rings, n, caps, caps)

    def tube(self, mat, pts, radii, n=12, squash=1.0):
        """round ended tube along a polyline"""
        pts = [np.array(p, float) for p in pts]
        dirs = [pts[1] - pts[0]] + [pts[i + 1] - pts[i - 1] for i in range(1, len(pts) - 1)] + [pts[-1] - pts[-2]]
        dirs = [d / np.linalg.norm(d) for d in dirs]
        a = np.cross(dirs[0], (0, 1, 0) if abs(dirs[0][1]) < 0.9 else (1, 0, 0)); a /= np.linalg.norm(a)
        rings = []
        def ring(c, d, r):
            nonlocal a
            a = a - d * (a @ d); a /= np.linalg.norm(a)
            return (c, a * r, np.cross(d, a) * r * squash)
        rings.append(ring(pts[0] - dirs[0] * radii[0] * 0.7, dirs[0], radii[0] * 0.45))
        for p, d, r in zip(pts, dirs, radii):
            rings.append(ring(p, d, r))
        rings.append(ring(pts[-1] + dirs[-1] * radii[-1] * 0.75, dirs[-1], radii[-1] * 0.45))
        self.loft(mat, rings, n)

    def plate(self, mat, profile, y0, y1, bevel=0.22):
        """extrude an (x, z) outline sideways with chamfered edges: receivers, grips, stocks"""
        p = np.array(profile, float)
        area = np.sum(p[:, 0] * np.roll(p[:, 1], -1) - np.roll(p[:, 0], -1) * p[:, 1])
        if area < 0:
            p = p[::-1]
        m = len(p)
        e = np.roll(p, -1, 0) - p
        e /= np.linalg.norm(e, axis=1, keepdims=True)
        en = np.stack((e[:, 1], -e[:, 0]), 1)                      # outward edge normals (ccw outline)
        inset = []
        for i in range(m):
            a, b = en[i - 1], en[i]
            k = max(0.35, 1 + a @ b)
            inset.append(p[i] - (a + b) / k * bevel)
        inset = np.array(inset)
        ym0, ym1 = y0 + bevel, y1 - bevel
        def quad(a, b, ya, yb, na, nb):
            pts = [(a[0][0], ya, a[0][1]), (a[1][0], ya, a[1][1]), (b[1][0], yb, b[1][1]), (b[0][0], yb, b[0][1])]
            self.mesh(mat, pts, [na, na, nb, nb], [((q[0] + q[1]) / 9.0, (q[2] + q[1]) / 9.0) for q in pts], [(0, 1, 2), (0, 2, 3)])
        for i in range(m):
            j = (i + 1) % m
            n3 = (en[i][0], 0, en[i][1])
            quad((p[i], p[j]), (p[i], p[j]), ym0, ym1, n3, n3)
            quad((p[i], p[j]), (inset[i], inset[j]), ym1, y1, n3, (0, 1, 0))
            quad((p[i], p[j]), (inset[i], inset[j]), ym0, y0, n3, (0, -1, 0))
        # ear clipping for the two flat sides
        idx = list(range(m)); tris = []
        def inside(q, a, b, c):
            s = [(b[0] - a[0]) * (q[1] - a[1]) - (b[1] - a[1]) * (q[0] - a[0]) for a, b in ((a, b), (b, c), (c, a))]
            return all(v > 1e-9 for v in s)
        guard = 0
        while len(idx) > 3 and guard < 500:
            guard += 1
            for k in range(len(idx)):
                i0, i1, i2 = idx[k - 1], idx[k], idx[(k + 1) % len(idx)]
                a, b, c = inset[i0], inset[i1], inset[i2]
                if (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) <= 1e-9:
                    continue
                if any(inside(inset[q], a, b, c) for q in idx if q not in (i0, i1, i2)):
                    continue
                tris.append((i0, i1, i2)); idx.pop(k); break
            else:
                break
        tris.append(tuple(idx[:3]))
        for yy, sn in ((y1, 1), (y0, -1)):
            pts = [(q[0], yy, q[1]) for q in inset]
            self.mesh(mat, pts, [(0, sn, 0)] * m, [(q[0] / 9.0, q[1] / 9.0) for q in inset], tris)

    def write(self, name):
        def lump_surface(mat, verts, tris):
            sh = struct.pack('<64si', ('textures/models/' + mat).encode(), 0)
            tri = b''.join(struct.pack('<3i', *t) for t in tris)
            st = b''.join(struct.pack('<2f', *uv) for _, uv, _ in verts)
            xyz = b''
            for p, _, n in verts:
                lat = int(round(math.atan2(n[1], n[0]) * 255 / (2 * math.pi))) & 255
                lng = int(round(math.acos(max(-1, min(1, n[2]))) * 255 / (2 * math.pi))) & 255
                xyz += struct.pack('<3hH', *(int(round(v * 64)) for v in p), (lat << 8) | lng)
            hdr = 108
            o_tri = hdr + len(sh); o_st = o_tri + len(tri); o_xyz = o_st + len(st); end = o_xyz + len(xyz)
            return struct.pack('<4s64s10i', b'IDP3', mat.encode(), 0, 1, 1, len(verts), len(tris), o_tri, hdr, o_st, o_xyz, end) + sh + tri + st + xyz
        surfs = []
        for mat, (verts, tris) in self.surf.items():
            # split so no surface passes the renderer's vertex limit
            chunk_v, chunk_t, remap = [], [], {}
            for t in tris:
                if len(chunk_v) > 900 or len(chunk_t) > 1800:
                    surfs.append(lump_surface(mat, chunk_v, chunk_t)); chunk_v, chunk_t, remap = [], [], {}
                nt = []
                for i in t:
                    if i not in remap:
                        remap[i] = len(chunk_v); chunk_v.append(verts[i])
                    nt.append(remap[i])
                chunk_t.append(tuple(nt))
            surfs.append(lump_surface(mat, chunk_v, chunk_t))
        allp = np.array([p for v, _ in self.surf.values() for p, _, _ in v])
        frame = struct.pack('<3f3f3ff16s', *allp.min(0), *allp.max(0), 0, 0, 0, float(np.linalg.norm(allp, axis=1).max()), b'f0')
        body = b''.join(surfs)
        o_frames = 108; o_tags = o_frames + len(frame); o_surf = o_tags; end = o_surf + len(body)
        head = struct.pack('<4si64s9i', b'IDP3', 15, name.encode(), 0, 1, 0, len(surfs), 0, o_frames, o_tags, o_surf, end)
        open(path(name), 'wb').write(head + frame + body)

# ---- weapons: +x forward, +y left, +z up, origin near the trigger
def hand(m, at, side, grip_axis='z', slant=0.0):
    """gloved hand wrapped around a grip, with a sleeve running back off screen"""
    x, y, z = at
    s = 1 if side == 'left' else -1          # s: the hand's own side of the gun
    V = lambda a, b, c: np.array((x + a + slant * c, y + b, z + c), float)
    if grip_axis == 'fist':       # hammer grip: the handle runs forward through the fist
        m.tube('glove', [V(-1.5, s * 0.75, -0.3), V(-0.3, s * 1.05, 0.05), V(1.0, s * 0.95, 0.05)], [0.9, 0.95, 0.75], squash=0.8)
        for k in range(4):
            dx = -1.25 + k * 0.72
            m.tube('glove', [V(dx, s * 0.95, -0.35), V(dx, s * 0.35, -1.05), V(dx, -s * 0.55, -0.9), V(dx, -s * 0.9, 0.0), V(dx, -s * 0.5, 0.75)], [0.42, 0.4, 0.38, 0.36, 0.3], 10)
        m.tube('glove', [V(-0.9, s * 0.8, 0.7), V(0.1, s * 0.3, 1.0), V(1.2, -s * 0.15, 0.9)], [0.6, 0.48, 0.36], 10)   # thumb
        wrist = V(-2.3, s * 0.9, -0.9)
    elif grip_axis == 'z':          # pistol grip: palm behind, fingers curl round the front
        m.tube('glove', [V(-1.3, s * 0.5, -1.1), V(-0.7, s * 0.75, 0.0), V(-0.1, s * 0.7, 0.9)], [1.15, 1.2, 0.9], squash=0.75)
        for k in range(3):
            dz = 0.55 - k * 0.92
            m.tube('glove', [V(-0.6, s * 1.05, dz + 0.3), V(0.85, s * 0.9, dz + 0.1), V(1.5, 0, dz), V(0.9, -s * 0.95, dz - 0.05)], [0.55, 0.52, 0.47, 0.4], 10)
        m.tube('glove', [V(-0.5, s * 0.9, 1.0), V(0.9, s * 0.95, 1.45), V(2.1, s * 0.8, 1.55)], [0.55, 0.46, 0.38], 10)   # trigger finger
        m.tube('glove', [V(-0.9, -s * 0.3, 0.6), V(-0.2, -s * 1.0, 1.0), V(1.0, -s * 0.95, 1.05)], [0.7, 0.58, 0.45], 10)  # thumb
        wrist = V(-1.6, s * 0.6, -1.5)
    else:                          # cradle under a handguard
        m.tube('glove', [V(-1.3, s * 0.7, -1.0), V(0.0, s * 0.3, -0.9), V(1.3, s * 0.1, -0.7)], [1.05, 1.05, 0.85], squash=0.7)
        for k in range(4):
            dx = -1.35 + k * 0.82
            m.tube('glove', [V(dx, s * 0.1, -1.0), V(dx + 0.1, -s * 1.05, -0.55), V(dx + 0.15, -s * 1.4, 0.4), V(dx + 0.2, -s * 1.1, 1.2)], [0.55, 0.48, 0.43, 0.36], 10)
        m.tube('glove', [V(-0.9, s * 0.9, -0.7), V(0.1, s * 1.4, 0.1), V(1.4, s * 1.2, 0.6)], [0.68, 0.54, 0.42], 10)
        wrist = V(-1.6, s * 0.9, -1.3)
    elbow = wrist + np.array((-9.0, s * 3.6, -5.0))
    far = elbow + np.array((-8.0, s * 3.0, -3.5))
    d = elbow - wrist
    m.tube('glove', [wrist - d * 0.02, wrist + d * 0.14], [1.1, 1.3])
    m.cyl('black', wrist + d * 0.12, wrist + d * 0.2, 1.45, 1.5)
    m.tube('sleeve', [wrist + d * 0.22, wrist + d * 0.3, wrist + d * 0.55, wrist + d * 0.62, elbow, far], [1.5, 1.75, 1.85, 2.1, 2.35, 2.75], 16)

def irons(m, rear_x, front_x, z, base_z):
    """notch and post with their tops at height z"""
    for s in (-1, 1):
        m.box('black', rear_x - 0.3, rear_x + 0.3, s * 0.34 - 0.2, s * 0.34 + 0.2, base_z, z + 0.04, 0.08)
        if front_x - rear_x > 8:      # protective ears only suit long guns
            m.box('black', front_x - 0.25, front_x + 0.25, s * 0.5 - 0.09, s * 0.5 + 0.09, base_z - 0.3, z + 0.1, 0.06)
    m.box('black', rear_x - 0.3, rear_x + 0.3, -0.54, 0.54, base_z, z - 0.55, 0.08)
    m.box('black', front_x - 0.2, front_x + 0.2, -0.1, 0.1, base_z - 0.3, z, 0.03)
    m.box('optic_red', front_x - 0.215, front_x - 0.195, -0.07, 0.07, z - 0.14, z, 0.0)

def screws(m, pts, y, r=0.22):
    for x, z in pts:
        for s in (-1, 1):
            m.cyl('steel', (x, s * (y - 0.1), z), (x, s * (y + 0.06), z), r, n=10)

def rail(m, x0, x1, z, w=0.55):
    m.box('black', x0, x1, -w * 0.75, w * 0.75, z - 0.02, z + 0.12, 0.03)
    k = x0 + 0.1
    while k + 0.35 < x1:
        m.box('black', k, k + 0.35, -w, w, z + 0.08, z + 0.27, 0.06)
        k += 0.6

def trigger(m, x0, x1, z, mat='black'):
    """guard loop and curved trigger"""
    m.tube(mat, [(x0, 0, z), (x0 + 0.2, 0, z - 1.1), (x1 - 0.3, 0, z - 1.2), (x1 + 0.1, 0, z - 0.2)], [0.16] * 4, 8)
    m.tube('steel', [(x0 + 0.95, 0, z + 0.1), (x0 + 0.8, 0, z - 0.4), (x0 + 1.05, 0, z - 0.85)], [0.17, 0.14, 0.1], 8)

def hollow(m, mat, z, r_in, profile, n=28):
    """open tube along x: profile is (x, outer radius) pairs, r_in the bore"""
    t = np.linspace(0, 2 * math.pi, n + 1)
    out = np.stack((np.zeros_like(t), np.cos(t), np.sin(t)), 1)
    U = np.stack((np.tile(t / (2 * math.pi) * 2, (2, 1)), np.array([[0.0] * len(t), [0.3] * len(t)])), -1)
    def band(name, x0, r0, x1, r1, nrm):
        P = np.stack([out * r + (x, 0, z) for x, r in ((x0, r0), (x1, r1))])
        m.grid(name, P, np.stack((nrm, nrm)), U)
    for (x0, r0), (x1, r1) in zip(profile, profile[1:]):
        slope = (r0 - r1) / max(x1 - x0, 1e-6)
        nrm = out + (slope, 0, 0)
        band(mat, x0, r0, x1, r1, nrm / np.linalg.norm(nrm, axis=1, keepdims=True))
    (xa, ra), (xb, rb) = profile[0], profile[-1]
    band('black', xa, r_in, xb, r_in, -out)                             # inside of the bore
    for x, r, face in ((xa, ra, -1.0), (xb, rb, 1.0)):                  # lens rims
        band('black', x, r_in, x, r, np.tile((face, 0.0, 0.0), (len(t), 1)))

def rifle(m):
    m.plate('gunmetal', [(-4.1, 0.25), (6, 0.25), (6, 2.0), (5.3, 2.3), (-3.2, 2.3), (-4.1, 1.8)], -0.82, 0.82, 0.24)
    m.plate('gunmetal', [(-3.9, 0.3), (-3.4, -0.9), (-1.3, -1.15), (-0.5, -0.6), (2.1, -0.6), (2.2, -1.5), (4.6, -1.5), (4.9, 0.3)], -0.72, 0.72, 0.18)
    m.loft('polymer', [((6, 0, 1.2), (0, 1.08, 0), (0, 0, 1.15)), ((6.5, 0, 1.2), (0, 1.15, 0), (0, 0, 1.2)),
                       ((12.8, 0, 1.2), (0, 1.0, 0), (0, 0, 1.05)), ((13.5, 0, 1.25), (0, 0.8, 0), (0, 0, 0.85))], 20)
    for k in range(6):
        for s in (-1, 1):
            m.box('black', 6.9 + k * 1.0, 7.5 + k * 1.0, s * 1.06 - 0.06, s * 1.06 + 0.06, 0.95, 1.45, 0.05)
    rail(m, -3.4, 0.0, 2.27); rail(m, 6.4, 10.6, 2.33)
    m.cyl('steel', (6, 0, 1.3), (6.3, 0, 1.3), 1.15)
    m.cyl('gunmetal', (13.5, 0, 1.3), (18, 0, 1.3), 0.34)
    m.cyl('black', (15.2, 0, 1.3), (16.0, 0, 1.3), 0.52)
    m.cyl('black', (18, 0, 1.3), (19.6, 0, 1.3), 0.52)
    for k in range(3):
        m.cyl('gunmetal', (18.25 + k * 0.42, 0, 1.3), (18.45 + k * 0.42, 0, 1.3), 0.62)
    m.plate('polymer', [(-0.5, -0.5), (1.25, -0.7), (0.7, -2.0), (0.2, -3.9), (-1.6, -3.8), (-1.0, -2.0), (-1.1, -0.8)], -0.6, 0.6, 0.28)
    m.plate('gunmetal', [(2.35, -1.3), (4.45, -1.3), (4.8, -3.0), (5.6, -4.9), (3.6, -5.55), (2.75, -3.6), (2.35, -2.4)], -0.5, 0.5, 0.14)
    m.plate('black', [(3.5, -5.55), (5.7, -4.85), (5.9, -5.3), (3.65, -6.05)], -0.6, 0.6, 0.12)
    trigger(m, 0.9, 2.3, -0.6, 'gunmetal')
    m.cyl('black', (-4, 0, 1.45), (-7.2, 0, 1.45), 0.55)
    m.plate('polymer', [(-6.2, 2.0), (-11.6, 2.1), (-11.9, -1.5), (-10.6, -1.5), (-8.8, 0.1), (-6.2, 0.6)], -0.72, 0.72, 0.3)
    m.plate('black', [(-11.6, 2.25), (-12.3, 2.15), (-12.5, -1.55), (-11.9, -1.6)], -0.85, 0.85, 0.18)
    screws(m, [(-3.1, 0.7), (4.4, 0.55), (-0.4, 0.0)], 0.82)
    m.box('black', 0.8, 3.6, -0.86, -0.78, 1.0, 1.75, 0.03)          # ejection port
    m.cyl('black', (-1.0, -0.7, 1.8), (-1.6, -1.05, 1.8), 0.3)
    m.box('black', -4.5, -3.9, -0.7, 0.7, 1.95, 2.3, 0.12)           # charging handle
def smg(m):
    m.loft('gunmetal', [((-4, 0, 1.2), (0, 0.72, 0), (0, 0, 0.95)), ((-3.6, 0, 1.2), (0, 0.86, 0), (0, 0, 1.05)),
                        ((6.2, 0, 1.2), (0, 0.86, 0), (0, 0, 1.05)), ((6.6, 0, 1.2), (0, 0.7, 0), (0, 0, 0.9))], 20)
    m.plate('polymer', [(-3.2, 0.5), (-2.6, -0.9), (2.0, -0.9), (2.4, -1.6), (4.4, -1.6), (4.6, 0.5)], -0.72, 0.72, 0.18)
    m.loft('polymer', [((6.5, 0, 0.9), (0, 0.9, 0), (0, 0, 1.0)), ((7.2, 0, 0.8), (0, 1.1, 0), (0, 0, 1.15)),
                       ((10.0, 0, 0.9), (0, 0.95, 0), (0, 0, 1.0)), ((10.6, 0, 1.1), (0, 0.65, 0), (0, 0, 0.65))], 18)
    m.cyl('gunmetal', (10.5, 0, 1.2), (13.0, 0, 1.2), 0.34)
    m.cyl('black', (12.4, 0, 1.2), (13.6, 0, 1.2), 0.5)
    m.cyl('gunmetal', (-1, 0, 2.3), (9, 0, 2.3), 0.34)
    m.tube('steel', [(5.5, 0.3, 2.35), (5.5, 1.3, 2.4)], [0.2, 0.28], 8)
    m.plate('polymer', [(-0.5, -0.6), (1.25, -0.7), (0.75, -2.0), (0.35, -3.7), (-1.45, -3.6), (-0.95, -2.0), (-1.05, -0.8)], -0.6, 0.6, 0.28)
    m.plate('black', [(2.6, -1.4), (4.2, -1.4), (4.45, -3.3), (5.35, -5.8), (3.75, -6.3), (2.95, -3.9), (2.6, -2.4)], -0.42, 0.42, 0.12)
    trigger(m, 0.9, 2.5, -0.9)
    for s in (-0.7, 0.7):
        m.cyl('gunmetal', (-4, s, 1.0), (-9.5, s, 1.0), 0.22, n=10)
    m.plate('black', [(-9.3, 1.8), (-10.2, 1.7), (-10.4, -1.5), (-9.5, -1.6)], -1.0, 1.0, 0.25)
    screws(m, [(-2.4, 0.9), (4.0, 0.9)], 0.86)
    m.box('black', 0.4, 3.0, -0.92, -0.82, 1.0, 1.6, 0.03)

def shotgun(m):
    m.plate('gunmetal', [(-4.2, -0.3), (3.2, -0.45), (4.0, 0.0), (4.0, 1.9), (3.4, 2.1), (-3.0, 2.1), (-4.2, 1.4)], -0.82, 0.82, 0.3)
    m.cyl('gunmetal', (4, 0, 1.5), (19, 0, 1.5), 0.52)
    m.cyl('black', (18.6, 0, 1.5), (19.15, 0, 1.5), 0.6)
    m.cyl('black', (4, 0, 0.3), (16.5, 0, 0.3), 0.47)
    m.cyl('steel', (16.4, 0, 0.3), (17.0, 0, 0.3), 0.55)
    m.box('black', 15.4, 16.0, -0.3, 0.3, 0.4, 1.5, 0.1)
    m.loft('polymer', [((6.4, 0, 0.35), (0, 0.6, 0), (0, 0, 0.6)), ((6.9, 0, 0.3), (0, 0.98, 0), (0, 0, 0.98)),
                       ((12.1, 0, 0.3), (0, 0.98, 0), (0, 0, 0.98)), ((12.7, 0, 0.35), (0, 0.6, 0), (0, 0, 0.6))], 20)
    for k in range(7):
        m.cyl('black', (7.2 + k * 0.72, 0, 0.3), (7.5 + k * 0.72, 0, 0.3), 1.05, n=20)
    m.plate('polymer', [(-0.6, -0.2), (1.2, -0.4), (0.3, -1.8), (-0.6, -3.6), (-2.3, -3.2), (-1.3, -1.6), (-1.4, -0.4)], -0.6, 0.6, 0.28)
    m.plate('wood', [(-3.9, 1.3), (-6.0, 1.0), (-11.6, 0.4), (-11.4, -3.3), (-9.6, -3.2), (-6.5, -1.2), (-3.9, -0.4)], -0.72, 0.72, 0.36)
    m.plate('black', [(-11.5, 0.55), (-12.2, 0.45), (-12.0, -3.35), (-11.3, -3.4)], -0.8, 0.8, 0.2)
    trigger(m, 0.8, 2.6, -0.35, 'gunmetal')
    screws(m, [(-3.0, 0.3), (2.4, 0.3)], 0.82)
    m.box('black', -0.8, 2.6, -0.87, -0.78, 0.8, 1.6, 0.03)
    for k in range(4):
        m.cyl('shell', (-2.5 + k * 1.1, 0.98, 0.4), (-1.6 + k * 1.1, 0.98, 0.4), 0.34, n=12)
        m.cyl('brass', (-1.6 + k * 1.1, 0.98, 0.4), (-1.35 + k * 1.1, 0.98, 0.4), 0.36, n=12)

def sniper(m):
    m.plate('fde', [(-5.2, 1.3), (-3.0, 1.55), (6, 1.55), (12.0, 1.25), (12.2, 0.2), (7.0, -0.35), (4.8, -0.6), (1.2, -0.6), (-0.8, -1.2), (-3.0, -1.0), (-5.2, -0.6)], -0.86, 0.86, 0.34)
    m.plate('fde', [(-5.0, 1.3), (-7.0, 1.0), (-8.0, 1.4), (-11.0, 1.4), (-12.6, 1.0), (-12.8, -3.3), (-11.2, -3.2), (-8.0, -1.6), (-5.0, -0.7)], -0.72, 0.72, 0.34)
    m.plate('black', [(-12.6, 1.05), (-13.4, 0.9), (-13.5, -3.35), (-12.6, -3.4)], -0.82, 0.82, 0.22)
    m.plate('fde', [(-0.6, -0.8), (1.0, -0.6), (0.4, -2.0), (-0.3, -3.6), (-1.9, -3.3), (-1.2, -2.0), (-1.4, -1.0)], -0.6, 0.6, 0.28)
    m.cyl('gunmetal', (-3, 0, 1.8), (5, 0, 1.8), 0.68)
    m.cyl('gunmetal', (5, 0, 1.7), (9, 0, 1.7), 0.55)
    m.cyl('gunmetal', (9, 0, 1.7), (24, 0, 1.7), 0.38)
    m.cyl('black', (23, 0, 1.7), (25.5, 0, 1.7), 0.62)
    for k in range(3):
        m.box('steel', 23.5 + k * 0.6, 23.75 + k * 0.6, -0.66, 0.66, 1.55, 1.85, 0.05)
    m.plate('black', [(1.6, -0.5), (4.4, -0.5), (4.5, -2.2), (1.8, -2.3)], -0.52, 0.52, 0.14)
    trigger(m, 0.4, 1.9, -0.65)
    rail(m, -2.8, 4.6, 2.38, 0.42)
    for x in (-1.0, 3.5):
        m.box('black', x, x + 0.8, -0.45, 0.45, 2.4, 3.2, 0.12)
        m.cyl('gunmetal', (x, 0, 3.8), (x + 0.8, 0, 3.8), 0.86)
    m.cyl('black', (-3, 0, 3.8), (6, 0, 3.8), 0.68)
    m.cyl('black', (6, 0, 3.8), (8.0, 0, 3.8), 0.68, 1.2)
    m.cyl('black', (8.0, 0, 3.8), (9.2, 0, 3.8), 1.2)
    m.cyl('black', (-4.6, 0, 3.8), (-3, 0, 3.8), 0.95, 0.68)
    m.cyl('black', (-5.4, 0, 3.8), (-4.6, 0, 3.8), 0.95)
    m.cyl('lens', (9.15, 0, 3.8), (9.28, 0, 3.8), 0.98)
    m.cyl('lens', (-5.48, 0, 3.8), (-5.38, 0, 3.8), 0.72)
    m.cyl('black', (1.2, 0, 4.3), (1.2, 0, 5.15), 0.45)
    m.cyl('black', (1.2, -0.5, 3.8), (1.2, -1.35, 3.8), 0.45)
    m.tube('steel', [(-1.5, -0.6, 1.8), (-1.6, -1.8, 1.4), (-1.6, -2.4, 0.8)], [0.24, 0.22, 0.2], 10)
    m.tube('black', [(-1.6, -2.45, 0.75), (-1.6, -2.65, 0.55)], [0.42, 0.42], 10)
    screws(m, [(-4.0, 0.3), (6.0, 0.6)], 0.86)

def lmg(m):
    m.plate('gunmetal', [(-5.1, -0.6), (6.4, -0.6), (7.0, 0.0), (7.0, 2.3), (-4.2, 2.3), (-5.1, 1.6)], -1.18, 1.18, 0.3)
    m.plate('polymer', [(-3.2, 2.2), (3.4, 2.2), (2.8, 2.75), (-2.6, 2.75)], -1.28, 1.28, 0.22)
    m.loft('polymer', [((7, 0, 0.5), (0, 1.1, 0), (0, 0, 0.9)), ((7.6, 0, 0.4), (0, 1.3, 0), (0, 0, 1.0)),
                       ((11.8, 0, 0.5), (0, 1.15, 0), (0, 0, 0.85)), ((12.6, 0, 0.6), (0, 0.8, 0), (0, 0, 0.6))], 18)
    m.cyl('gunmetal', (7, 0, 1.8), (19.5, 0, 1.8), 0.52)
    for k in range(6):
        m.cyl('black', (8.2 + k * 0.8, 0, 1.8), (8.55 + k * 0.8, 0, 1.8), 0.72)
    m.cyl('black', (19.5, 0, 1.8), (21.5, 0, 1.8), 0.72)
    m.tube('black', [(8, 0, 2.6), (9, 0.2, 3.4), (12, 0.3, 3.4), (13.0, 0, 2.3)], [0.25] * 4, 8)
    m.plate('fde', [(0.5, -0.8), (6.0, -0.8), (6.2, -4.4), (5.5, -4.9), (1.0, -4.9), (0.4, -4.2)], -0.9, 3.2, 0.45)
    for k in range(7):
        m.cyl('brass', (1.3 + k * 0.5, 1.1, -0.9 + k * 0.17), (1.3 + k * 0.5, 2.3, -0.75 + k * 0.17), 0.21, n=8)
    m.plate('polymer', [(-0.8, -0.6), (1.0, -0.7), (0.5, -2.0), (0.0, -3.9), (-1.8, -3.7), (-1.2, -2.0), (-1.3, -0.8)], -0.64, 0.64, 0.3)
    trigger(m, 0.8, 2.3, -0.6)
    m.plate('polymer', [(-5.0, 1.9), (-12.6, 1.8), (-12.7, -2.1), (-10.8, -2.0), (-8.0, -0.4), (-5.0, -0.4)], -0.85, 0.85, 0.36)
    for s in (-1, 1):
        m.tube('black', [(13, s * 0.6, 0.8), (18.5, s * 1.4, -1.4)], [0.26, 0.22], 8)
        m.box('black', 18.0, 19.2, s * 1.4 - 0.3, s * 1.4 + 0.3, -1.7, -1.3, 0.1)
    screws(m, [(-4.0, 0.3), (-1.0, 1.4), (4.0, 1.4), (6.0, 0.3)], 1.18)

def pistol(m):
    m.plate('steel', [(-2.3, 0.65), (5.2, 0.65), (5.2, 1.8), (4.8, 2.1), (-1.9, 2.1), (-2.3, 1.7)], -0.55, 0.55, 0.18)
    m.plate('polymer', [(-2.2, 0.7), (4.9, 0.7), (4.8, -0.05), (1.9, -0.1), (0.6, -0.4), (-1.6, -0.1)], -0.5, 0.5, 0.14)
    m.plate('polymer', [(-1.6, 0.1), (0.7, 0.0), (0.0, -1.9), (-0.5, -3.7), (-2.6, -3.4), (-1.9, -1.8), (-2.3, 0.2)], -0.58, 0.58, 0.26)
    m.plate('black', [(-2.65, -3.4), (-0.4, -3.7), (-0.45, -4.1), (-2.75, -3.8)], -0.62, 0.62, 0.1)
    for k in range(5):
        for s in (-1, 1):
            m.box('black', -2.0 + k * 0.36, -1.82 + k * 0.36, s * 0.55 - 0.03, s * 0.55 + 0.03, 0.9, 1.9, 0.02)
    m.cyl('black', (5.2, 0, 1.4), (5.55, 0, 1.4), 0.34)
    m.box('black', 0.8, 2.8, -0.58, -0.52, 1.25, 1.9, 0.02)
    trigger(m, 0.2, 2.2, -0.05, 'polymer')
    m.cyl('black', (-2.2, 0, 1.9), (-2.6, 0, 2.3), 0.3)
    screws(m, [(-0.9, -1.6), (0.6, 0.35)], 0.57, 0.18)

def magnum(m):
    m.plate('gunmetal', [(-1.9, -0.3), (2.7, -0.3), (2.7, 2.1), (-1.0, 2.15), (-1.9, 1.3)], -0.48, 0.48, 0.16)
    m.cyl('steel', (-0.6, 0, 0.8), (2.2, 0, 0.8), 1.05, n=24)
    for k in range(6):
        a = k * math.pi / 3
        m.cyl('black', (-0.3, math.cos(a) * 0.92, 0.8 + math.sin(a) * 0.92), (1.3, math.cos(a) * 0.92, 0.8 + math.sin(a) * 0.92), 0.22, n=8)
    m.cyl('brass', (-0.72, 0, 0.8), (-0.6, 0, 0.8), 0.95)
    m.cyl('steel', (2.4, 0, 1.55), (8.4, 0, 1.55), 0.46)
    m.cyl('black', (8.35, 0, 1.55), (8.45, 0, 1.55), 0.26)
    m.plate('steel', [(2.5, 0.55), (7.8, 0.55), (8.3, 1.2), (2.5, 1.2)], -0.3, 0.3, 0.12)
    m.box('steel', 2.4, 8.3, -0.2, 0.2, 1.9, 2.3, 0.08)
    m.plate('wood', [(-1.8, 0.3), (-0.6, -0.3), (-1.0, -1.6), (-1.5, -3.8), (-3.6, -3.3), (-2.9, -1.4), (-2.9, 0.2)], -0.64, 0.64, 0.4)
    trigger(m, -0.1, 1.8, -0.2, 'gunmetal')
    m.tube('steel', [(-1.6, 0, 1.6), (-2.3, 0, 2.3), (-2.9, 0, 2.4)], [0.3, 0.22, 0.2], 8)
    screws(m, [(-2.0, -1.5)], 0.66, 0.26)

def knife(m):
    m.loft('polymer', [((-2.6, 0, 0), (0, 0.45, 0), (0, 0, 0.75)), ((-1.8, 0, 0), (0, 0.55, 0), (0, 0, 0.7)),
                       ((0.2, 0, 0), (0, 0.48, 0), (0, 0, 0.62)), ((1.4, 0, 0), (0, 0.5, 0), (0, 0, 0.75))], 14)
    for k in range(5):
        m.cyl('black', (-1.7 + k * 0.6, 0, 0), (-1.5 + k * 0.6, 0, 0), 0.66)
    m.box('black', 1.4, 1.9, -0.6, 0.6, -1.2, 1.2, 0.2)
    m.plate('steel', [(1.9, -0.6), (8.4, -0.65), (10.6, 0.55), (10.4, 0.75), (7.8, 0.75), (1.9, 0.75)], -0.14, 0.14, 0.11)
    m.box('black', 2.4, 7.4, -0.15, 0.15, 0.12, 0.34, 0.05)

# ---- the unlockable guns
def grip(m, x=0.0, mat='polymer'):
    m.plate(mat, [(x - 0.5, -0.5), (x + 1.25, -0.7), (x + 0.7, -2.0), (x + 0.2, -3.9), (x - 1.6, -3.8), (x - 1.0, -2.0), (x - 1.1, -0.8)], -0.6, 0.6, 0.28)

def ak(m):
    m.plate('gunmetal', [(-4.2, -0.4), (5.6, -0.4), (5.6, 1.7), (4.6, 2.15), (-2.8, 2.15), (-4.2, 1.5)], -0.76, 0.76, 0.22)
    m.loft('wood', [((5.6, 0, 0.75), (0, 0.9, 0), (0, 0, 0.85)), ((6.2, 0, 0.7), (0, 1.12, 0), (0, 0, 1.05)),
                    ((10.6, 0, 0.9), (0, 0.9, 0), (0, 0, 0.8)), ((11.0, 0, 1.0), (0, 0.7, 0), (0, 0, 0.6))], 18)
    m.loft('wood', [((5.8, 0, 2.15), (0, 0.6, 0), (0, 0, 0.42)), ((10.6, 0, 2.15), (0, 0.55, 0), (0, 0, 0.38))], 14)
    m.cyl('gunmetal', (10.8, 0, 1.2), (18.2, 0, 1.2), 0.34)
    m.cyl('gunmetal', (10.8, 0, 2.15), (14.6, 0, 2.15), 0.26)
    m.box('black', 14.4, 15.4, -0.36, 0.36, 1.0, 2.5, 0.08)
    m.cyl('black', (17.6, 0, 1.2), (19.2, 0, 1.2), 0.5)
    m.plate('black', [(2.3, -0.4), (4.5, -0.4), (5.2, -2.4), (6.9, -4.6), (8.4, -5.8), (7.0, -6.9), (5.2, -5.4), (3.4, -3.0)], -0.5, 0.5, 0.14)
    grip(m, 0.0, 'wood')
    trigger(m, 0.9, 2.3, -0.4, 'gunmetal')
    m.plate('wood', [(-4.2, 1.5), (-10.6, 0.9), (-11.4, 0.7), (-11.4, -2.6), (-9.8, -2.6), (-4.2, -0.4)], -0.64, 0.64, 0.32)
    m.plate('black', [(-11.3, 0.8), (-12.0, 0.7), (-12.0, -2.65), (-11.3, -2.7)], -0.72, 0.72, 0.16)
    screws(m, [(-3.0, 0.6), (3.6, 0.5)], 0.76)
    m.tube('steel', [(1.6, -0.75, 1.5), (1.8, -1.6, 1.4)], [0.2, 0.26], 8)

def fal(m):
    m.plate('gunmetal', [(-4.6, -0.5), (6.0, -0.5), (6.0, 1.9), (5.2, 2.25), (-3.6, 2.25), (-4.6, 1.6)], -0.82, 0.82, 0.24)
    m.loft('fde', [((6.0, 0, 0.9), (0, 1.0, 0), (0, 0, 1.1)), ((6.6, 0, 0.9), (0, 1.12, 0), (0, 0, 1.2)),
                   ((13.4, 0, 1.0), (0, 0.95, 0), (0, 0, 1.0)), ((14.0, 0, 1.1), (0, 0.7, 0), (0, 0, 0.75))], 20)
    rail(m, -3.4, 5.0, 2.22)
    m.cyl('gunmetal', (13.8, 0, 1.3), (21.5, 0, 1.3), 0.36)
    m.cyl('black', (21.0, 0, 1.3), (23.4, 0, 1.3), 0.52)
    m.plate('black', [(2.2, -0.5), (5.0, -0.5), (5.3, -4.0), (2.7, -4.2)], -0.56, 0.56, 0.16)
    grip(m)
    trigger(m, 0.9, 2.2, -0.5, 'gunmetal')
    m.plate('fde', [(-4.6, 1.8), (-12.2, 1.7), (-12.4, -2.6), (-11.0, -2.6), (-8.4, -0.4), (-4.6, -0.3)], -0.68, 0.68, 0.32)
    m.plate('black', [(-12.3, 1.8), (-13.0, 1.7), (-13.1, -2.65), (-12.35, -2.7)], -0.78, 0.78, 0.18)
    screws(m, [(-3.4, 0.6), (4.8, 0.6)], 0.82)

def uzi(m):
    m.plate('gunmetal', [(-3.4, -0.5), (5.4, -0.5), (5.4, 2.0), (4.9, 2.25), (-3.0, 2.25), (-3.4, 1.8)], -0.8, 0.8, 0.2)
    m.cyl('black', (5.4, 0, 1.2), (6.6, 0, 1.2), 0.6)
    m.cyl('gunmetal', (6.5, 0, 1.2), (8.6, 0, 1.2), 0.34)
    m.plate('polymer', [(-0.9, -0.5), (1.1, -0.5), (0.5, -3.6), (-1.6, -3.4)], -0.62, 0.62, 0.24)
    m.plate('black', [(-0.6, -3.4), (0.4, -3.5), (0.0, -6.6), (-1.1, -6.5)], -0.4, 0.4, 0.1)
    m.plate('polymer', [(2.8, -0.5), (5.2, -0.5), (5.0, -1.5), (3.0, -1.5)], -0.7, 0.7, 0.2)
    trigger(m, 0.9, 2.5, -0.5)
    for sd in (-0.6, 0.6):
        m.cyl('gunmetal', (-3.4, sd, 1.4), (-6.0, sd, 1.4), 0.2, n=10)
    m.plate('black', [(-5.9, 2.0), (-6.7, 1.9), (-6.8, -0.9), (-6.0, -1.0)], -0.85, 0.85, 0.22)
    screws(m, [(-2.4, 0.5), (4.2, 0.5)], 0.8)
    m.box('black', -0.5, 2.5, -0.84, -0.76, 1.1, 1.7, 0.03)

def p90(m):
    m.plate('polymer', [(-9.0, 1.9), (7.4, 1.9), (8.4, 0.9), (7.4, -0.2), (4.2, -0.8), (3.0, -2.6), (1.8, -2.4), (2.2, -0.8),
                        (1.0, -1.2), (0.2, -3.4), (-1.8, -3.2), (-1.4, -1.4), (-3.0, -0.8), (-6.0, -2.4), (-9.6, -2.0)], -0.95, 0.95, 0.4)
    m.plate('black', [(-6.4, 1.9), (3.6, 1.9), (3.2, 2.55), (-6.0, 2.55)], -0.66, 0.66, 0.2)
    for k in range(9):
        m.box('brass', -5.4 + k * 0.9, -5.0 + k * 0.9, -0.69, 0.69, 2.05, 2.35, 0.04)
    rail(m, 3.8, 6.8, 1.9)
    m.cyl('gunmetal', (8.2, 0, 1.0), (10.4, 0, 1.0), 0.34)
    m.cyl('black', (10.0, 0, 1.0), (11.0, 0, 1.0), 0.46)
    trigger(m, 0.9, 2.4, -0.9)
    screws(m, [(-7.6, 0.4), (5.8, 0.6)], 0.95)

def aa12(m):
    m.plate('gunmetal', [(-5.0, -0.6), (6.4, -0.6), (6.4, 2.2), (5.4, 2.5), (-4.2, 2.5), (-5.0, 1.8)], -1.0, 1.0, 0.34)
    m.loft('polymer', [((6.4, 0, 0.8), (0, 1.05, 0), (0, 0, 1.35)), ((7.0, 0, 0.8), (0, 1.25, 0), (0, 0, 1.5)),
                       ((12.4, 0, 0.9), (0, 1.15, 0), (0, 0, 1.3)), ((13.0, 0, 1.0), (0, 0.85, 0), (0, 0, 0.95))], 20)
    m.cyl('gunmetal', (12.8, 0, 1.4), (18.4, 0, 1.4), 0.62)
    m.cyl('black', (17.8, 0, 1.4), (18.9, 0, 1.4), 0.75)
    m.cyl('black', (3.6, -1.1, -2.6), (3.6, 1.1, -2.6), 2.25, n=28)
    m.cyl('steel', (3.6, -1.18, -2.6), (3.6, 1.18, -2.6), 0.5)
    m.box('black', 2.4, 4.8, -0.6, 0.6, -0.9, -0.4, 0.1)
    grip(m, -0.4)
    trigger(m, 0.4, 1.6, -0.6, 'gunmetal')
    m.plate('polymer', [(-5.0, 2.2), (-11.6, 2.0), (-11.8, -2.2), (-9.8, -2.2), (-7.6, -0.4), (-5.0, -0.5)], -0.85, 0.85, 0.38)
    rail(m, -3.6, 4.6, 2.48, 0.5)
    screws(m, [(-3.8, 0.5), (5.2, 0.8)], 1.0)

def dragunov(m):
    m.plate('gunmetal', [(-4.4, -0.4), (5.6, -0.4), (5.6, 1.7), (4.4, 2.15), (-3.4, 2.15), (-4.4, 1.5)], -0.72, 0.72, 0.22)
    m.loft('wood', [((5.6, 0, 0.8), (0, 0.85, 0), (0, 0, 0.9)), ((6.2, 0, 0.8), (0, 0.98, 0), (0, 0, 1.0)),
                    ((12.4, 0, 1.0), (0, 0.72, 0), (0, 0, 0.75)), ((13.0, 0, 1.1), (0, 0.55, 0), (0, 0, 0.55))], 16)
    m.cyl('gunmetal', (12.8, 0, 1.3), (25.0, 0, 1.3), 0.3)
    m.cyl('black', (23.6, 0, 1.3), (26.4, 0, 1.3), 0.48)
    m.plate('black', [(2.2, -0.4), (4.8, -0.4), (5.5, -2.8), (3.0, -3.2)], -0.5, 0.5, 0.14)
    grip(m, -0.3, 'wood')
    trigger(m, 0.6, 2.0, -0.4, 'gunmetal')
    m.plate('wood', [(-4.4, 1.5), (-7.0, 1.2), (-8.0, 1.6), (-13.0, 1.5), (-13.2, -3.2), (-11.4, -3.2), (-6.2, -1.6), (-4.4, -0.4)], -0.6, 0.6, 0.3)
    m.plate('wood', [(-6.6, -0.2), (-10.4, -0.3), (-10.8, -2.0), (-7.4, -1.1)], -0.66, 0.66, 0.1)
    for x in (-1.6, 2.6):
        m.box('black', x, x + 0.7, -0.4, 0.4, 2.1, 3.1, 0.1)
    m.cyl('black', (-3.4, 0, 3.6), (4.2, 0, 3.6), 0.62)
    m.cyl('black', (4.2, 0, 3.6), (6.4, 0, 3.6), 0.62, 1.0)
    m.cyl('black', (-5.2, 0, 3.6), (-3.4, 0, 3.6), 0.9, 0.62)
    m.cyl('lens', (6.35, 0, 3.6), (6.5, 0, 3.6), 0.85)
    m.cyl('lens', (-5.3, 0, 3.6), (-5.2, 0, 3.6), 0.7)

def barrett(m):
    m.plate('fde', [(-6.0, -0.8), (8.0, -0.8), (9.6, 0.2), (9.6, 2.0), (8.4, 2.5), (-4.4, 2.5), (-6.0, 1.8)], -1.05, 1.05, 0.34)
    m.cyl('gunmetal', (9.4, 0, 1.4), (26.0, 0, 1.4), 0.62)
    for k in range(5):
        m.cyl('black', (10.4 + k * 1.2, 0, 1.4), (11.0 + k * 1.2, 0, 1.4), 0.72)
    m.box('black', 26.0, 29.2, -1.15, 1.15, 0.7, 2.1, 0.25)
    for k in range(3):
        m.box('steel', 26.5 + k * 0.95, 26.9 + k * 0.95, -1.2, 1.2, 0.95, 1.85, 0.06)
    m.plate('black', [(2.4, -0.8), (6.2, -0.8), (6.4, -4.2), (2.8, -4.4)], -0.72, 0.72, 0.2)
    grip(m, -0.4)
    trigger(m, 0.4, 1.9, -0.8, 'gunmetal')
    m.plate('fde', [(-6.0, 2.0), (-13.4, 1.8), (-13.6, -3.4), (-11.4, -3.4), (-8.6, -1.4), (-6.0, -0.8)], -0.85, 0.85, 0.38)
    m.plate('black', [(-13.5, 1.9), (-14.4, 1.8), (-14.5, -3.45), (-13.55, -3.5)], -0.95, 0.95, 0.2)
    rail(m, -3.6, 7.6, 2.48, 0.6)
    for x in (-1.4, 3.6):
        m.box('black', x, x + 0.9, -0.55, 0.55, 2.5, 3.4, 0.12)
    m.cyl('black', (-3.6, 0, 4.2), (6.6, 0, 4.2), 0.8)
    m.cyl('black', (6.6, 0, 4.2), (9.0, 0, 4.2), 0.8, 1.4)
    m.cyl('black', (9.0, 0, 4.2), (10.2, 0, 4.2), 1.4)
    m.cyl('black', (-6.0, 0, 4.2), (-3.6, 0, 4.2), 1.1, 0.8)
    m.cyl('lens', (10.15, 0, 4.2), (10.3, 0, 4.2), 1.18)
    m.cyl('lens', (-6.1, 0, 4.2), (-6.0, 0, 4.2), 0.85)
    m.cyl('black', (1.4, 0, 4.9), (1.4, 0, 5.8), 0.5)
    for sd in (-1, 1):
        m.tube('black', [(15, sd * 0.7, 0.8), (21, sd * 2.0, -2.4)], [0.34, 0.28], 8)
    screws(m, [(-4.2, 0.4), (7.0, 0.6)], 1.05)

def rpd(m):
    m.plate('gunmetal', [(-5.0, -0.5), (6.0, -0.5), (6.6, 0.2), (6.6, 2.1), (-4.0, 2.1), (-5.0, 1.4)], -0.95, 0.95, 0.28)
    m.loft('wood', [((6.6, 0, 0.7), (0, 0.95, 0), (0, 0, 0.9)), ((7.2, 0, 0.6), (0, 1.15, 0), (0, 0, 1.05)),
                    ((11.4, 0, 0.9), (0, 0.9, 0), (0, 0, 0.75))], 16)
    m.cyl('gunmetal', (6.6, 0, 1.6), (21.0, 0, 1.6), 0.42)
    m.cyl('gunmetal', (11.2, 0, 0.7), (17.0, 0, 0.7), 0.28)
    m.cyl('black', (20.4, 0, 1.6), (22.2, 0, 1.6), 0.55)
    m.cyl('fde', (3.2, -1.15, -2.8), (3.2, 1.15, -2.8), 2.4, n=28)
    m.cyl('black', (3.2, -1.22, -2.8), (3.2, 1.22, -2.8), 0.45)
    m.box('black', 2.0, 4.4, -0.7, 0.7, -0.9, -0.4, 0.1)
    for k in range(4):
        m.cyl('brass', (1.6 + k * 0.5, -0.95, -0.6), (1.6 + k * 0.5, -1.5, -0.75), 0.18, n=8)
    grip(m, -0.4, 'wood')
    trigger(m, 0.4, 1.8, -0.5, 'gunmetal')
    m.plate('wood', [(-5.0, 1.4), (-12.2, 1.2), (-12.4, -2.8), (-10.4, -2.8), (-7.6, -0.9), (-5.0, -0.5)], -0.7, 0.7, 0.34)
    for sd in (-1, 1):
        m.tube('black', [(14, sd * 0.5, 0.4), (19.6, sd * 1.3, -1.6)], [0.24, 0.2], 8)
    screws(m, [(-3.8, 0.4), (4.4, 1.0)], 0.95)

def glock(m):
    m.plate('gunmetal', [(-2.2, 0.75), (5.0, 0.75), (5.0, 2.0), (4.7, 2.15), (-2.0, 2.15), (-2.2, 1.9)], -0.56, 0.56, 0.12)
    m.plate('polymer', [(-2.1, 0.8), (4.8, 0.8), (4.7, -0.1), (1.9, -0.15), (0.6, -0.4), (-1.5, -0.1)], -0.52, 0.52, 0.14)
    m.plate('polymer', [(-1.5, 0.1), (0.7, 0.0), (-0.2, -3.7), (-2.5, -3.4)], -0.58, 0.58, 0.24)
    m.plate('black', [(-2.2, -3.4), (-0.4, -3.7), (-0.9, -5.9), (-2.8, -5.6)], -0.46, 0.46, 0.1)
    for k in range(4):
        for sd in (-1, 1):
            m.box('black', -1.9 + k * 0.34, -1.74 + k * 0.34, sd * 0.56 - 0.03, sd * 0.56 + 0.03, 1.0, 1.9, 0.02)
    m.cyl('black', (5.0, 0, 1.45), (5.35, 0, 1.45), 0.32)
    trigger(m, 0.2, 2.2, -0.05, 'polymer')
    screws(m, [(-0.9, -1.6)], 0.57, 0.18)

def deagle(m):
    m.plate('steel', [(-2.4, 0.6), (7.2, 0.6), (7.2, 1.5), (6.0, 2.45), (-1.9, 2.45), (-2.4, 1.9)], -0.66, 0.66, 0.22)
    m.plate('steel', [(-2.3, 0.65), (6.4, 0.65), (6.2, -0.2), (1.9, -0.25), (0.6, -0.5), (-1.6, -0.1)], -0.6, 0.6, 0.16)
    m.plate('black', [(-1.7, 0.1), (0.8, 0.0), (0.0, -1.9), (-0.5, -4.0), (-2.9, -3.7), (-2.1, -1.8), (-2.5, 0.2)], -0.68, 0.68, 0.28)
    m.box('gunmetal', 1.0, 6.4, -0.2, 0.2, 2.4, 2.65, 0.06)
    m.cyl('black', (7.2, 0, 1.15), (7.5, 0, 1.15), 0.4)
    trigger(m, 0.2, 2.3, -0.1, 'gunmetal')
    m.cyl('black', (-2.3, 0, 1.9), (-2.8, 0, 2.4), 0.34)
    for k in range(5):
        for sd in (-1, 1):
            m.box('gunmetal', -2.0 + k * 0.4, -1.8 + k * 0.4, sd * 0.66 - 0.03, sd * 0.66 + 0.03, 1.0, 2.1, 0.02)
    screws(m, [(-0.9, -1.6), (0.8, 0.3)], 0.68, 0.2)

def rocket_round(m, x):
    m.cyl('fde', (x - 1.0, 0, 1.6), (x + 1.0, 0, 1.6), 0.9, 1.6)
    m.cyl('fde', (x + 1.0, 0, 1.6), (x + 3.2, 0, 1.6), 1.6)
    m.cyl('fde', (x + 3.2, 0, 1.6), (x + 6.4, 0, 1.6), 1.6, 0.35)
    m.cyl('black', (x + 6.4, 0, 1.6), (x + 7.0, 0, 1.6), 0.3)

def rpg(m):
    m.cyl('fde', (-9.0, 0, 1.6), (12.0, 0, 1.6), 1.05, n=24)
    m.cyl('wood', (-5.6, 0, 1.6), (-1.6, 0, 1.6), 1.3, n=24)
    m.cyl('wood', (2.4, 0, 1.6), (5.4, 0, 1.6), 1.3, n=24)
    m.cyl('black', (-13.6, 0, 1.6), (-9.0, 0, 1.6), 2.0, 1.05, n=24)
    m.cyl('black', (11.4, 0, 1.6), (12.6, 0, 1.6), 1.2, n=24)
    rocket_round(m, 12.4)
    grip(m, -0.2, 'wood')
    m.plate('wood', [(3.0, 0.5), (4.6, 0.5), (4.0, -2.6), (2.6, -2.4)], -0.5, 0.5, 0.24)
    trigger(m, 0.8, 2.2, 0.5, 'gunmetal')
    m.box('black', 0.4, 0.9, 0.7, 1.0, 2.4, 4.2, 0.08)
    m.box('black', 7.4, 7.8, -0.1, 0.1, 2.5, 4.0, 0.04)

# ---- attachments: separate models drawn with the gun's own transform
IRONS = {'ar': (-2.6, 11.0, 3.6, 2.3), 'smg': (-2.5, 8.6, 3.5, 2.2), 'shotgun': (-2.0, 18.2, 3.0, 2.0),
         'lmg': (-3.5, 16.5, 4.0, 2.6), 'pistol': (-1.7, 4.7, 2.85, 2.1), 'magnum': (-1.5, 8.0, 2.95, 2.1),
         'ak': (-2.4, 14.9, 3.4, 2.15), 'fal': (-3.0, 13.0, 3.5, 2.3), 'uzi': (-2.6, 4.8, 3.2, 2.25), 'p90': (-5.4, 6.4, 3.4, 2.3),
         'aa12': (-3.2, 12.0, 3.8, 2.5), 'rpd': (-3.2, 19.6, 3.4, 2.1), 'glock': (-1.6, 4.5, 2.9, 2.15), 'deagle': (-1.6, 6.4, 3.25, 2.5)}
# where an optic sits: x, top of the gun there, height of the sight line above it
OPTIC = {'ar': (0.0, 2.3, 1.9), 'smg': (0.6, 2.55, 1.75), 'shotgun': (0.0, 2.05, 1.8),
         'lmg': (0.2, 2.72, 1.85), 'pistol': (0.3, 2.08, 0.95), 'magnum': (0.6, 2.28, 0.95),
         'ak': (0.4, 2.15, 1.85), 'fal': (0.8, 2.34, 1.8), 'uzi': (0.4, 2.25, 1.8), 'p90': (5.2, 2.0, 1.7),
         'aa12': (0.4, 2.6, 1.8), 'rpd': (0.4, 2.1, 1.85), 'deagle': (0.8, 2.65, 0.95)}

# which parts each gun takes, and where extended magazines hang
PARTS = {
    'acog': ('ar', 'lmg', 'ak', 'fal', 'rpd'),
    'sil': ('ar', 'smg', 'sniper', 'pistol', 'ak', 'fal', 'uzi', 'p90', 'dragunov', 'glock'),
    'grip': ('shotgun', 'lmg', 'aa12', 'rpd'),
}
FOREGRIP = {'shotgun': (12.2, -0.6), 'lmg': (11.4, -0.5), 'aa12': (10.4, -0.6), 'rpd': (9.6, -0.35)}
EXTMAG = {
    'ak': ([(7.0, -6.9), (8.4, -5.8), (10.0, -7.4), (8.6, -8.6)], -0.55, 0.55),
    'fal': ([(2.7, -4.2), (5.3, -4.0), (5.5, -6.0), (2.9, -6.2)], -0.62, 0.62),
    'uzi': ([(-1.1, -6.5), (0.0, -6.6), (-0.3, -8.8), (-1.4, -8.7)], -0.46, 0.46),
    'p90': ([(-6.2, 2.5), (3.4, 2.5), (3.2, 2.95), (-6.0, 2.95)], -0.6, 0.6),
    'aa12': ([(1.6, -4.4), (5.6, -4.4), (5.0, -5.6), (2.2, -5.6)], -1.2, 1.2),
    'dragunov': ([(3.0, -3.2), (5.5, -2.8), (6.2, -4.6), (3.7, -5.0)], -0.56, 0.56),
    'barrett': ([(2.8, -4.4), (6.4, -4.2), (6.5, -6.0), (2.9, -6.2)], -0.76, 0.76),
    'rpd': ([(1.2, -4.9), (5.2, -4.9), (4.6, -6.2), (1.8, -6.2)], -1.25, 1.25),
    'glock': ([(-2.8, -5.6), (-0.9, -5.9), (-1.3, -7.8), (-3.2, -7.5)], -0.5, 0.5),
}
ACOG_UP = 1.7

def red_dot(m, x, base, up):
    z = base + up
    if up < 1.2:       # pistols get a small open reflex sight
        m.plate('black', [(x - 0.8, base), (x + 0.8, base), (x + 0.6, base + 0.35), (x - 0.7, base + 0.35)], -0.5, 0.5, 0.1)
        for s in (-1, 1):
            m.box('black', x + 0.2, x + 0.6, s * 0.56 - 0.08, s * 0.56 + 0.08, base + 0.3, z + 0.55, 0.06)
        m.box('black', x + 0.2, x + 0.6, -0.62, 0.62, z + 0.5, z + 0.68, 0.06)
        return
    r = up - 0.72
    m.plate('black', [(x - 1.3, base), (x + 1.3, base), (x + 1.0, z - r - 0.2), (x - 1.0, z - r - 0.2)], -0.6, 0.6, 0.14)
    m.box('black', x - 0.6, x + 0.6, -0.45, 0.45, z - r - 0.3, z - r + 0.05, 0.1)
    k = r / 1.18
    hollow(m, 'gunmetal', z, r, [(x - 1.75, 1.34 * k), (x - 1.65, 1.50 * k), (x - 1.05, 1.50 * k), (x - 0.9, 1.36 * k),
                                 (x + 0.9, 1.36 * k), (x + 1.05, 1.52 * k), (x + 1.65, 1.52 * k), (x + 1.75, 1.36 * k)])
    m.cyl('black', (x, 0, z + r + 0.1), (x, 0, z + r + 0.6), 0.42)
    m.cyl('black', (x, -r - 0.1, z), (x, -r - 0.7, z), 0.46)

def acog(m, x, base):
    z = base + ACOG_UP
    m.plate('black', [(x - 1.2, base), (x + 1.4, base), (x + 1.1, z - 0.85), (x - 0.9, z - 0.85)], -0.55, 0.55, 0.12)
    hollow(m, 'fde', z, 0.72, [(x - 2.0, 1.0), (x - 1.2, 1.02), (x - 0.7, 0.86), (x + 0.7, 0.9), (x + 1.6, 1.22), (x + 2.6, 1.24)])
    m.box('fde', x - 0.6, x + 0.9, -0.4, 0.4, z + 0.72, z + 1.15, 0.14)
    m.box('optic_red', x - 0.4, x + 0.7, -0.16, 0.16, z + 1.1, z + 1.24, 0.05)

def silencer(m, tip, mz, r):
    m.cyl('black', (tip - 0.5, 0, mz), (tip + 0.2, 0, mz), r * 0.7)
    m.cyl('black', (tip + 0.2, 0, mz), (tip + 4.4, 0, mz), r)
    for k in range(3):
        m.cyl('gunmetal', (tip + 0.6 + k * 1.35, 0, mz), (tip + 0.8 + k * 1.35, 0, mz), r + 0.05)

def foregrip(m, x, z):
    m.box('black', x - 0.7, x + 0.7, -0.45, 0.45, z - 0.3, z + 0.15, 0.1)
    m.plate('polymer', [(x - 0.55, z - 0.2), (x + 0.45, z - 0.2), (x + 0.3, z - 2.6), (x - 0.75, z - 2.6)], -0.45, 0.45, 0.3)

def extmag(m, gun):
    if gun == 'shotgun':
        m.cyl('black', (16.9, 0, 0.3), (18.9, 0, 0.3), 0.47)
        m.cyl('steel', (18.8, 0, 0.3), (19.3, 0, 0.3), 0.56)
        return
    profile, y0, y1 = EXTMAG[gun] if gun in EXTMAG else {
        'ar': ([(3.55, -5.75), (5.85, -5.05), (6.9, -7.3), (4.6, -8.0)], -0.55, 0.55),
        'smg': ([(3.7, -6.1), (5.35, -5.7), (6.3, -8.2), (4.7, -8.7)], -0.46, 0.46),
        'sniper': ([(1.75, -2.15), (4.5, -2.05), (4.75, -3.9), (2.0, -4.0)], -0.56, 0.56),
        'lmg': ([(1.0, -4.8), (5.6, -4.8), (5.4, -6.9), (1.3, -6.9)], -1.0, 3.3),
        'pistol': ([(-2.6, -3.85), (-0.45, -4.05), (-0.65, -5.7), (-2.9, -5.35)], -0.5, 0.5),
    }[gun]
    m.plate('black', profile, y0, y1, 0.16)

def launcher(m):
    m.cyl('gunmetal', (6.8, 0, -0.75), (14.0, 0, -0.75), 0.74)
    m.cyl('black', (13.6, 0, -0.75), (14.4, 0, -0.75), 0.86)
    m.cyl('black', (6.3, 0, -0.75), (6.8, 0, -0.75), 0.9)
    m.box('black', 6.6, 9.0, -0.35, 0.35, -0.2, 0.25, 0.08)
    m.plate('black', [(6.4, -1.3), (7.1, -1.3), (6.9, -2.3), (6.5, -2.3)], -0.2, 0.2, 0.08)

def attachments(name, tip, mz):
    """returns {attachment key: builder} for one gun"""
    out = {}
    if name in IRONS:
        out['irons'] = lambda m: irons(m, *IRONS[name])
    if name in OPTIC:
        x, base, up = OPTIC[name]
        out['dot'] = lambda m: red_dot(m, x, base, up)
        if name in PARTS['acog']:
            out['acog'] = lambda m: acog(m, x, base)
    if name in PARTS['sil']:
        out['sil'] = lambda m: silencer(m, tip, mz, 0.56 if name in ('pistol', 'glock') else 0.72)
    if name in FOREGRIP:
        out['grip'] = lambda m: foregrip(m, *FOREGRIP[name])
    if name not in ('knife', 'magnum', 'deagle', 'rpg'):
        out['ext'] = lambda m: extmag(m, name)
    if name in ('ar', 'ak'):
        out['gl'] = launcher
    return out

# name: builder, sight(x,z), eye distance, hip(fwd,left,up), support hand (x,z) or None
WEAPONS = [
    ('knife', knife, (0, 0), 12, (13, -5.5, -5.5), None),
    ('ar', rifle, (-2.6, 3.6), 11, (12.5, -4.6, -6.4), (9.5, 0.2)),
    ('smg', smg, (-2.5, 3.5), 9.5, (12, -4.4, -5.8), (8.5, -0.1)),
    ('shotgun', shotgun, (-2.0, 3.0), 9.5, (13, -4.6, -5.8), (9.5, -0.5)),
    ('sniper', sniper, (-4.5, 3.8), 7, (13, -4.8, -6.4), (8, -0.2)),
    ('lmg', lmg, (-3.5, 4.0), 10, (13.5, -5.2, -7.2), (9.5, -0.4)),
    ('pistol', pistol, (-1.7, 2.85), 12, (14, -4.2, -5.0), None),
    ('magnum', magnum, (-1.5, 2.95), 12.5, (14, -4.2, -5.0), None),
    ('ak', ak, (-2.4, 3.4), 11, (12.5, -4.6, -6.2), (8.6, 0.0)),
    ('fal', fal, (-3.0, 3.5), 11, (13, -4.6, -6.4), (10.5, 0.1)),
    ('uzi', uzi, (-2.6, 3.2), 10, (12, -4.4, -5.6), (4.0, -0.4)),
    ('p90', p90, (-5.4, 3.4), 9, (12.5, -4.4, -5.6), (3.4, -0.9)),
    ('aa12', aa12, (-3.2, 3.8), 11, (13.5, -5.0, -6.8), (10.0, -0.4)),
    ('dragunov', dragunov, (-5.2, 3.6), 7, (13, -4.8, -6.4), (9.0, 0.0)),
    ('barrett', barrett, (-6.0, 4.2), 7, (14, -5.4, -7.2), (8.0, -0.4)),
    ('rpd', rpd, (-3.2, 3.4), 10, (13.5, -5.2, -7.0), (9.4, -0.3)),
    ('glock', glock, (-1.6, 2.9), 12, (14, -4.2, -5.0), None),
    ('deagle', deagle, (-1.6, 3.25), 13, (14.5, -4.2, -5.2), None),
    ('rpg', rpg, (0.6, 4.1), 10, (11, -4.4, -6.0), (3.4, -0.2)),
]
PISTOLS = {'pistol': -1.0, 'magnum': -1.9, 'glock': -1.0, 'deagle': -1.1}      # where the grip is
CAMOS = ('woodland', 'desert', 'digital', 'redtiger', 'gold')
CAMO_MATS = ('gunmetal', 'polymer', 'fde', 'wood', 'steel')

def aircraft():
    m = Model()     # attack jet, nose along +x
    m.loft('gunmetal', [((-60, 0, 0), (0, 5, 0), (0, 0, 4)), ((-30, 0, 0), (0, 9, 0), (0, 0, 8)), ((25, 0, 0), (0, 8, 0), (0, 0, 8)), ((62, 0, -1), (0, 1, 0), (0, 0, 1))], 14)
    for sd in (-1, 1):
        for x0, x1, x2, x3, y in ((14, -14, -26, -4, 52), (-40, -54, -62, -56, 26)):
            m.poly('gunmetal', [(x0, sd * 6, 0), (x1, sd * y, 0), (x2, sd * y, 0), (x3, sd * 6, 0)][::sd])
            m.poly('gunmetal', [(x0, sd * 6, -0.6), (x1, sd * y, -0.6), (x2, sd * y, -0.6), (x3, sd * 6, -0.6)][::-sd])
    m.plate('black', [(-48, 6), (-62, 26), (-68, 26), (-62, 6)], -0.8, 0.8, 0.3)
    m.loft('lens', [((20, 0, 7), (0, 3.5, 0), (0, 0, 3)), ((34, 0, 7), (0, 4, 0), (0, 0, 4)), ((46, 0, 4), (0, 1, 0), (0, 0, 1))], 12)
    m.cyl('black', (-66, 0, 0), (-60, 0, 0), 4.5)
    m.write('models/jet.md3')
    m = Model()     # gunship helicopter
    m.loft('fde', [((-20, 0, 0), (0, 7, 0), (0, 0, 9)), ((0, 0, -1), (0, 11, 0), (0, 0, 13)), ((24, 0, -2), (0, 9, 0), (0, 0, 10)), ((38, 0, -5), (0, 3, 0), (0, 0, 3))], 16)
    m.loft('lens', [((12, 0, 8), (0, 6, 0), (0, 0, 5)), ((26, 0, 5), (0, 6, 0), (0, 0, 5)), ((34, 0, 0), (0, 2, 0), (0, 0, 2))], 12)
    m.tube('fde', [(-18, 0, 2), (-68, 0, 4)], [5, 2], 12)
    m.plate('black', [(-62, 4), (-70, 20), (-76, 20), (-70, 2)], -0.8, 0.8, 0.3)
    for sd in (-1, 1):
        m.box('black', -6, 6, sd * 9, sd * 24, -3, -1, 0.5) if sd > 0 else m.box('black', -6, 6, -24, -9, -3, -1, 0.5)
        m.cyl('gunmetal', (-7, sd * 21, -6), (10, sd * 21, -6), 4)
        m.tube('black', [(-14, sd * 11, -18), (24, sd * 11, -18)], [1.2, 1.2], 8)
        for x in (-6, 14):
            m.tube('black', [(x, sd * 7, -10), (x, sd * 11, -18)], [1, 1], 6)
    m.cyl('gunmetal', (0, 0, 11), (0, 0, 18), 2.5)
    m.cyl('black', (30, 0, -12), (44, 0, -12), 1.4)
    m.write('models/heli.md3')
    m = Model()     # main rotor, spun by the client
    for a in range(4):
        c, sn = math.cos(a * math.pi / 2), math.sin(a * math.pi / 2)
        side = np.array((-sn, c, 0)) * 2.6
        p = [np.array((c * 4, sn * 4, 0)) - side * 0.5, np.array((c * 70, sn * 70, 0)) - side, np.array((c * 70, sn * 70, 0)) + side, np.array((c * 4, sn * 4, 0)) + side * 0.5]
        m.poly('black', p); m.poly('black', p[::-1])
    m.cyl('black', (0, 0, -1), (0, 0, 2), 3.5)
    m.write('models/rotor.md3')
    m = Model()     # the Search and Destroy bomb: a case with a keypad, resting on z=0
    m.box('black', -9, 9, -6, 6, 0, 5, 0.6)
    m.box('fde', -8, -1, -5, 5, 5, 6.2, 0.4)
    m.box('lens', 1, 8, 0.5, 4.5, 5, 5.6, 0.2)
    for ix in range(3):
        for iy in range(2):
            m.box('gunmetal', 1.5 + ix * 2.3, 3 + ix * 2.3, -4.5 + iy * 2.2, -3 + iy * 2.2, 5, 6, 0.2)
    m.cyl('steel', (-6.5, 0, 7), (-2.5, 0, 7), 1.1)
    m.write('models/bomb.md3')

ORDER = ['none', 'knife', 'ar', 'smg', 'shotgun', 'sniper', 'lmg', 'pistol', 'magnum', 'grenade',
         'ak', 'fal', 'uzi', 'p90', 'aa12', 'dragunov', 'barrett', 'rpd', 'glock', 'deagle', 'rpg']

def weapons(src_header):
    data = {}
    for name, fn, sight, eye, hip, support in WEAPONS:
        world = Model(); fn(world); world.write('models/w_%s.md3' % name)
        allp = np.array([p for v, _ in world.surf.values() for p, _, _ in v])
        tip = allp[:, 0].max()
        mz = allp[allp[:, 0] > tip - 0.3][:, 2].mean()
        view = Model(); fn(view)
        if name in PISTOLS:
            gx, slant = PISTOLS[name], 0.32
            hand(view, (gx, 0, -1.6), 'right', slant=slant)
            hand(view, (gx - 0.1, 0.55, -2.55), 'left', slant=slant)
        elif name == 'knife':
            hand(view, (-0.5, 0, 0), 'right', 'fist')
        else:
            hand(view, (-0.4, 0, -2.2), 'right')
            if support:
                hand(view, (support[0], 0, support[1]), 'left', 'x')
        view.write('models/v_%s.md3' % name)
        data[name] = ((tip, mz), sight, hip, eye)
        for key, build_att in attachments(name, tip, mz).items():
            a = Model(); build_att(a); a.write('models/a_%s_%s.md3' % (name, key))
        # a skin per camo: body surfaces swap texture, hands and black parts keep theirs
        for kind, model in (('w', world), ('v', view)):
            for camo in CAMOS:
                skin = 'gc_' + camo
                if name == 'knife' and camo == 'gold':
                    skin = 'gold_shine'      # polished, not painted
                lines = ['%s,textures/models/%s' % (mat, skin if mat in CAMO_MATS else mat) for mat in model.surf]
                open(path('models/skins/%s_%s_%s.skin' % (name, camo, kind)), 'w').write('\n'.join(lines) + '\n')
    r = Model()     # a rocket in flight, nose along +x
    rocket_round(r, -2.0)
    r.cyl('gunmetal', (-9.0, 0, 1.6), (-3.0, 0, 1.6), 0.6)
    for sd in (-1, 1):
        r.box('black', -9.0, -7.0, sd * 1.3 - 0.9, sd * 1.3 + 0.9, 1.5, 1.7, 0.04)
        r.box('black', -9.0, -7.0, -0.1, 0.1, 1.6 + sd * 1.3 - 0.9, 1.6 + sd * 1.3 + 0.9, 0.04)
    r.write('models/rocket.md3')
    g = Model()
    g.loft('nade', [((0, 0, z), (r, 0, 0), (0, r, 0)) for z, r in ((-1.9, 0.8), (-1.5, 1.45), (-0.6, 1.8), (0.5, 1.8), (1.5, 1.4), (2.0, 0.7))], 18)
    g.cyl('steel', (0, 0, 1.9), (0, 0, 2.8), 0.6)
    g.tube('steel', [(0, 0, 2.7), (1.3, 0, 2.5), (1.9, 0, 0.8)], [0.22, 0.22, 0.2], 8)
    g.write('models/w_grenade.md3')

    aircraft()
    out = '// included by cg_view.c only; cg_local.h declares weaponData_t and the extern\n'
    out += '// generated by tools/assets.py\nconst weaponData_t weaponData[WP_NUM_WEAPONS] = {\n'
    for n in ORDER:
        mz, st, hip, eye = data.get(n, ((0, 0), (0, 0), (0, 0, 0), 0))
        dot = scope = st
        if n in OPTIC:
            x, base, up = OPTIC[n]
            dot, scope = (x, base + up), (x, base + ACOG_UP)
        out += '\t{ {%.2ff,%.2ff}, {%.2ff,%.2ff}, {%.2ff,%.2ff,%.2ff}, %.2ff, {%.2ff,%.2ff}, {%.2ff,%.2ff} },\n' % (*mz, *st, *hip, eye, *dot, *scope)
    open(src_header, 'w').write(out + '};\n')

def soldiers():
    def mk(name, fn):
        m = Model(); fn(m); m.write('models/p_%s.md3' % name)
    U = 'camo_tan'   # replaced per team by customShader
    def body(m, mat, rings, n=18, x=0, **kw):
        """rings of (z, half depth, half width, forward offset)"""
        m.loft(mat, [((x + off, 0, z), (rx, 0, 0), (0, ry, 0)) for z, rx, ry, off in rings], n, **kw)
    mk('pelvis', lambda m: body(m, U, [(-3.2, 2.2, 3.6, 0), (-2.0, 3.1, 5.3, -0.2), (0.6, 3.3, 5.6, -0.2), (2.8, 3.0, 4.9, 0)]))
    def torso(m):
        body(m, U, [(1.2, 3.0, 4.8, 0), (4.5, 2.9, 4.7, 0.1), (8.5, 3.4, 5.6, 0.2), (12.5, 3.8, 6.6, 0.2),
                    (15.5, 3.3, 6.8, -0.1), (17.4, 2.4, 5.0, -0.2), (18.4, 1.7, 2.4, 0)])
        for s in (-1, 1):
            m.tube(U, [(0, s * 4.6, 15.6), (0, s * 6.6, 15.2)], [2.5, 2.4], 14)
        m.cyl(U, (0, 0, 17.6), (0.2, 0, 19.3), 2.45, 2.25)
    mk('torso', torso)
    def vest(m):
        body(m, 'gear', [(5.6, 3.5, 5.0, 0.2), (7.0, 4.0, 5.6, 0.3), (10.5, 4.35, 6.0, 0.3), (13.5, 4.45, 5.7, 0.2), (15.4, 3.7, 4.6, 0)], 24, cap0=True, cap1=True)
        for s in (-1, 1):
            m.tube('gear', [(3.6, s * 3.2, 14.6), (1.8, s * 3.9, 17.6), (-1.8, s * 3.9, 17.9), (-4.0, s * 3.2, 15.0)], [0.9] * 4, 10, squash=1.5)
        for y in (-3.0, 0, 3.0):
            m.box('pouch', 3.9, 5.7, y - 1.3, y + 1.3, 6.4, 10.2, 0.55)
            m.box('black', 5.55, 5.85, y - 0.9, y + 0.9, 9.0, 9.7, 0.1)
        m.box('pouch', 4.0, 5.2, -3.6, -0.8, 11.0, 13.6, 0.5)
        m.cyl('black', (4.6, 3.2, 10.8), (4.6, 3.2, 15.0), 0.75)
        m.tube('black', [(4.6, 3.2, 15.0), (4.4, 3.4, 16.6)], [0.22, 0.18], 8)
        m.box('pouch', -7.8, -3.6, -4.0, 4.0, 6.6, 15.0, 1.7)
        m.box('pouch', -8.8, -7.2, -3.0, 3.0, 7.2, 11.0, 0.8)
        body(m, 'black', [(2.8, 3.25, 5.15, 0), (3.2, 3.5, 5.4, 0), (4.6, 3.5, 5.35, 0), (5.0, 3.2, 5.1, 0)], 24, cap0=False, cap1=False)
        for y in (-5.6, 5.6):
            m.box('pouch', -1.6, 1.8, y - 1.0, y + 1.0, 2.0, 5.8, 0.6)
    mk('vest', vest)
    def head(m):
        body(m, 'skin', [(-1.0, 1.75, 1.75, 0), (1.0, 1.7, 1.7, 0.1), (1.8, 2.1, 1.9, 0.6), (3.0, 2.6, 2.4, 0.4),
                         (5.0, 2.85, 2.65, 0.15), (6.8, 2.9, 2.75, 0.05), (8.4, 2.7, 2.6, -0.1), (9.6, 1.6, 1.6, -0.2)])
        m.tube('skin', [(2.9, 0, 5.6), (3.4, 0, 4.2)], [0.35, 0.55], 10)
        body(m, 'pouch', [(0.4, 2.0, 2.0, 0.1), (1.6, 2.45, 2.2, 0.65), (3.1, 2.9, 2.65, 0.5), (3.9, 2.95, 2.75, 0.3)], cap0=False, cap1=False)  # scarf
        body(m, 'helmet', [(6.6, 3.85, 3.65, -0.15), (7.4, 4.05, 3.85, -0.15), (9.0, 3.75, 3.6, -0.2), (10.6, 2.8, 2.7, -0.25), (11.6, 1.3, 1.25, -0.3)], 24)
        body(m, 'black', [(6.45, 3.95, 3.75, -0.15), (6.85, 4.05, 3.85, -0.15)], 24, cap0=False, cap1=False)
        for s in (-1, 1):
            m.tube('lens', [(3.05, s * 0.55, 6.0), (2.75, s * 1.75, 6.05)], [0.62, 0.55], 12, squash=1.15)
            m.cyl('black', (-0.3, s * 2.5, 5.6), (-0.3, s * 3.7, 5.6), 1.5)
            m.tube('black', [(0.2, s * 3.0, 4.6), (1.8, s * 2.1, 2.0)], [0.16, 0.16], 6)
        m.tube('black', [(2.7, -2.4, 6.1), (1.0, -3.2, 6.3), (-2.4, -2.9, 6.4)], [0.3] * 3, 8)
        m.tube('black', [(2.7, 2.4, 6.1), (1.0, 3.2, 6.3), (-2.4, 2.9, 6.4)], [0.3] * 3, 8)
        m.box('black', 3.2, 4.1, -0.9, 0.9, 8.3, 9.7, 0.25)
        m.tube('black', [(-0.3, -3.7, 4.8), (2.6, -2.2, 3.2), (3.3, -0.7, 3.0)], [0.14, 0.14, 0.3], 6)
    mk('head', head)
    def uleg(m):
        body(m, U, [(1.2, 2.3, 2.3, 0), (0.0, 3.0, 2.9, 0), (-3.5, 3.05, 2.85, 0.15), (-8.0, 2.55, 2.4, 0.15), (-12.4, 2.25, 2.15, 0.1), (-13.4, 1.6, 1.55, 0)], 18)
        m.box('pouch', -1.6, 1.8, -3.45, -2.0, -8.4, -4.0, 0.6)
        m.box('pouch', -1.6, 1.8, 2.0, 3.45, -8.4, -4.0, 0.6)
    mk('uleg', uleg)
    def lleg(m):
        body(m, U, [(1.4, 1.6, 1.6, 0), (0.0, 2.35, 2.2, 0.1), (-3.0, 2.4, 2.2, -0.35), (-6.8, 1.9, 1.8, -0.15), (-8.6, 2.15, 2.05, 0), (-9.4, 1.9, 1.85, 0)], 16)
        m.tube('black', [(2.0, 0, 0.9), (2.55, 0, -0.4), (2.0, 0, -1.9)], [1.0, 1.25, 0.9], 12, squash=1.35)
        body(m, 'boot', [(-8.6, 2.0, 1.95, 0), (-10.0, 2.15, 2.1, 0), (-12.0, 2.0, 1.9, 0)], 16)
    mk('lleg', lleg)
    def boot(m):
        m.loft('boot', [((-2.2, 0, 0.2), (0, 1.4, 0), (0, 0, 1.4)), ((-1.2, 0, 0.35), (0, 2.1, 0), (0, 0, 1.75)),
                        ((1.4, 0, -0.1), (0, 2.05, 0), (0, 0, 1.4)), ((3.6, 0, -0.45), (0, 2.0, 0), (0, 0, 1.05)),
                        ((4.7, 0, -0.55), (0, 1.3, 0), (0, 0, 0.7))], 16)
        m.box('black', -2.45, 4.9, -2.2, 2.2, -1.65, -0.95, 0.3)
    mk('boot', boot)
    mk('uarm', lambda m: body(m, U, [(2.0, 1.4, 1.4, 0), (0.8, 2.3, 2.3, 0), (-2.0, 2.3, 2.25, 0), (-5.0, 1.95, 1.9, 0), (-9.0, 1.7, 1.7, 0), (-10.2, 1.2, 1.2, 0)], 16))
    def farm(m):
        body(m, U, [(1.0, 1.2, 1.2, 0), (0.0, 1.75, 1.75, 0), (-2.0, 1.85, 1.8, 0), (-5.6, 1.35, 1.3, 0), (-6.4, 1.45, 1.4, 0)], 14)
        m.cyl('black', (0, 0, -6.0), (0, 0, -6.9), 1.45)
        m.tube('glove', [(0.1, 0, -6.9), (0.2, 0, -8.4)], [1.05, 1.25], 12, squash=0.75)
        for k in range(4):
            yy = -0.82 + k * 0.55
            m.tube('glove', [(0.2, yy, -8.6), (0.9, yy, -9.7), (0.4, yy, -10.4)], [0.32, 0.29, 0.25], 8)
        m.tube('glove', [(0.5, 0.8, -7.6), (1.5, 0.9, -8.9)], [0.42, 0.3], 8)
    mk('farm', farm)
    mk('band', lambda m: m.cyl('band_red', (0, 0, -2.0), (0, 0, -4.6), 2.45, 2.3, caps=False))

# ---------------------------------------------------------------- sounds
SR = 44100

def wav(name, data, peak=0.95):
    data = np.asarray(data, float)
    data = data / max(np.abs(data).max(), 1e-6) * peak
    fade = min(len(data) // 8, 1200)
    data[-fade:] *= np.linspace(1, 0, fade)
    with wave.open(path('sound/%s.wav' % name), 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes((data * 32000).astype('<i2').tobytes())

def noise1(n):
    return rng.uniform(-1, 1, n)

def band(x, lo=0, hi=22000, order=2):
    """smooth zero-phase-magnitude band filter"""
    n = len(x)
    X = np.fft.rfft(x, n * 2)
    f = np.fft.rfftfreq(n * 2, 1 / SR)
    g = 1 / (1 + (f / hi) ** (2 * order))
    if lo:
        g *= 1 - 1 / (1 + (f / lo) ** (2 * order))
    return np.fft.irfft(X * g)[:n]

def secs(t):
    return int(SR * t)

def env(n, attack, decay):
    t = np.arange(n) / SR
    return np.minimum(1, t / max(attack, 1e-4)) * np.exp(-t / decay)

def reverb(x, wet, decay, pre=0.02, bright=3500):
    """outdoor tail: diffuse noise response plus a few hard slaps off walls"""
    m = max(secs(decay * 3), secs(0.4))
    ir = band(noise1(m), 120, bright, 1) * np.exp(-np.arange(m) / SR / decay)
    ir[:secs(pre)] = 0
    for t, a in ((0.061, 0.5), (0.117, 0.35), (0.19, 0.28), (0.31, 0.18)):
        ir[secs(t):secs(t) + 24] += a * 9 * np.hanning(24)
    n = len(x) + m
    tail = np.fft.irfft(np.fft.rfft(x, n) * np.fft.rfft(ir, n), n)
    tail *= np.abs(x).max() / max(np.abs(tail).max(), 1e-6)
    out = tail * wet
    out[:len(x)] += x
    return out

def ring(n, at, freqs, decay, amp):
    """a struck metal part: inharmonic partials plus a contact tick"""
    out = np.zeros(n); i = secs(at); m = n - i
    t = np.arange(m) / SR
    s = sum(np.sin(2 * math.pi * f * t + rng.random() * 6) * np.exp(-t / (decay * (1 - k * 0.12))) / (1 + k * 0.5) for k, f in enumerate(freqs))
    s += band(noise1(m), 1500, 9000) * np.exp(-t / 0.004) * 2.5
    out[i:] = s * amp
    return out

def thump(n, f0, f1, sweep, decay):
    t = np.arange(n) / SR
    f = f1 + (f0 - f1) * np.exp(-t / sweep)
    return np.sin(2 * math.pi * np.cumsum(f) / SR) * env(n, 0.0015, decay)

def gunshot(dur, crack, blast_hz, blast_decay, punch, punch_decay, rev_wet, rev_decay, action=0.0):
    n = secs(dur)
    x = band(noise1(n), 1800, 14000) * env(n, 0.0002, crack) * 2.2                       # supersonic crack
    x += band(noise1(n), 90, blast_hz, 2) * env(n, 0.0008, blast_decay) * 3.2             # muzzle blast
    x += band(noise1(n), 300, 2600) * env(n, 0.006, blast_decay * 2.4) * 0.9
    x += thump(n, punch * 2.6, punch * 0.55, 0.025, punch_decay) * 2.4                    # chest punch
    x = np.tanh(x * 1.25)
    if action:
        x += ring(n, action, (2100, 3350, 5200), 0.012, 0.10)
        x += ring(n, action + 0.035, (1500, 2700, 4100), 0.016, 0.08)
    return reverb(x, rev_wet, rev_decay)

def swoosh(dur, lo, hi, peak_at):
    n = secs(dur); t = np.arange(n) / SR
    shape = np.exp(-((t - peak_at) / (dur * 0.18)) ** 2)
    return band(noise1(n), lo, hi) * shape

def voice(dur, f0, f1, formants, decay, breath):
    """rough glottal pulse train pushed through vowel formants"""
    n = secs(dur); t = np.arange(n) / SR
    f = np.linspace(f0, f1, n) * (1 + band(noise1(n), 0, 18) * 2.0)
    ph = np.cumsum(f) / SR
    src = ((ph % 1) * 2 - 1) + noise1(n) * breath
    out = sum(band(src, fc * 0.82, fc * 1.18, 3) * a for fc, a in formants)
    return reverb(out * env(n, 0.012, decay), 0.12, 0.12)

def footstep(tone):
    n = secs(0.22)
    x = thump(n, 130, 55, 0.02, 0.022) * 0.9
    x += band(noise1(n), 200, tone) * env(n, 0.002, 0.016) * 1.4
    for _ in range(38):                                    # grit
        i = int(rng.integers(secs(0.005), secs(0.11)))
        m = int(rng.integers(30, 160))
        x[i:i + m] += noise1(m) * np.hanning(m) * rng.random() * 0.5
    return band(x, 80, 8000)

def sounds():
    #              dur   crack  blast  decay  punch decay  wet  rtime  action
    wav('fire_ar', gunshot(0.30, 0.006, 3600, 0.040, 70, 0.070, 0.30, 0.28, 0.055))
    wav('fire_smg', gunshot(0.22, 0.004, 4600, 0.026, 90, 0.045, 0.24, 0.20, 0.040), 0.82)
    wav('fire_shotgun', gunshot(0.60, 0.008, 2400, 0.110, 52, 0.160, 0.36, 0.45, 0.33))
    wav('fire_sniper', gunshot(0.70, 0.009, 3000, 0.120, 48, 0.190, 0.55, 0.75, 0.50))
    wav('fire_lmg', gunshot(0.32, 0.006, 2700, 0.052, 58, 0.090, 0.30, 0.30, 0.060))
    wav('fire_pistol', gunshot(0.22, 0.004, 4200, 0.028, 105, 0.040, 0.26, 0.22, 0.045), 0.8)
    wav('fire_magnum', gunshot(0.45, 0.007, 2900, 0.080, 62, 0.120, 0.40, 0.45))
    wav('fire_ak', gunshot(0.36, 0.007, 2900, 0.055, 60, 0.095, 0.34, 0.34, 0.060))
    wav('fire_fal', gunshot(0.46, 0.008, 3100, 0.075, 56, 0.115, 0.42, 0.48, 0.070))
    wav('fire_uzi', gunshot(0.18, 0.003, 5200, 0.020, 100, 0.036, 0.20, 0.16, 0.035), 0.78)
    wav('fire_p90', gunshot(0.19, 0.003, 5800, 0.022, 120, 0.030, 0.22, 0.18, 0.035), 0.78)
    wav('fire_aa12', gunshot(0.42, 0.008, 2200, 0.080, 55, 0.120, 0.30, 0.30, 0.10))
    wav('fire_dragunov', gunshot(0.55, 0.008, 3400, 0.095, 55, 0.140, 0.50, 0.60, 0.12))
    wav('fire_barrett', gunshot(1.20, 0.012, 2200, 0.200, 34, 0.330, 0.65, 1.10, 0.70), 0.99)
    wav('fire_rpd', gunshot(0.36, 0.007, 2400, 0.062, 52, 0.105, 0.34, 0.34, 0.065))
    wav('fire_glock', gunshot(0.17, 0.003, 4600, 0.022, 120, 0.032, 0.22, 0.18, 0.030), 0.75)
    wav('fire_deagle', gunshot(0.55, 0.008, 2700, 0.095, 55, 0.140, 0.45, 0.55))
    n = secs(0.9)
    wav('fire_rpg', band(noise1(n), 60, 2600) * env(n, 0.004, 0.16) * 3 + thump(n, 130, 40, 0.08, 0.14) * 2
        + band(noise1(n), 2000, 7000) * env(n, 0.02, 0.3), 0.95)
    n = secs(1.0); t = np.arange(n) / SR
    wav('rocket', band(noise1(n), 150, 2200) * 2 + band(noise1(n), 2500, 6000) * 0.5 + np.sin(2 * math.pi * 90 * t) * 0.3, 0.6)
    wav('fire_knife', swoosh(0.3, 700, 5000, 0.11), 0.5)
    n = secs(1.25)
    wav('reload', ring(n, 0.07, (900, 1750, 2900), 0.02, 0.5) + swoosh(1.25, 300, 1800, 0.2)[:n] * 0.25
        + ring(n, 0.24, (420, 800, 1300), 0.035, 0.35) + ring(n, 0.66, (600, 1150, 2400), 0.028, 0.6)
        + ring(n, 0.70, (1500, 2600), 0.012, 0.4) + ring(n, 0.95, (1900, 3100, 4700), 0.02, 0.55)
        + ring(n, 1.04, (1100, 2000, 3600), 0.03, 0.7), 0.7)
    wav('empty', ring(secs(0.14), 0.002, (2300, 3900, 6100), 0.01, 0.6), 0.55)
    n = secs(0.35)
    wav('raise', swoosh(0.35, 300, 2200, 0.08) * 0.5 + ring(n, 0.10, (800, 1600, 2700), 0.02, 0.35) + ring(n, 0.19, (1700, 3000), 0.012, 0.3), 0.5)
    for i, hz in enumerate((2600, 3400, 3000, 2300)):
        wav('step%d' % (i + 1), footstep(hz), 0.6)
    wav('jump', swoosh(0.25, 200, 1800, 0.07), 0.4)
    n = secs(0.4)
    land = thump(n, 120, 42, 0.03, 0.07) * 1.6 + band(noise1(n), 150, 2500) * env(n, 0.002, 0.04)
    wav('land', land, 0.8)
    AH = ((720, 1.0), (1150, 0.6), (2550, 0.18))
    UH = ((520, 1.0), (980, 0.5), (2300, 0.14))
    wav('pain', voice(0.3, 168, 120, AH, 0.10, 0.5), 0.6)
    wav('death', voice(0.8, 150, 66, UH, 0.26, 0.8), 0.7)
    n = secs(0.09)
    tick = ring(n, 0.001, (1750, 2620), 0.011, 0.6)
    wav('hit', tick, 0.6); wav('feedback/hit', tick, 0.6)
    n = secs(0.35)
    wav('kill', ring(n, 0.001, (880, 1760), 0.06, 0.5) + ring(n, 0.075, (1320, 2640), 0.10, 0.5), 0.55)
    n = secs(0.5)
    wav('spawn', swoosh(0.5, 200, 1600, 0.2) + ring(n, 0.22, (640, 960), 0.09, 0.25), 0.35)
    wav('click', ring(secs(0.07), 0.001, (1300, 2100), 0.008, 0.5), 0.4)
    wav('beep', ring(secs(0.12), 0.002, (1760, 3520), 0.05, 0.1), 0.6)
    n = secs(3.4)
    boom = band(noise1(n), 25, 600) * env(n, 0.002, 0.55) * 7
    boom += band(noise1(n), 700, 10000) * env(n, 0.0004, 0.07) * 4
    boom += thump(n, 130, 20, 0.22, 0.75) * 5.0
    boom = np.tanh(boom * 1.8)
    for _ in range(150):                                   # falling debris
        i = int(rng.integers(secs(0.2), secs(2.2)))
        m = int(rng.integers(80, 600))
        boom[i:i + m] += band(noise1(m), 600, 6000) * np.hanning(m) * rng.random() * 0.5 * math.exp(-i / SR / 0.9)
    wav('explode', reverb(boom, 0.55, 1.1), 0.99)
    for gun, k in (('ar', 1.0), ('smg', 1.2), ('sniper', 0.7), ('pistol', 1.35), ('ak', 0.9), ('fal', 0.85), ('uzi', 1.3),
                   ('p90', 1.4), ('dragunov', 0.75), ('glock', 1.45)):
        n = secs(0.2)
        puff = band(noise1(n), 300, 3200 * k) * env(n, 0.001, 0.022) * 2 + ring(n, 0.012, (1500 * k, 2700 * k), 0.012, 0.35)
        wav('fire_%s_sil' % gun, puff + thump(n, 150 * k, 70, 0.02, 0.03), 0.42)
    n = secs(0.5)
    wav('thunk', thump(n, 190, 55, 0.04, 0.09) * 2 + band(noise1(n), 200, 2400) * env(n, 0.001, 0.05) + ring(n, 0.02, (700, 1300), 0.03, 0.3), 0.85)
    # helicopter: blade slap, loops cleanly at a whole number of beats
    n = secs(1.2); t = np.arange(n) / SR
    slap = np.clip(np.sin(2 * math.pi * 12.5 * t), 0, 1) ** 6
    wav_loop = band(noise1(n), 40, 420) * slap * 3 + np.sin(2 * math.pi * 50 * t) * slap * 0.8 + band(noise1(n), 1500, 4000) * 0.06
    wav('heli', wav_loop, 0.8)
    n = secs(3.2); t = np.arange(n) / SR
    wav('jet', (band(noise1(n), 100, 1800) * 2 + band(noise1(n), 2500, 7000) * 0.7) * np.exp(-((t - 1.7) / 0.6) ** 2), 0.9)
    n = secs(3.6); t = np.arange(n) / SR
    f = 520 + 260 * np.sin(2 * math.pi * 0.55 * t - 1.6)
    wail = np.tanh(np.sin(2 * math.pi * np.cumsum(f) / SR) * 2.5)
    wav('moab', band(wail, 200, 3000) * env(n, 0.3, 30), 0.55)
    n = secs(5.0); t = np.arange(n) / SR
    nuke = band(noise1(n), 20, 320) * env(n, 0.01, 1.3) * 5 + thump(n, 90, 18, 0.6, 1.5) * 4 + band(noise1(n), 400, 6000) * env(n, 0.001, 0.25) * 2
    wav('moabhit', reverb(np.tanh(nuke * 1.2), 0.4, 1.0), 0.99)
    for i, (dur, hz, decay, punch) in enumerate(((0.9, 900, 0.16, 46), (0.4, 1800, 0.06, 80), (0.14, 3200, 0.02, 130))):
        n = secs(dur)
        wav('ship%d' % i, band(noise1(n), 60, hz) * env(n, 0.001, decay) * 3 + thump(n, punch * 2, punch * 0.6, 0.03, decay) * 2, 0.8)
    n = secs(0.3)
    wav('bounce', ring(n, 0.002, (690, 1480, 2350), 0.03, 0.5), 0.6)
    imp = ring(secs(0.2), 0.001, (2900, 4600), 0.012, 0.3) + band(noise1(secs(0.2)), 400, 5000) * env(secs(0.2), 0.001, 0.022) * 1.6
    wav('impact', reverb(imp, 0.2, 0.1), 0.55)
    wav('throw', swoosh(0.4, 300, 2600, 0.15), 0.45)
    wav('melee', swoosh(0.28, 600, 5200, 0.09), 0.6)

def gold_reflection(S=256):
    """what the polished gold knife mirrors, and the glint that sweeps over it"""
    y, x = np.mgrid[0:S, 0:S] / float(S)
    stops = (0.0, 0.2, 0.38, 0.47, 0.52, 0.66, 0.82, 1.0)
    cols = ((255, 226, 130), (255, 244, 190), (232, 170, 48), (255, 253, 232), (150, 92, 14), (222, 158, 40), (255, 222, 112), (255, 226, 130))
    wob = (y + 0.07 * np.sin(x * 2 * np.pi * 2) + 0.03 * np.sin(x * 2 * np.pi * 5 + 1)) % 1.0
    img = np.stack([np.interp(wob, stops, [c[i] for c in cols]) for i in range(3)], -1)
    save('textures/models/gold_env', img)
    # two thin diagonal streaks of light; whole turns so the texture tiles
    d = (x + y) % 1.0
    streak = np.exp(-((d - 0.3) / 0.035) ** 2) + 0.5 * np.exp(-((d - 0.42) / 0.015) ** 2)
    save('textures/models/gold_glint', streak[..., None] * np.array((255, 246, 205), float))

# ---------------------------------------------------------------- scripts
def scripts():
    def pic(name, tex, extra='blendfunc blend\n\t\trgbGen vertex\n\t\talphaGen vertex'):
        return '%s\n{\n\tcull none\n\tnopicmip\n\tnomipmaps\n\t{\n\t\tclampmap %s\n\t\t%s\n\t}\n}\n' % (name, tex, extra)
    def fx(name, tex, blend, extra='rgbGen vertex\n\t\talphaGen vertex', head=''):
        return '%s\n{\n\tcull none\n%s\t{\n\t\tclampmap %s\n\t\tblendfunc %s\n\t\t%s\n\t}\n}\n' % (name, head, tex, blend, extra)
    s = 'white\n{\n\tcull none\n\tnopicmip\n\tnomipmaps\n\t{\n\t\tmap $whiteimage\n\t\tblendfunc blend\n\t\trgbGen vertex\n\t\talphaGen vertex\n\t}\n}\n'
    s += pic('gfx/2d/bigchars', 'gfx/2d/bigchars.tga')
    s += 'console\n{\n\tnopicmip\n\tnomipmaps\n\t{\n\t\tmap $whiteimage\n\t\trgbGen const ( 0.05 0.06 0.07 )\n\t}\n}\n'
    for h in ('dot', 'vignette', 'scope', 'hit', 'arrow'):
        s += pic('hud_' + h, 'gfx/hud/%s.tga' % h)
    for f in ('tracer', 'spark', 'flash', 'fire'):
        s += fx('fx_' + f, 'gfx/fx/%s.tga' % f, 'GL_ONE GL_ONE')
    for f in ('smoke', 'blood', 'shadow', 'snow'):
        s += fx('fx_' + f, 'gfx/fx/%s.tga' % f, 'blend')
    for f in ('hole', 'scorch'):
        s += fx('fx_' + f, 'gfx/fx/%s.tga' % f, 'blend', 'rgbGen exactVertex\n\t\talphaGen vertex', '\tpolygonOffset\n')
    for u in ('tan', 'green', 'red', 'blue'):
        s += 'uniform_%s\n{\n\t{\n\t\tmap textures/models/camo_%s.tga\n\t\trgbGen lightingDiffuse\n\t}\n}\n' % (u, u)
    for u in ('red', 'blue'):
        s += 'band_%s\n{\n\t{\n\t\tmap textures/models/band_%s.tga\n\t\trgbGen identityLighting\n\t}\n}\n' % (u, u)
    s += 'textures/models/optic_red\n{\n\t{\n\t\tmap textures/models/optic_red.tga\n\t\trgbGen identity\n\t}\n}\n'
    s += ('textures/models/gold_shine\n{\n'
          '\t{\n\t\tmap textures/models/gold_env.tga\n\t\ttcGen environment\n\t\trgbGen identityLighting\n\t}\n'
          '\t{\n\t\tmap textures/models/gold_glint.tga\n\t\ttcGen environment\n\t\ttcMod scroll 0.45 0.15\n'
          '\t\tblendfunc GL_ONE GL_ONE\n\t\trgbGen identityLighting\n\t}\n}\n')
    s += 'thermal\n{\n\t{\n\t\tmap $whiteimage\n\t\trgbGen const ( 0.95 0.95 0.95 )\n\t}\n}\n'
    s += 'textures/hl/sky\n{\n\tsurfaceparm sky\n\tsurfaceparm noimpact\n\tsurfaceparm nomarks\n\tsurfaceparm nolightmap\n\tskyparms env/hl 1024 -\n}\n'
    s += 'textures/hl/snowsky\n{\n\tsurfaceparm sky\n\tsurfaceparm noimpact\n\tsurfaceparm nomarks\n\tsurfaceparm nolightmap\n\tskyparms env/hlsnow 1024 -\n}\n'
    open(path('scripts/hardline.shader'), 'w').write(s)

def build(root, header):
    global ROOT
    ROOT = root
    textures(); weapons(header); soldiers(); sounds(); scripts()
    ui_art.build(root, os.path.join(os.path.dirname(os.path.dirname(header)), 'shared', 'hl_font.h'))
