"""Generates every texture, model and sound HARDLINE uses. Nothing comes from Quake III's data."""
import math, os, struct, wave
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

rng = np.random.default_rng(7)
ROOT = ''

def path(p):
    full = os.path.join(ROOT, p)
    os.makedirs(os.path.dirname(full), exist_ok=True)
    return full

def save(name, arr):
    arr = np.clip(arr, 0, 255).astype(np.uint8)
    Image.fromarray(arr, 'RGBA' if arr.shape[2] == 4 else 'RGB').save(path(name + '.tga'))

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
def textures():
    S = 256
    y, x = np.mgrid[0:S, 0:S]

    def stains(img, amount=26, cells=4):
        s = np.clip(fbm(S, cells, 4) - 0.52, 0, 1) * 3
        return img - (s * amount)[:, :, None]

    asphalt = stains(solid(S, (78, 80, 82), 14, 6, 34), 24)
    save('textures/hl/asphalt', asphalt)
    conc = stains(solid(S, (132, 130, 124), 16, 6, 12))
    for k in (0, 128):
        conc[:, k:k + 2] -= 34; conc[k:k + 2, :] -= 34
        conc[:, k + 2:k + 3] += 16; conc[k + 2:k + 3, :] += 16
    save('textures/hl/concrete', conc)
    wall = stains(solid(S, (150, 141, 124), 14, 8, 10), 34, 3)
    wall[0:3] -= 40; wall[124:127] -= 26
    wall -= (np.clip((y - 200) / 56, 0, 1) * 26)[:, :, None]
    save('textures/hl/plaster', wall)

    brick = solid(S, (128, 74, 58), 16, 16, 18)
    for row in range(8):
        off = 32 if row % 2 else 0
        for col in range(5):
            x0 = col * 64 + off; y0 = row * 32
            shade = rng.uniform(-18, 18)
            brick[y0 + 3:y0 + 31, np.arange(x0 + 3, x0 + 63) % S] += shade
            brick[y0:y0 + 3, :] = (150, 140, 126)
            brick[y0:y0 + 32, np.arange(x0, x0 + 3) % S] = (150, 140, 126)
    save('textures/hl/brick', stains(brick, 20))

    for name, col in (('red', (138, 52, 40)), ('blue', (44, 78, 118)), ('green', (66, 96, 66)), ('yellow', (170, 126, 44)), ('grey', (112, 116, 118))):
        img = solid(S, col, 10, 6, 8)
        ridge = np.sin(x / S * math.pi * 2 * 12)
        img *= (1 + 0.20 * np.clip(ridge * 2.2, -1, 1))[:, :, None]
        rust = np.clip(fbm(S, 5, 5) - 0.6, 0, 1) * 5
        rust = np.clip(rust + np.clip((y - 214) / 42, 0, 1) * fbm(S, 16) * 1.4, 0, 1)[:, :, None]
        img = img * (1 - rust) + np.array((104, 62, 34)) * rust
        for y0 in (0, 244):
            img[y0:y0 + 12] = np.array(col) * 0.62 + (rng.random((12, S, 1)) * 14)
        save('textures/hl/container_' + name, img)

    wood = solid(S, (148, 108, 66), 14, 8, 14)
    wood += (np.sin((y + fbm(S, 4) * 46) / 3.2) * 9)[:, :, None]
    for k in range(0, S, 51):
        wood[k:k + 2] -= 46
    frame = (x < 24) | (x >= 232) | (y < 24) | (y >= 232) | (np.abs(x - y) < 14)
    wood[frame] *= 0.78
    edge = (np.abs(x - 24) < 2) | (np.abs(x - 232) < 2) | (np.abs(y - 24) < 2) | (np.abs(y - 232) < 2)
    wood[edge] *= 0.5
    for px in (12, 243):
        for py in (12, 243, 128):
            wood[((x - px) ** 2 + (y - py) ** 2) < 14] = (58, 54, 50)
    save('textures/hl/crate', wood)

    metal = stains(solid(S, (92, 96, 100), 12, 8, 10), 20)
    dm = ((x % 32 - 16) ** 2 / 90 + (y % 32 - 16) ** 2 / 14 < 1) & (((x // 32 + y // 32) % 2) == 0)
    dm2 = ((x % 32 - 16) ** 2 / 14 + (y % 32 - 16) ** 2 / 90 < 1) & (((x // 32 + y // 32) % 2) == 1)
    metal[dm | dm2] += 34
    save('textures/hl/metal', metal)

    bags = solid(S, (136, 120, 86), 16, 12, 26)
    for row in range(8):
        off = 32 if row % 2 else 0
        u = ((x + off) % 64) / 64.0 * 2 - 1
        v = (y - row * 32) / 32.0 * 2 - 1
        m = (y >= row * 32) & (y < row * 32 + 32)
        sh = 1.12 - 0.5 * np.clip(np.abs(u) ** 6 + np.abs(v) ** 4, 0, 1) - 0.1 * v
        bags[m] *= sh[m][:, None]
    save('textures/hl/sandbag', bags)

    haz = stains(solid(S, (188, 150, 40), 8, 6, 14), 30)
    haz[((x + y) // 32) % 2 == 0] *= 0.24
    save('textures/hl/hazard', haz)
    save('textures/hl/dirt', stains(solid(S, (120, 100, 74), 26, 6, 30), 24))
    save('textures/hl/roof', stains(solid(S, (84, 80, 76), 14, 16, 30), 20))
    save('textures/hl/trim', stains(solid(S, (70, 72, 74), 10, 8, 10), 16))

    # ---- soldier uniforms
    def camo(base, c1, c2):
        img = solid(128, base, 6, 8, 12)
        for col, cells in ((c1, 7), (c2, 11)):
            img[fbm(128, cells, 3) > 0.58] = col
        return img + (rng.random((128, 128, 1)) - 0.5) * 16
    save('textures/models/camo_tan', camo((150, 128, 94), (112, 96, 66), (176, 158, 122)))
    save('textures/models/camo_green', camo((92, 100, 68), (58, 66, 42), (128, 120, 84)))
    save('textures/models/camo_red', camo((142, 62, 52), (92, 36, 32), (170, 104, 84)))
    save('textures/models/camo_blue', camo((62, 86, 130), (34, 48, 82), (100, 122, 156)))
    save('textures/models/band_red', solid(16, (235, 45, 35), 4))
    save('textures/models/band_blue', solid(16, (40, 130, 255), 4))

    def mat(name, color, var=8, grain=12, scratch=0):
        img = solid(128, color, var, 8, grain)
        for _ in range(scratch):
            px, py = rng.integers(0, 120), rng.integers(0, 127)
            img[py, px:px + rng.integers(3, 8)] += 30
        save('textures/models/' + name, img)
    mat('gunmetal', (62, 64, 68), 8, 14, 60)
    mat('polymer', (36, 37, 40), 5, 16)
    mat('steel', (122, 124, 128), 10, 10, 90)
    mat('black', (14, 14, 15), 2, 6)
    mat('fde', (146, 118, 82), 8, 14, 20)
    mat('wood', (112, 70, 38), 20, 10)
    mat('glove', (58, 54, 46), 10, 22)
    mat('sleeve', (116, 106, 80), 26, 20)
    mat('skin', (182, 136, 108), 10, 8)
    mat('gear', (80, 76, 58), 12, 22)
    mat('boot', (48, 40, 32), 8, 18)
    mat('helmet', (92, 90, 66), 12, 20)
    mat('lens', (26, 46, 58), 4, 4)
    mat('brass', (176, 138, 64), 10, 8)
    mat('nade', (58, 72, 44), 8, 14)
    mat('optic_red', (255, 60, 40), 2, 2)

    sky()
    hud()

def sky():
    S = 512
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
        save('env/hl_' + name, col)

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

    def box(self, mat, x0, x1, y0, y1, z0, z1, bevel=0.18, pitch=0.0, pivot=None):
        """chamfered box, optionally pitched (degrees, positive raises +x) about pivot"""
        c = np.array(((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2))
        h = np.array(((x1 - x0) / 2, (y1 - y0) / 2, (z1 - z0) / 2))
        b = min(bevel, h.min() * 0.6)
        piv = c if pivot is None else np.array(pivot, float)
        a = math.radians(pitch)
        def rot(p):
            d = p - piv
            return piv + np.array((d[0] * math.cos(a) - d[2] * math.sin(a), d[1], d[0] * math.sin(a) + d[2] * math.cos(a)))
        def v(sx, sy, sz, full):
            off = np.array((sx, sy, sz)) * (h - b)
            off[full] += (sx, sy, sz)[full] * b
            return rot(c + off)
        rc = rot(c)
        S = (-1, 1)
        for ax in range(3):
            o1, o2 = (ax + 1) % 3, (ax + 2) % 3
            for s in S:
                pts = []
                for t1, t2 in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                    sg = [0, 0, 0]; sg[ax] = s; sg[o1] = t1; sg[o2] = t2
                    pts.append(v(*sg, ax))
                self.quad_out(mat, pts, rc)
            for s1 in S:
                for s2 in S:
                    a1 = [0, 0, 0]; a1[o1] = s1; a1[o2] = s2; a1[ax] = -1
                    a2 = list(a1); a2[ax] = 1
                    self.quad_out(mat, [v(*a1, o1), v(*a2, o1), v(*a2, o2), v(*a1, o2)], rc)
        for sx in S:
            for sy in S:
                for sz in S:
                    self.quad_out(mat, [v(sx, sy, sz, 0), v(sx, sy, sz, 1), v(sx, sy, sz, 2)], rc)

    def cyl(self, mat, p0, p1, r0, r1=None, n=10, caps=True):
        r1 = r0 if r1 is None else r1
        p0, p1 = np.array(p0, float), np.array(p1, float)
        d = p1 - p0; d /= np.linalg.norm(d)
        a = np.cross(d, (0, 0, 1) if abs(d[2]) < 0.9 else (1, 0, 0)); a /= np.linalg.norm(a)
        b = np.cross(d, a)
        ring = lambda p, r: [p + (a * math.cos(t) + b * math.sin(t)) * r for t in np.linspace(0, 2 * math.pi, n, endpoint=False)]
        A, B = ring(p0, r0), ring(p1, r1)
        mid = (p0 + p1) / 2
        for i in range(n):
            j = (i + 1) % n
            self.quad_out(mat, [A[i], A[j], B[j], B[i]], mid)
        if caps:
            self.quad_out(mat, A, mid); self.quad_out(mat, B, mid)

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
def hand(m, at, side, grip_axis='z'):
    """gloved hand wrapped around a grip, with a sleeve running back off screen"""
    x, y, z = at
    s = 1 if side == 'left' else -1
    if grip_axis == 'z':          # pistol grip
        m.box('glove', x - 1.5, x + 0.9, y - 1.25, y + 1.25, z - 1.6, z + 1.4, 0.6)
        for k in range(3):
            m.box('glove', x + 0.6, x + 1.6, y - 1.15, y + 1.15, z + 0.55 - k * 0.95, z + 1.35 - k * 0.95, 0.3)
        m.box('glove', x - 0.6, x + 1.2, y - s * 1.5 - 0.4, y - s * 1.5 + 0.4, z + 0.7, z + 1.5, 0.3)
        wrist = np.array((x - 1.4, y + s * 0.3, z - 1.2))
    else:                          # under a handguard
        m.box('glove', x - 1.7, x + 1.7, y - 1.3, y + 1.3, z - 1.3, z + 0.1, 0.55)
        for k in range(4):
            m.box('glove', x - 1.6 + k * 0.85, x - 0.9 + k * 0.85, y - s * 1.35 - 0.4, y - s * 1.35 + 0.4, z - 0.6, z + 1.3, 0.25)
        m.box('glove', x - 0.6, x + 1.2, y + s * 1.25 - 0.4, y + s * 1.25 + 0.4, z - 0.4, z + 0.9, 0.3)
        wrist = np.array((x - 1.2, y + s * 0.5, z - 0.9))
    elbow = wrist + np.array((-9.0, s * 3.6, -5.0))
    mid = wrist + (elbow - wrist) * 0.16
    m.cyl('glove', wrist, mid, 1.15, 1.3)
    m.cyl('sleeve', mid, elbow, 1.45, 2.3)
    m.cyl('sleeve', elbow, elbow + (-8.0, s * 3.0, -3.5), 2.3, 2.7)

def irons(m, rear_x, front_x, z, base_z):
    """notch and post with their tops at height z"""
    for s in (-1, 1):
        m.box('black', rear_x - 0.3, rear_x + 0.3, s * 0.34 - 0.2, s * 0.34 + 0.2, base_z, z + 0.04, 0.05)
    m.box('black', rear_x - 0.3, rear_x + 0.3, -0.54, 0.54, base_z, z - 0.55, 0.05)
    m.box('black', front_x - 0.2, front_x + 0.2, -0.1, 0.1, base_z - 0.3, z, 0.02)
    m.box('optic_red', front_x - 0.21, front_x - 0.19, -0.07, 0.07, z - 0.14, z, 0.0)

def rifle(m):
    m.box('gunmetal', -4, 6, -0.9, 0.9, 0.2, 2.3, 0.3)            # upper
    m.box('gunmetal', -3.5, 4, -0.8, 0.8, -1.0, 0.4, 0.2)         # lower
    m.box('polymer', 6, 13.5, -1.05, 1.05, 0.15, 2.25, 0.5)       # handguard
    for k in range(6):
        m.box('black', 6.7 + k * 1.1, 7.2 + k * 1.1, -1.09, 1.09, 0.8, 1.5, 0.05)
        m.box('black', -3.6 + k * 1.6, -2.9 + k * 1.6, -0.55, 0.55, 2.28, 2.55, 0.05)
    m.cyl('gunmetal', (13.5, 0, 1.3), (18, 0, 1.3), 0.38)
    m.cyl('black', (18, 0, 1.3), (19.6, 0, 1.3), 0.58)
    m.box('polymer', -0.6, 1.2, -0.62, 0.62, -3.9, -0.6, 0.35, pitch=18, pivot=(0.3, 0, -0.8))
    m.box('gunmetal', 2.3, 4.4, -0.55, 0.55, -3.0, -0.6, 0.15, pitch=8, pivot=(3.3, 0, -0.8))
    m.box('gunmetal', 2.6, 4.7, -0.55, 0.55, -5.0, -2.9, 0.15, pitch=18, pivot=(3.3, 0, -3))
    m.box('black', 0.6, 2.4, -0.15, 0.15, -1.9, -1.65, 0.05)
    m.cyl('black', (-4, 0, 1.4), (-7, 0, 1.4), 0.6)
    m.box('polymer', -11.5, -6.5, -0.8, 0.8, -0.8, 2.0, 0.4)
    m.box('black', -12, -11.4, -0.9, 0.9, -1.4, 2.2, 0.25)
    # red dot optic: an open frame around the sight line at z = 4.2
    m.box('black', -1.6, 1.6, -0.7, 0.7, 2.3, 3.05, 0.2)
    for s in (-1, 1):
        m.box('black', -0.4, 0.4, s * 1.18 - 0.17, s * 1.18 + 0.17, 3.0, 5.15, 0.1)
    m.box('black', -0.4, 0.4, -1.3, 1.3, 5.1, 5.45, 0.12)
    m.box('black', -0.45, 0.45, -1.2, 1.2, 3.0, 3.25, 0.08)
    m.box('black', 10.9, 11.3, -0.16, 0.16, 2.25, 3.0, 0.05)

def smg(m):
    m.box('gunmetal', -4, 6.5, -0.85, 0.85, 0.2, 2.2, 0.6)
    m.box('polymer', -3, 3.5, -0.8, 0.8, -0.9, 0.4, 0.2)
    m.box('polymer', 6.5, 10.5, -1.0, 1.0, -0.1, 1.9, 0.55)
    m.cyl('gunmetal', (10.5, 0, 1.2), (13.5, 0, 1.2), 0.36)
    m.cyl('black', (12.6, 0, 1.2), (13.6, 0, 1.2), 0.52)
    m.cyl('gunmetal', (-1, 0, 2.3), (9, 0, 2.3), 0.34)
    m.box('polymer', -0.6, 1.2, -0.6, 0.6, -3.7, -0.6, 0.35, pitch=18, pivot=(0.3, 0, -0.8))
    m.box('black', 2.6, 4.2, -0.45, 0.45, -3.4, -0.5, 0.12, pitch=10, pivot=(3.4, 0, -0.8))
    m.box('black', 2.9, 4.5, -0.45, 0.45, -5.8, -3.3, 0.12, pitch=22, pivot=(3.4, 0, -3.4))
    for s in (-0.7, 0.7):
        m.cyl('gunmetal', (-4, s, 1.0), (-9.5, s, 1.0), 0.22, n=6)
    m.box('black', -10.2, -9.4, -1.0, 1.0, -1.6, 1.8, 0.25)
    irons(m, -2.5, 8.6, 3.5, 2.2)

def shotgun(m):
    m.box('gunmetal', -4, 4, -0.85, 0.85, -0.4, 2.1, 0.55)
    m.cyl('gunmetal', (4, 0, 1.5), (19, 0, 1.5), 0.55)
    m.cyl('black', (4, 0, 0.3), (16.5, 0, 0.3), 0.5)
    m.cyl('polymer', (6.5, 0, 0.35), (12.5, 0, 0.35), 0.95, n=12)
    for k in range(7):
        m.cyl('black', (7.0 + k * 0.78, 0, 0.35), (7.3 + k * 0.78, 0, 0.35), 1.02, n=12)
    m.box('polymer', -0.8, 1.0, -0.6, 0.6, -3.6, -0.2, 0.35, pitch=26, pivot=(0.1, 0, -0.4))
    m.box('wood', -11.5, -4, -0.75, 0.75, -2.0, 1.3, 0.55, pitch=10, pivot=(-4, 0, 0.5))
    m.box('black', 1.0, 2.6, -0.15, 0.15, -1.3, -1.05, 0.05)
    irons(m, -2.0, 18.2, 3.0, 2.0)
    for k in range(3):
        m.cyl('optic_red', (-2.4 + k * 1.3, -0.95, 0.4), (-1.3 + k * 1.3, -0.95, 0.4), 0.38, n=8)

def sniper(m):
    m.box('fde', -5, 6, -0.9, 0.9, -0.6, 1.6, 0.5)
    m.box('fde', 6, 12, -0.85, 0.85, -0.2, 1.3, 0.5)
    m.cyl('gunmetal', (-3, 0, 1.8), (5, 0, 1.8), 0.7)
    m.cyl('gunmetal', (5, 0, 1.7), (24, 0, 1.7), 0.42)
    m.cyl('black', (23, 0, 1.7), (25.5, 0, 1.7), 0.65)
    m.box('fde', -12.5, -5, -0.8, 0.8, -2.2, 1.0, 0.5, pitch=8, pivot=(-5, 0, 0.3))
    m.box('black', -13.2, -12.4, -0.85, 0.85, -3.3, 0.3, 0.25)
    m.box('fde', -1.0, 0.8, -0.6, 0.6, -3.6, -0.4, 0.35, pitch=20, pivot=(0, 0, -0.6))
    m.box('black', 1.6, 4.4, -0.55, 0.55, -2.2, -0.5, 0.15)
    for x in (-1.0, 3.5):
        m.box('black', x, x + 0.8, -0.45, 0.45, 2.2, 3.2, 0.1)
    m.cyl('black', (-3, 0, 3.8), (6, 0, 3.8), 0.7, n=14)
    m.cyl('black', (6, 0, 3.8), (8.5, 0, 3.8), 0.7, 1.2, n=14)
    m.cyl('black', (-4.5, 0, 3.8), (-3, 0, 3.8), 0.95, 0.7, n=14)
    m.cyl('lens', (8.5, 0, 3.8), (8.6, 0, 3.8), 1.0, n=14)
    m.cyl('black', (1.2, 0, 4.3), (1.2, 0, 5.1), 0.45)
    m.cyl('steel', (-1.5, -0.8, 1.7), (-1.5, -2.2, 1.0), 0.25)
    m.cyl('steel', (-1.5, -2.2, 1.0), (-1.5, -2.6, 0.8), 0.45)

def lmg(m):
    m.box('gunmetal', -5, 7, -1.2, 1.2, -0.6, 2.3, 0.4)
    m.box('polymer', -3, 3, -1.3, 1.3, 2.2, 2.7, 0.2)
    m.box('polymer', 7, 12.5, -1.25, 1.25, -0.4, 1.3, 0.55)
    m.cyl('gunmetal', (7, 0, 1.8), (19.5, 0, 1.8), 0.55)
    m.cyl('black', (19.5, 0, 1.8), (21.5, 0, 1.8), 0.75)
    m.box('fde', 0.5, 6, -1.0, 3.2, -4.8, -0.8, 0.5)
    for k in range(5):
        m.box('brass', 1.6 + k * 0.45, 1.95 + k * 0.45, 1.2, 2.2, -0.9 + k * 0.2, -0.4 + k * 0.2, 0.08)
    m.box('polymer', -1.0, 0.9, -0.65, 0.65, -3.8, -0.6, 0.35, pitch=20, pivot=(0, 0, -0.8))
    m.box('polymer', -12.5, -5, -0.9, 0.9, -2.0, 1.9, 0.6)
    for s in (-1, 1):
        m.cyl('black', (13, s * 0.6, 0.8), (18.5, s * 1.4, -1.4), 0.25, n=6)
    irons(m, -3.5, 16.5, 4.0, 2.6)

def pistol(m):
    m.box('steel', -2.2, 5.2, -0.55, 0.55, 0.6, 2.1, 0.22)
    m.box('polymer', -2.0, 4.8, -0.52, 0.52, -0.1, 0.65, 0.15)
    m.box('polymer', -1.8, 0.4, -0.58, 0.58, -3.6, 0.2, 0.3, pitch=16, pivot=(-0.7, 0, 0))
    for k in range(5):
        m.box('black', -1.9 + k * 0.4, -1.7 + k * 0.4, -0.58, 0.58, 0.8, 1.9, 0.03)
    m.cyl('black', (5.2, 0, 1.45), (5.5, 0, 1.45), 0.3)
    m.box('black', 0.6, 2.2, -0.12, 0.12, -1.15, -0.95, 0.04)
    m.box('black', 2.0, 2.3, -0.12, 0.12, -1.1, 0.0, 0.04)
    irons(m, -1.7, 4.7, 2.85, 2.1)

def magnum(m):
    m.box('gunmetal', -1.8, 2.6, -0.5, 0.5, -0.2, 2.1, 0.2)
    m.cyl('steel', (-0.6, 0, 0.8), (2.2, 0, 0.8), 1.05, n=12)
    for k in range(6):
        a = k * math.pi / 3
        m.cyl('black', (-0.5, math.cos(a) * 0.98, 0.8 + math.sin(a) * 0.98), (1.2, math.cos(a) * 0.98, 0.8 + math.sin(a) * 0.98), 0.2, n=6)
    m.cyl('steel', (2.4, 0, 1.55), (8.4, 0, 1.55), 0.46)
    m.box('steel', 2.6, 8.4, -0.3, 0.3, 0.5, 1.25, 0.15)
    m.box('steel', 2.6, 8.4, -0.2, 0.2, 1.9, 2.3, 0.08)
    m.box('wood', -3.0, -0.8, -0.65, 0.65, -3.6, 0.3, 0.45, pitch=24, pivot=(-1.6, 0, 0))
    m.box('black', 0.3, 1.8, -0.12, 0.12, -1.2, -1.0, 0.04)
    irons(m, -1.5, 8.0, 2.95, 2.1)

def knife(m):
    m.box('polymer', -2.6, 1.4, -0.45, 0.45, -0.7, 0.7, 0.3)
    m.box('black', 1.4, 1.9, -0.6, 0.6, -1.2, 1.2, 0.15)
    m.box('steel', 1.9, 8.2, -0.13, 0.13, -0.6, 0.75, 0.05)
    m.poly('steel', [(8.2, 0.13, -0.6), (10.6, 0, 0.75), (8.2, 0.13, 0.75)][::-1])
    m.poly('steel', [(8.2, -0.13, -0.6), (8.2, -0.13, 0.75), (10.6, 0, 0.75)][::-1])
    m.box('black', 2.2, 7.6, -0.15, 0.15, 0.15, 0.4, 0.03)

# name: builder, sight(x,z), eye distance, hip(fwd,left,up), support hand (x,z) or None
WEAPONS = [
    ('knife', knife, (0, 0), 12, (13, -5.5, -5.5), None),
    ('ar', rifle, (0, 4.2), 11, (12.5, -4.6, -6.4), (9.5, 0.2)),
    ('smg', smg, (-2.5, 3.5), 9.5, (12, -4.4, -5.8), (8.5, -0.1)),
    ('shotgun', shotgun, (-2.0, 3.0), 9.5, (13, -4.6, -5.8), (9.5, -0.5)),
    ('sniper', sniper, (-4.5, 3.8), 7, (13, -4.8, -6.4), (8, -0.2)),
    ('lmg', lmg, (-3.5, 4.0), 10, (13.5, -5.2, -7.2), (9.5, -0.4)),
    ('pistol', pistol, (-1.7, 2.85), 12, (14, -4.2, -5.0), None),
    ('magnum', magnum, (-1.5, 2.95), 12.5, (14, -4.2, -5.0), None),
]
ORDER = ['none', 'knife', 'ar', 'smg', 'shotgun', 'sniper', 'lmg', 'pistol', 'magnum', 'grenade']

def weapons(src_header):
    data = {}
    for name, fn, sight, eye, hip, support in WEAPONS:
        world = Model(); fn(world); world.write('models/w_%s.md3' % name)
        allp = np.array([p for v, _ in world.surf.values() for p, _, _ in v])
        tip = allp[:, 0].max()
        mz = allp[allp[:, 0] > tip - 0.3][:, 2].mean()
        view = Model(); fn(view)
        if name in ('pistol', 'magnum'):
            hand(view, (-0.8, 0, -1.6), 'right')
            hand(view, (-0.6, 0.7, -2.6), 'left')
        else:
            hand(view, (-0.4, 0, -2.2) if name != 'knife' else (-0.6, 0, -0.1), 'right')
            if support:
                hand(view, (support[0], 0, support[1]), 'left', 'x')
        view.write('models/v_%s.md3' % name)
        data[name] = ((tip, mz), sight, hip, eye)
    g = Model()
    g.cyl('nade', (0, 0, -1.6), (0, 0, 1.4), 1.7, 1.7, n=8)
    g.cyl('nade', (0, 0, 1.4), (0, 0, 2.0), 1.7, 0.8, n=8)
    g.cyl('steel', (0, 0, 2.0), (0, 0, 2.8), 0.6)
    g.box('steel', -0.2, 1.8, -0.25, 0.25, 2.4, 2.8, 0.08)
    g.write('models/w_grenade.md3')

    out = 'typedef struct { float muzzle[2], sight[2], hip[3], eye; } weaponData_t;\n'
    out += '// generated by tools/assets.py\nstatic const weaponData_t weaponData[WP_NUM_WEAPONS] = {\n'
    for n in ORDER:
        mz, st, hip, eye = data.get(n, ((0, 0), (0, 0), (0, 0, 0), 0))
        out += '\t{ {%.2ff,%.2ff}, {%.2ff,%.2ff}, {%.2ff,%.2ff,%.2ff}, %.2ff },\n' % (*mz, *st, *hip, eye)
    open(src_header, 'w').write(out + '};\n')

def soldiers():
    def mk(name, fn):
        m = Model(); fn(m); m.write('models/p_%s.md3' % name)
    U = 'camo_tan'   # replaced per team by customShader
    mk('pelvis', lambda m: m.box(U, -3.4, 3.4, -5.6, 5.6, -2.5, 2.6, 1.6))
    def torso(m):
        m.box(U, -3.2, 3.2, -5.2, 5.2, 1.5, 9, 1.6)
        m.box(U, -3.6, 3.8, -6.8, 6.8, 8, 17.6, 2.2)
    mk('torso', torso)
    def vest(m):
        m.box('gear', 2.6, 5.0, -5.2, 5.2, 6.5, 15.5, 0.8)
        m.box('gear', -5.0, -2.8, -5.2, 5.2, 6.5, 16, 0.8)
        m.box('gear', -7.8, -4.6, -4.2, 4.2, 7, 15, 1.4)
        for y in (-3.4, 0, 3.4):
            m.box('gear', 4.6, 6.0, y - 1.3, y + 1.3, 6.8, 10.4, 0.4)
        m.box('black', -3.8, 3.8, -5.5, 5.5, 3.0, 4.6, 0.4)
        for y in (-4.4, 4.4):
            m.box('gear', -3.6, 3.6, y - 1.0, y + 1.0, 15.5, 18.2, 0.6)
    mk('vest', vest)
    def head(m):
        m.cyl('skin', (0, 0, -1), (0, 0, 2.6), 1.9)
        m.box('skin', -3.0, 3.1, -2.9, 2.9, 1.6, 8.6, 1.9)
        m.box('black', 2.4, 3.5, -2.8, 2.8, 5.3, 7.1, 0.5)
        m.box('lens', 3.2, 3.65, -2.4, 2.4, 5.6, 6.8, 0.2)
        m.box('gear', 1.4, 3.4, -2.5, 2.5, 1.5, 4.2, 0.7)
        m.box('helmet', -4.0, 3.8, -3.8, 3.8, 6.9, 11.6, 2.4)
        m.box('helmet', -4.2, -2.0, -3.6, 3.6, 4.6, 7.4, 0.9)
        m.box('black', -1.4, 0.8, -4.1, 4.1, 4.6, 7.0, 0.5)
        m.box('black', 3.4, 4.4, -0.8, 0.8, 8.6, 9.8, 0.3)
    mk('head', head)
    mk('uleg', lambda m: (m.cyl(U, (0, 0, 0.5), (0, 0, -12.6), 3.1, 2.3), m.box('gear', -1.8, 2.0, -3.4, 3.4, -9, -5, 0.8)))
    mk('lleg', lambda m: (m.cyl(U, (0, 0, 0.4), (0, 0, -11.2), 2.35, 1.85), m.box('black', 1.2, 2.9, -1.8, 1.8, -1.9, 1.3, 0.8), m.cyl('boot', (0, 0, -8.5), (0, 0, -12), 2.1, 2.1)))
    mk('boot', lambda m: (m.box('boot', -2.3, 4.6, -2.1, 2.1, -1.5, 1.6, 0.9), m.box('black', -2.5, 4.8, -2.2, 2.2, -1.6, -0.8, 0.2)))
    mk('uarm', lambda m: m.cyl(U, (0, 0, 1.2), (0, 0, -9.4), 2.3, 1.75))
    mk('farm', lambda m: (m.cyl(U, (0, 0, 0.4), (0, 0, -6.6), 1.8, 1.35), m.box('glove', -1.3, 1.5, -1.3, 1.3, -10.2, -6.4, 0.7)))
    mk('band', lambda m: m.cyl('band_red', (0, 0, -2.0), (0, 0, -4.6), 2.45, 2.3, caps=False))

# ---------------------------------------------------------------- sounds
SR = 22050

def wav(name, data):
    data = np.clip(data, -1, 1)
    with wave.open(path('sound/%s.wav' % name), 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes((data * 32000).astype('<i2').tobytes())

def lowpass(x, hz):
    a = math.exp(-2 * math.pi * hz / SR)
    out = np.empty_like(x); acc = 0.0
    for i, v in enumerate(x.tolist()):
        acc = v * (1 - a) + acc * a; out[i] = acc
    return out

def env(n, attack, decay):
    t = np.arange(n) / SR
    return np.minimum(1, t / max(attack, 1e-4)) * np.exp(-t / decay)

def noise1(n):
    return rng.uniform(-1, 1, n)

def gunshot(dur, crack, body_hz, body_decay, tail, punch_hz=90, loud=1.0):
    n = int(SR * dur)
    x = noise1(n) * env(n, 0.0004, crack) * 0.9
    x += lowpass(noise1(n), body_hz) * env(n, 0.001, body_decay) * 2.0
    t = np.arange(n) / SR
    x += np.sin(2 * math.pi * np.cumsum(punch_hz * np.exp(-t * 14) + 35) / SR) * env(n, 0.001, body_decay * 1.3) * 0.9
    x += lowpass(noise1(n), 1400) * env(n, 0.02, tail) * 0.55
    d = int(SR * 0.085)
    x[d:] += lowpass(x[:-d], 2200) * 0.22
    x = np.tanh(x * 1.5)
    x[-800:] *= np.linspace(1, 0, 800)
    return x * 0.85 * loud

def click(n, at, hz, decay, amp):
    out = np.zeros(n); i = int(at * SR); m = n - i
    t = np.arange(m) / SR
    out[i:] = (np.sin(2 * math.pi * hz * t) * 0.5 + noise1(m) * 0.7) * np.exp(-t / decay) * amp
    return out

def sounds():
    wav('fire_ar', gunshot(0.55, 0.012, 2600, 0.045, 0.14, 110))
    wav('fire_smg', gunshot(0.4, 0.008, 3200, 0.030, 0.09, 140, 0.85))
    wav('fire_shotgun', gunshot(0.9, 0.022, 1500, 0.11, 0.24, 75))
    wav('fire_sniper', gunshot(1.4, 0.018, 1900, 0.13, 0.45, 70))
    wav('fire_lmg', gunshot(0.6, 0.012, 1900, 0.06, 0.16, 85))
    wav('fire_pistol', gunshot(0.4, 0.007, 3000, 0.032, 0.08, 160, 0.75))
    wav('fire_magnum', gunshot(0.8, 0.016, 2000, 0.08, 0.22, 95))
    n = SR // 2
    wav('fire_knife', lowpass(noise1(n), 1800) * env(n, 0.06, 0.06) * 1.5)
    n = int(SR * 1.1)
    wav('reload', click(n, 0.08, 900, 0.02, 0.5) + click(n, 0.22, 600, 0.03, 0.35) + click(n, 0.68, 1100, 0.018, 0.55) + click(n, 0.95, 1500, 0.025, 0.7))
    n = SR // 6
    wav('empty', click(n, 0.0, 2200, 0.008, 0.5))
    wav('raise', click(n, 0.02, 700, 0.02, 0.3) + click(n, 0.09, 1300, 0.012, 0.25))
    n = SR // 5
    for i, hz in enumerate((420, 520, 470, 380)):
        wav('step%d' % (i + 1), lowpass(noise1(n), hz * 2.5) * env(n, 0.004, 0.028) * 1.1)
    wav('jump', lowpass(noise1(n), 900) * env(n, 0.02, 0.05) * 0.8)
    wav('land', lowpass(noise1(n), 500) * env(n, 0.002, 0.05) * 2.2)
    def tone(dur, f0, f1, decay, amp, rough=0.0):
        n = int(SR * dur); f = np.linspace(f0, f1, n)
        ph = 2 * math.pi * np.cumsum(f) / SR
        x = np.sin(ph) + 0.4 * np.sin(2 * ph) + rough * lowpass(noise1(n), 1500) * 3
        return x * env(n, 0.008, decay) * amp
    wav('pain', tone(0.28, 190, 130, 0.09, 0.4, 0.6))
    wav('death', tone(0.7, 170, 70, 0.22, 0.45, 0.7))
    wav('hit', tone(0.07, 1900, 1700, 0.018, 0.35, 0.3))
    wav('feedback/hit', tone(0.07, 1900, 1700, 0.018, 0.35, 0.3))
    k = np.concatenate([tone(0.07, 900, 900, 0.05, 0.3), tone(0.16, 1350, 1350, 0.07, 0.3)])
    wav('kill', k)
    wav('spawn', tone(0.3, 300, 620, 0.12, 0.18))
    wav('click', tone(0.05, 800, 700, 0.015, 0.3))
    n = int(SR * 1.8)
    t = np.arange(n) / SR
    boom = lowpass(noise1(n), 500) * env(n, 0.002, 0.35) * 4 + noise1(n) * env(n, 0.0005, 0.05) + np.sin(2 * math.pi * np.cumsum(70 * np.exp(-t * 3) + 25) / SR) * env(n, 0.003, 0.4)
    boom = np.tanh(boom * 1.4) * 0.95; boom[-2000:] *= np.linspace(1, 0, 2000)
    wav('explode', boom)
    n = SR // 5
    wav('bounce', click(n, 0, 1700, 0.02, 0.4) + click(n, 0, 2600, 0.012, 0.25))
    wav('impact', click(n, 0, 3100, 0.012, 0.25) + lowpass(noise1(n), 2500) * env(n, 0.001, 0.02))
    wav('throw', lowpass(noise1(SR // 3), 1200) * env(SR // 3, 0.08, 0.07) * 1.4)
    wav('melee', lowpass(noise1(SR // 4), 2400) * env(SR // 4, 0.05, 0.05) * 1.4)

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
    for f in ('smoke', 'blood', 'shadow'):
        s += fx('fx_' + f, 'gfx/fx/%s.tga' % f, 'blend')
    for f in ('hole', 'scorch'):
        s += fx('fx_' + f, 'gfx/fx/%s.tga' % f, 'blend', 'rgbGen exactVertex\n\t\talphaGen vertex', '\tpolygonOffset\n')
    for u in ('tan', 'green', 'red', 'blue'):
        s += 'uniform_%s\n{\n\t{\n\t\tmap textures/models/camo_%s.tga\n\t\trgbGen lightingDiffuse\n\t}\n}\n' % (u, u)
    for u in ('red', 'blue'):
        s += 'band_%s\n{\n\t{\n\t\tmap textures/models/band_%s.tga\n\t\trgbGen identityLighting\n\t}\n}\n' % (u, u)
    s += 'textures/models/optic_red\n{\n\t{\n\t\tmap textures/models/optic_red.tga\n\t\trgbGen identity\n\t}\n}\n'
    s += 'textures/hl/sky\n{\n\tsurfaceparm sky\n\tsurfaceparm noimpact\n\tsurfaceparm nomarks\n\tsurfaceparm nolightmap\n\tskyparms env/hl 512 -\n}\n'
    open(path('scripts/hardline.shader'), 'w').write(s)

def build(root, header):
    global ROOT
    ROOT = root
    textures(); weapons(header); soldiers(); sounds(); scripts()
