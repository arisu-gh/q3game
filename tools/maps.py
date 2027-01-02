"""Maps built from axis aligned boxes, compiled straight to Quake III BSP (IBSP 46).

Writes brushes and a BSP tree for collision, visible faces with baked lightmaps
(sun shadows and ambient occlusion), a light grid for models, spawns and a bot nav graph.
"""
import math, os, struct
import numpy as np

SKY = 'textures/hl/sky'
SNOWSKY = 'textures/hl/snowsky'
SUN = np.array((0.45, 0.3, 0.84)); SUN = SUN / np.linalg.norm(SUN)
SUN_COL = np.array((1.00, 0.92, 0.78)) * 0.95
SKY_COL = np.array((0.56, 0.63, 0.76)) * 1.02
BOUNCE = np.array((0.24, 0.21, 0.18))
LUXEL = 4.0
PAGE = 128

class Box:
    def __init__(self, x0, y0, z0, x1, y1, z1, tex, clip=False, detail=False):
        self.mn = np.array((min(x0, x1), min(y0, y1), min(z0, z1)), float)
        self.mx = np.array((max(x0, x1), max(y0, y1), max(z0, z1)), float)
        self.tex = tex
        self.clip = clip          # invisible player blocker
        self.sky = tex in (SKY, SNOWSKY)
        self.detail = detail      # seen but not collided with: trim, ribs, frames

class Map:
    def __init__(self, name, half_x, half_y, floor_tex):
        self.name, self.hx, self.hy = name, half_x, half_y
        self.boxes, self.spawns, self.lights = [], [], []
        self.sites, self.sides = [], {'attack': [], 'defend': []}     # Search and Destroy
        self.skytex, self.screened = SKY, False
        self.luxel, self.spacing = 4.0, 112      # big maps use coarser lightmaps and bot graphs
        self.box(-half_x, -half_y, -32, half_x, half_y, 0, floor_tex)

    def box(self, x0, y0, z0, x1, y1, z1, tex, mirror=False, clip=False):
        t = tex if tex.startswith('textures/') else 'textures/hl/' + tex
        self.boxes.append(Box(x0, y0, z0, x1, y1, z1, t, clip))
        if mirror:     # rotate 180 degrees so both teams get the same ground
            self.boxes.append(Box(-x1, -y1, z0, -x0, -y0, z1, t, clip))

    def deco(self, x0, y0, z0, x1, y1, z1, tex, mirror=False):
        t = 'textures/hl/' + tex
        self.boxes.append(Box(x0, y0, z0, x1, y1, z1, t, detail=True))
        if mirror:
            self.boxes.append(Box(-x1, -y1, z0, -x0, -y0, z1, t, detail=True))

    def spawn(self, x, y, angle, z=0, mirror=True):
        self.spawns.append((x, y, z + 25, angle))
        if mirror:
            self.spawns.append((-x, -y, z + 25, (angle + 180) % 360))

    def site(self, x, y, r=96):
        """a bomb site (A first, then B), outlined in hazard stripes"""
        self.sites.append((x, y, 25))
        for a in ((x - r, y - r, x + r, y - r + 10), (x - r, y + r - 10, x + r, y + r),
                  (x - r, y - r + 10, x - r + 10, y + r - 10), (x + r - 10, y - r + 10, x + r, y + r - 10)):
            self.deco(a[0], a[1], 0, a[2], a[3], 0.6, 'hazard')

    def side(self, name, x, y0, angle, count=10, step=80):
        for i in range(count):
            self.sides[name].append((x, y0 + i * step, 25, angle))

    def sightlines(self):
        """how many attack/defend spawn pairs can see each other (eye to feet, chest or head)"""
        solid = [b for b in self.boxes if not b.detail and not b.sky and not b.clip]
        mn = np.array([b.mn for b in solid], float); mx = np.array([b.mx for b in solid], float)
        seen = 0
        for a in self.sides['attack']:
            for d in self.sides['defend']:
                eye = np.array((a[0], a[1], a[2] + 26), float)
                for dz in (-20, 0, 26):
                    ray = np.array((d[0], d[1], d[2] + dz), float) - eye
                    ray[ray == 0] = 1e-9
                    t0 = (mn - eye) / ray; t1 = (mx - eye) / ray
                    enter = np.minimum(t0, t1).max(1); leave = np.maximum(t0, t1).min(1)
                    if not np.any((enter <= leave) & (leave > 0) & (enter < 1)):
                        seen += 1
                        break
        return seen

    def check(self):
        """nothing may sit inside a spawn or a bomb site"""
        if self.screened and self.sightlines():
            raise ValueError('%s: the team spawns can see each other' % self.name)
        solid = [b for b in self.boxes if not b.detail and not b.sky]
        points = [(s, 17) for s in self.spawns] + [(s, 17) for l in self.sides.values() for s in l] + [(s, 48) for s in self.sites]
        for p, r in points:
            z = p[2] - 24
            for b in solid:
                if (b.mn[0] < p[0] + r and b.mx[0] > p[0] - r and b.mn[1] < p[1] + r and b.mx[1] > p[1] - r
                        and b.mn[2] < z + 56 and b.mx[2] > z + 0.5):
                    raise ValueError('%s: (%d, %d) is inside %s %s %s' % (self.name, p[0], p[1], b.tex, b.mn, b.mx))

    def stairs(self, x, y, z_top, width, direction, tex='metal', mirror=False, z0=0):
        """steps of 16 rising toward `direction`, ending at (x, y) at height z_top"""
        n = int((z_top - z0) // 16)
        dx, dy = {'+x': (1, 0), '-x': (-1, 0), '+y': (0, 1), '-y': (0, -1)}[direction]
        for i in range(n):
            h = z0 + 16 * (i + 1)
            back = (n - i) * 24
            ax, ay = x - dx * back, y - dy * back
            bx, by = ax + dx * 24, ay + dy * 24
            if dx:
                self.box(ax, y - width / 2, z0, bx, y + width / 2, h, tex, mirror)
            else:
                self.box(x - width / 2, ay, z0, x + width / 2, by, h, tex, mirror)

    def enclose(self, wall_tex, wall_h=208):
        hx, hy, t = self.hx, self.hy, 32
        for b in ((-hx - t, -hy - t, -32, hx + t, -hy, wall_h), (-hx - t, hy, -32, hx + t, hy + t, wall_h),
                  (-hx - t, -hy, -32, -hx, hy, wall_h), (hx, -hy, -32, hx + t, hy, wall_h)):
            self.box(*b, wall_tex)
        for b in ((-hx - t, -hy - t, wall_h, hx + t, -hy, 768), (-hx - t, hy, wall_h, hx + t, hy + t, 768),
                  (-hx - t, -hy, wall_h, -hx, hy, 768), (hx, -hy, wall_h, hx + t, hy, 768),
                  (-hx - t, -hy - t, 768, hx + t, hy + t, 800)):
            self.box(*b, self.skytex)

# -------------------------------------------------------------------- lighting
class Tracer:
    def __init__(self, boxes):
        solid = [b for b in boxes if not b.clip and not b.sky and not b.detail]
        self.mn = np.array([b.mn for b in solid]); self.mx = np.array([b.mx for b in solid])

    def blocked(self, origins, direction, maxdist, mn=None, mx=None):
        """which rays from origins (N,3) along direction hit a box within maxdist"""
        mn = self.mn if mn is None else mn; mx = self.mx if mx is None else mx
        d = np.where(np.abs(direction) < 1e-6, 1e-6, direction)
        inv = 1.0 / d
        hit = np.zeros(len(origins), bool)
        for k in range(0, len(mn), 24):
            a = (mn[k:k + 24][None] - origins[:, None]) * inv
            b = (mx[k:k + 24][None] - origins[:, None]) * inv
            near = np.minimum(a, b).max(-1); far = np.maximum(a, b).min(-1)
            hit |= ((near <= far) & (far > 0.05) & (near < maxdist)).any(1)
        return hit

    def shade(self, pts, normal):
        """baked light at points with a common normal"""
        n = len(pts)
        o = pts + normal * 1.5
        t = np.array((0, 0, 1.0)) if abs(normal[2]) < 0.9 else np.array((1.0, 0, 0))
        a = np.cross(normal, t); a /= np.linalg.norm(a); b = np.cross(normal, a)
        lo, hi = o.min(0) - 110, o.max(0) + 110
        near = np.all((self.mx > lo) & (self.mn < hi), axis=1)
        occ = np.zeros(n)
        dirs = []
        for elev, count, off in ((20, 6, 0.0), (52, 5, 0.6), (85, 1, 0.0)):
            for i in range(count):
                az = (i / count) * 2 * math.pi + off
                e = math.radians(elev)
                dirs.append(a * math.cos(az) * math.cos(e) + b * math.sin(az) * math.cos(e) + normal * math.sin(e))
        if near.any():
            for d in dirs:
                occ += self.blocked(o, d, 100, self.mn[near], self.mx[near])
        ao = 1 - occ / len(dirs) * 0.6
        ndl = max(0.0, float(normal @ SUN))
        sun = np.zeros(n)
        if ndl > 0:
            side = np.cross(SUN, (0, 0, 1.0)); side /= np.linalg.norm(side); up = np.cross(side, SUN)
            for du, dv in ((0, 0), (1, 0.4), (-0.4, 1), (-1, -0.4), (0.4, -1)):
                d = SUN + (side * du + up * dv) * 0.018
                sun += (~self.blocked(o, d / np.linalg.norm(d), 4000)) * ndl / 5
        sky = SKY_COL * (0.72 + 0.28 * max(-0.4, float(normal[2])))
        col = (sky + BOUNCE) * ao[:, None] + SUN_COL * sun[:, None]
        return col

# -------------------------------------------------------------------- faces
def subtract(rects, cut):
    out = []
    cu0, cv0, cu1, cv1 = cut
    for u0, v0, u1, v1 in rects:
        if cu0 >= u1 or cu1 <= u0 or cv0 >= v1 or cv1 <= v0:
            out.append((u0, v0, u1, v1)); continue
        if cu0 > u0: out.append((u0, v0, cu0, v1))
        if cu1 < u1: out.append((cu1, v0, u1, v1))
        a, b = max(u0, cu0), min(u1, cu1)
        if cv0 > v0: out.append((a, v0, b, cv0))
        if cv1 < v1: out.append((a, cv1, b, v1))
    return out

def visible_faces(boxes):
    for i, b in enumerate(boxes):
        if b.clip:
            continue
        for ax in range(3):
            u, v = [(1, 2), (0, 2), (0, 1)][ax]
            for s in (-1, 1):
                plane = b.mx[ax] if s > 0 else b.mn[ax]
                if ax == 2 and s < 0 and plane <= 0:
                    continue          # underside of anything resting on the floor
                rects = [(b.mn[u], b.mn[v], b.mx[u], b.mx[v])]
                for j, o in enumerate(boxes):
                    if i == j or o.clip:
                        continue
                    if s > 0:
                        covers = (o.mn[ax] <= plane + 0.01 and o.mx[ax] > plane + 0.01) or (j < i and abs(o.mx[ax] - plane) < 0.01)
                    else:
                        covers = (o.mx[ax] >= plane - 0.01 and o.mn[ax] < plane - 0.01) or (j < i and abs(o.mn[ax] - plane) < 0.01)
                    if covers:
                        rects = subtract(rects, (o.mn[u], o.mn[v], o.mx[u], o.mx[v]))
                for r in rects:
                    if r[2] - r[0] < 0.5 or r[3] - r[1] < 0.5:
                        continue
                    # keep each face small enough for one lightmap block
                    step = LUXEL * 62
                    nu = max(1, math.ceil((r[2] - r[0]) / step)); nv = max(1, math.ceil((r[3] - r[1]) / step))
                    for iu in range(nu):
                        for iv in range(nv):
                            yield (b, ax, s, plane, u, v,
                                   r[0] + (r[2] - r[0]) * iu / nu, r[1] + (r[3] - r[1]) * iv / nv,
                                   r[0] + (r[2] - r[0]) * (iu + 1) / nu, r[1] + (r[3] - r[1]) * (iv + 1) / nv)

class Atlas:
    def __init__(self):
        self.pages = []; self.x = self.y = self.h = 0

    def alloc(self, w, h):
        if not self.pages or self.x + w > PAGE:
            self.x = 0; self.y += self.h; self.h = 0
        if not self.pages or self.y + h > PAGE:
            self.pages.append(np.zeros((PAGE, PAGE, 3), np.uint8)); self.x = self.y = self.h = 0
        at = (len(self.pages) - 1, self.x, self.y)
        self.x += w; self.h = max(self.h, h)
        return at

def tonemap(c):
    return np.clip(c * 205, 0, 255).astype(np.uint8)

# -------------------------------------------------------------------- navigation
def build_nav(m, spacing=112):
    boxes = [b for b in m.boxes if not b.sky and not b.detail]
    mn = np.array([b.mn for b in boxes]); mx = np.array([b.mx for b in boxes])

    def footprint(x, y, r=15.0):
        return (mn[:, 0] < x + r) & (mx[:, 0] > x - r) & (mn[:, 1] < y + r) & (mx[:, 1] > y - r)

    def clear(x, y, z):               # z is feet height
        f = footprint(x, y)
        return not np.any(f & (mn[:, 2] < z + 56) & (mx[:, 2] > z + 0.5))

    def floor_under(x, y, z):
        f = footprint(x, y) & (mx[:, 2] <= z + 18.5)
        return mx[f, 2].max() if f.any() else -1e9

    def walk(a, b):
        dist = math.hypot(b[0] - a[0], b[1] - a[1])
        steps = max(1, int(dist / 8))
        z = a[2]
        for i in range(1, steps + 1):
            x = a[0] + (b[0] - a[0]) * i / steps; y = a[1] + (b[1] - a[1]) * i / steps
            nz = floor_under(x, y, z)
            if nz < -1e8 or z - nz > 150 or not clear(x, y, nz):
                return False
            z = nz
        return abs(z - b[2]) < 8

    nodes = []
    for x in np.arange(-m.hx + 40, m.hx - 30, spacing):
        for y in np.arange(-m.hy + 40, m.hy - 30, spacing):
            heights = {0.0}
            f = footprint(x, y, 2)
            heights |= {float(h) for h in mx[f, 2] if h < 200}
            for z in sorted(heights):
                if abs(floor_under(x, y, z) - z) < 0.5 and clear(x, y, z):
                    nodes.append((float(x), float(y), float(z)))
    links = [[] for _ in nodes]
    for i, a in enumerate(nodes):
        near = sorted((math.hypot(b[0] - a[0], b[1] - a[1]), j) for j, b in enumerate(nodes)
                      if j != i and abs(b[0] - a[0]) <= spacing and abs(b[1] - a[1]) <= spacing)
        for _, j in near:
            if len(links[i]) < 10 and walk(a, nodes[j]):
                links[i].append(j)
    # keep only what is reachable from the first spawn and can get back
    def reach(start, graph):
        seen = {start}; stack = [start]
        while stack:
            for j in graph[stack.pop()]:
                if j not in seen:
                    seen.add(j); stack.append(j)
        return seen
    rev = [[] for _ in nodes]
    for i, l in enumerate(links):
        for j in l:
            rev[j].append(i)
    sx, sy = m.spawns[0][0], m.spawns[0][1]
    start = min(range(len(nodes)), key=lambda i: math.hypot(nodes[i][0] - sx, nodes[i][1] - sy) + nodes[i][2] * 10)
    keep = sorted(reach(start, links) & reach(start, rev))
    remap = {old: new for new, old in enumerate(keep)}
    return [nodes[i] for i in keep], [[remap[j] for j in links[i] if j in remap] for i in keep]

# -------------------------------------------------------------------- BSP
def compile_map(m, outpath):
    global LUXEL, SUN_COL, SKY_COL, BOUNCE
    if m.skytex == SNOWSKY:
        SUN_COL = np.array((0.80, 0.84, 0.95)) * 0.5
        SKY_COL = np.array((0.66, 0.72, 0.84)) * 1.02
        BOUNCE = np.array((0.30, 0.32, 0.36))
    else:
        SUN_COL = np.array((1.00, 0.92, 0.78)) * 0.95
        SKY_COL = np.array((0.56, 0.63, 0.76)) * 1.02
        BOUNCE = np.array((0.24, 0.21, 0.18))
    LUXEL = m.luxel
    m.check()
    boxes = m.boxes
    shaders, shader_ix = [], {}
    def shader(name, surf=0, cont=1):
        key = (name, surf, cont)
        if key not in shader_ix:
            shader_ix[key] = len(shaders)
            shaders.append(struct.pack('<64sii', name.encode(), surf, cont))
        return shader_ix[key]
    def box_shader(b):
        if b.clip:
            return shader('textures/common/clip', 0x80 | 0x20 | 0x10, 0x10000)
        if b.sky:
            return shader(b.tex, 0x4 | 0x10 | 0x20 | 0x400, 1)
        return shader(b.tex, 0x1000 if b.tex.endswith(('metal', 'container_red', 'container_blue', 'container_green', 'container_grey', 'container_yellow')) else 0, 1)

    planes, plane_ix = [], {}
    def plane(n, d):
        key = (tuple(n), d)
        if key not in plane_ix:
            # planes come in opposite pairs, the positive facing one first
            pos = tuple(n) if sum(n) > 0 else tuple(-x for x in n)
            pd = d if sum(n) > 0 else -d
            plane_ix[(pos, pd)] = len(planes); planes.append((pos, pd))
            neg = tuple(-x for x in pos)
            plane_ix[(neg, -pd)] = len(planes); planes.append((neg, -pd))
        return plane_ix[key]

    brushes, sides = [], []
    for b in boxes:
        if b.detail:
            continue
        sh = box_shader(b)
        first = len(sides)
        for ax in range(3):
            lo = [0, 0, 0]; lo[ax] = -1; hi = [0, 0, 0]; hi[ax] = 1
            sides.append(struct.pack('<ii', plane(lo, -b.mn[ax]), sh))
            sides.append(struct.pack('<ii', plane(hi, b.mx[ax]), sh))
        brushes.append(struct.pack('<iii', first, 6, sh))

    # ---- surfaces and lightmaps
    tracer = Tracer(boxes)
    atlas = Atlas()
    verts, indexes, surfs, surf_bounds = [], [], [], []
    nverts = 0
    for (b, ax, s, pl, u, v, u0, v0, u1, v1) in visible_faces(boxes):
        normal = np.zeros(3); normal[ax] = s
        def pt(a, c):
            p = np.zeros(3); p[ax] = pl; p[u] = a; p[v] = c
            return p
        corners = [pt(u0, v0), pt(u1, v0), pt(u1, v1), pt(u0, v1)]
        cr = np.cross(corners[1] - corners[0], corners[2] - corners[0])
        order = [0, 1, 2, 0, 2, 3]
        if cr @ normal > 0:           # front faces are clockwise
            order = [0, 2, 1, 0, 3, 2]
        lm = (-1, 0, 0, 0, 0)
        lmst = [(0, 0)] * 4
        if not b.sky:
            w = max(2, int(math.ceil((u1 - u0) / LUXEL)) + 1); h = max(2, int(math.ceil((v1 - v0) / LUXEL)) + 1)
            page, lx, ly = atlas.alloc(w, h)
            us = np.linspace(u0, u1, w); vs = np.linspace(v0, v1, h)
            us[0] += 0.6; us[-1] -= 0.6; vs[0] += 0.6; vs[-1] -= 0.6   # stay out of neighbours
            gu, gv = np.meshgrid(us, vs)
            pts = np.zeros((w * h, 3)); pts[:, ax] = pl; pts[:, u] = gu.ravel(); pts[:, v] = gv.ravel()
            atlas.pages[page][ly:ly + h, lx:lx + w] = tonemap(tracer.shade(pts, normal)).reshape(h, w, 3)
            lm = (page, lx, ly, w, h)
            lmst = [((lx + 0.5) / PAGE, (ly + 0.5) / PAGE), ((lx + w - 0.5) / PAGE, (ly + 0.5) / PAGE),
                    ((lx + w - 0.5) / PAGE, (ly + h - 0.5) / PAGE), ((lx + 0.5) / PAGE, (ly + h - 0.5) / PAGE)]
        for k, p in enumerate(corners):
            rep = 256.0 if b.tex.endswith(('asphalt', 'dirt', 'grass', 'snow')) else 128.0
            flip = s if ax == 0 else -s      # keep lettering readable from outside
            st = (flip * p[u] / rep, -p[v] / rep) if ax < 2 else (p[0] / rep, -p[1] / rep)
            verts.append(struct.pack('<3f2f2f3f4B', *p, *st, *lmst[k], *normal, 255, 255, 255, 255))
        vecs = [0.0] * 9; vecs[6:9] = normal
        surfs.append(struct.pack('<12i3f9f2i', box_shader(b), -1, 1, nverts, 4, len(indexes), 6,
                                 lm[0], lm[1], lm[2], lm[3], lm[4], *corners[0], *vecs, 0, 0))
        indexes.extend(order)
        nverts += 4
        cs = np.array(corners)
        surf_bounds.append((cs.min(0), cs.max(0)))

    # ---- tree
    solid_boxes = [b for b in boxes if not b.detail]
    mn = np.array([b.mn for b in solid_boxes]); mx = np.array([b.mx for b in solid_boxes])
    sb0 = np.array([a for a, _ in surf_bounds]); sb1 = np.array([c for _, c in surf_bounds])
    nodes, leafs, leafsurfaces, leafbrushes = [], [], [], []

    def add_leaf(lo, hi):
        touching = np.nonzero(np.all((mn < hi - 0.01) & (mx > lo + 0.01), axis=1))[0]
        solid = any(not solid_boxes[i].clip and np.all(mn[i] <= lo + 0.01) and np.all(mx[i] >= hi - 0.01) for i in touching)
        brush_ids = np.nonzero(np.all((mn <= hi + 0.01) & (mx >= lo - 0.01), axis=1))[0]
        surf_ids = [] if solid else np.nonzero(np.all((sb0 <= hi + 0.1) & (sb1 >= lo - 0.1), axis=1))[0]
        leafs.append(struct.pack('<12i', -1 if solid else 0, -1 if solid else 0,
                                 *(int(x) for x in np.floor(lo)), *(int(x) for x in np.ceil(hi)),
                                 len(leafsurfaces), len(surf_ids), len(leafbrushes), len(brush_ids)))
        leafsurfaces.extend(int(i) for i in surf_ids)
        leafbrushes.extend(int(i) for i in brush_ids)
        return -len(leafs)

    def split(lo, hi, cand):
        cand = cand[np.all((mn[cand] < hi - 0.01) & (mx[cand] > lo + 0.01), axis=1)]
        best = None
        for ax in range(3):
            planes_ax = np.concatenate((mn[cand, ax], mx[cand, ax]))
            planes_ax = np.unique(planes_ax[(planes_ax > lo[ax] + 0.01) & (planes_ax < hi[ax] - 0.01)])
            for d in planes_ax:
                front = np.sum(mx[cand, ax] > d + 0.01); back = np.sum(mn[cand, ax] < d - 0.01)
                score = max(front, back) * 2 + (front + back) + abs(d - (lo[ax] + hi[ax]) / 2) / 4000
                if best is None or score < best[0]:
                    best = (score, ax, d)
        if best is None:
            return add_leaf(lo, hi)
        _, ax, d = best
        idx = len(nodes); nodes.append(None)
        n = [0, 0, 0]; n[ax] = 1
        flo = lo.copy(); flo[ax] = d
        bhi = hi.copy(); bhi[ax] = d
        front = split(flo, hi, cand)
        back = split(lo, bhi, cand)
        nodes[idx] = struct.pack('<9i', plane(n, float(d)), front, back,
                                 *(int(x) for x in np.floor(lo)), *(int(x) for x in np.ceil(hi)))
        return idx

    wmin = mn.min(0); wmax = mx.max(0)
    split(wmin - 16, wmax + 16, np.arange(len(solid_boxes)))

    # ---- light grid for models
    size = np.array((64.0, 64.0, 128.0))
    origin = size * np.ceil(wmin / size)
    bounds = (np.floor(wmax / size) - np.ceil(wmin / size)).astype(int) + 1
    gz, gy, gx = np.meshgrid(*(np.arange(bounds[i]) for i in (2, 1, 0)), indexing='ij')
    pts = origin + np.stack((gx.ravel(), gy.ravel(), gz.ravel()), 1) * size
    inside = np.zeros(len(pts), bool)
    for b in solid_boxes:
        if not b.clip:
            inside |= np.all((pts > b.mn - 0.1) & (pts < b.mx + 0.1), axis=1)
    pts2 = pts.copy(); pts2[inside, 2] += 40
    sunny = ~tracer.blocked(pts2, SUN, 4000)
    lat = int(round(math.acos(SUN[2]) * 255 / (2 * math.pi))) & 255
    lng = int(round(math.atan2(SUN[1], SUN[0]) * 255 / (2 * math.pi))) & 255
    amb = tonemap(SKY_COL * 0.95 + BOUNCE * 1.6)
    grid = bytearray()
    for i in range(len(pts)):
        direct = tonemap(SUN_COL * (0.85 if sunny[i] else 0.12))
        grid += bytes((*amb, *direct, lat, lng))

    # ---- entities
    nav, links = build_nav(m, m.spacing)
    for p in m.sites:
        assert min(math.hypot(n[0] - p[0], n[1] - p[1]) for n in nav if n[2] < 8) < 180, (m.name, 'site out of reach', p)
    ents = ['{\n"classname" "worldspawn"\n"message" "%s"\n}\n' % m.name]
    for x, y, z, a in m.spawns:
        ents.append('{\n"classname" "info_player_deathmatch"\n"origin" "%d %d %d"\n"angle" "%d"\n}\n' % (x, y, z, a))
    for side, spawns in m.sides.items():
        for x, y, z, a in spawns:
            ents.append('{\n"classname" "hl_%s"\n"origin" "%d %d %d"\n"angle" "%d"\n}\n' % (side, x, y, z, a))
    for letter, (x, y, z) in zip('ab', m.sites):
        ents.append('{\n"classname" "hl_site_%s"\n"origin" "%d %d %d"\n}\n' % (letter, x, y, z))
    for (x, y, z), l in zip(nav, links):
        ents.append('{\n"classname" "hl_node"\n"origin" "%d %d %d"\n"links" "%s"\n}\n' % (x, y, z + 25, ' '.join(map(str, l))))
    ent = ''.join(ents).encode() + b'\0'

    model = struct.pack('<6f4i', *wmin, *wmax, 0, len(surfs), 0, len(brushes))
    lumps = [ent, b''.join(shaders), b''.join(struct.pack('<4f', *n, d) for n, d in planes), b''.join(nodes),
             b''.join(leafs), struct.pack('<%di' % len(leafsurfaces), *leafsurfaces),
             struct.pack('<%di' % len(leafbrushes), *leafbrushes), model, b''.join(brushes), b''.join(sides),
             b''.join(verts), struct.pack('<%di' % len(indexes), *indexes), b'', b''.join(surfs),
             b''.join(p.tobytes() for p in atlas.pages), bytes(grid), struct.pack('<2i', 1, 4) + b'\xff' * 4]
    head = struct.pack('<4si', b'IBSP', 46)
    offset = 8 + 17 * 8
    table = b''; body = b''
    for l in lumps:
        table += struct.pack('<2i', offset + len(body), len(l))
        body += l + b'\0' * (-len(l) % 4)
    open(outpath, 'wb').write(head + table + body)
    print('%s: %d boxes, %d faces, %d nodes, %d leafs, %d lightmaps, %d nav nodes' %
          (m.name, len(boxes), len(surfs), len(nodes), len(leafs), len(atlas.pages), len(nav)))

# -------------------------------------------------------------------- the maps
def container(m, x, y, along, color, z=0, mirror=True):
    l, w, h = 256, 104, 112
    sx, sy = (l, w) if along == 'x' else (w, l)
    m.box(x - sx / 2, y - sy / 2, z, x + sx / 2, y + sy / 2, z + h, 'container_' + color, mirror)

def crate(m, x, y, s=40, z=0, mirror=True):
    m.box(x - s / 2, y - s / 2, z, x + s / 2, y + s / 2, z + s, 'crate', mirror)

def dress_container(m, b):
    """corner posts, rails and locking bars so containers read as containers"""
    x0, y0, z0 = b.mn; x1, y1, z1 = b.mx
    for px in (x0 - 2, x1 - 5):
        for py in (y0 - 2, y1 - 5):
            m.deco(px, py, z0, px + 7, py + 7, z1 + 2, 'trim')
    for za, zb in ((z0, z0 + 6), (z1 - 5, z1 + 2)):
        m.deco(x0 + 5, y0 - 2, za, x1 - 5, y0, zb, 'trim'); m.deco(x0 + 5, y1, za, x1 - 5, y1 + 2, zb, 'trim')
        m.deco(x0 - 2, y0 + 5, za, x0, y1 - 5, zb, 'trim'); m.deco(x1, y0 + 5, za, x1 + 2, y1 - 5, zb, 'trim')
    along_x = x1 - x0 > y1 - y0
    for k in (0.2, 0.38, 0.62, 0.8):       # door locking bars on both ends
        if along_x:
            y = y0 + (y1 - y0) * k
            for xa in (x0 - 2.5, x1):
                m.deco(xa, y - 1.2, z0 + 6, xa + 2.5, y + 1.2, z1 - 5, 'metal')
                m.deco(xa - 0.5, y - 5, z0 + 38, xa + 3, y + 1.2, z0 + 41, 'metal')
        else:
            x = x0 + (x1 - x0) * k
            for ya in (y0 - 2.5, y1):
                m.deco(x - 1.2, ya, z0 + 6, x + 1.2, ya + 2.5, z1 - 5, 'metal')
                m.deco(x - 5, ya - 0.5, z0 + 38, x + 1.2, ya + 3, z0 + 41, 'metal')

def dress(m):
    hx, hy = m.hx, m.hy
    for b in list(m.boxes):
        t = b.tex.rsplit('/', 1)[-1]
        size = b.mx - b.mn
        if b.detail or b.clip:
            continue
        if t.startswith('container_'):
            dress_container(m, b)
        elif t == 'crate':
            s = size[0]
            for px in (b.mn[0] - 1, b.mx[0] - 3):
                for py in (b.mn[1] - 1, b.mx[1] - 3):
                    m.deco(px, py, b.mn[2], px + 4, py + 4, b.mx[2] + 1, 'trim')
        elif t in ('plaster', 'brick', 'concrete') and size[2] > 60 and min(size[0], size[1]) <= 34 and max(size[0], size[1]) >= 64:
            if abs(b.mn[0]) >= hx or abs(b.mn[1]) >= hy or abs(b.mx[0]) > hx or abs(b.mx[1]) > hy:
                continue
            # coping along the top of free standing walls
            m.deco(b.mn[0] - 3, b.mn[1] - 3, b.mx[2], b.mx[0] + 3, b.mx[1] + 3, b.mx[2] + 5, 'concrete')
        elif t == 'roof' and size[0] > 100:
            x0, y0, _ = b.mn; x1, y1, z = b.mx
            za = b.mn[2]
            for a in ((x0 - 6, y0 - 6, x1 + 6, y0), (x0 - 6, y1, x1 + 6, y1 + 6), (x0 - 6, y0, x0, y1), (x1, y0, x1 + 6, y1)):
                m.deco(a[0], a[1], za, a[2], a[3], z - 0.5, 'trim')
    # perimeter wall: plinth, pilasters and coping
    wall_top = 208
    m.deco(-hx, -hy, 0, hx, -hy + 5, 14, 'concrete'); m.deco(-hx, hy - 5, 0, hx, hy, 14, 'concrete')
    m.deco(-hx, -hy + 5, 0, -hx + 5, hy - 5, 14, 'concrete'); m.deco(hx - 5, -hy + 5, 0, hx, hy - 5, 14, 'concrete')
    m.deco(-hx, -hy, wall_top - 12, hx, -hy + 8, wall_top, 'concrete'); m.deco(-hx, hy - 8, wall_top - 12, hx, hy, wall_top, 'concrete')
    m.deco(-hx, -hy + 8, wall_top - 12, -hx + 8, hy - 8, wall_top, 'concrete'); m.deco(hx - 8, -hy + 8, wall_top - 12, hx, hy - 8, wall_top, 'concrete')
    for x in np.arange(-hx + 160, hx - 100, 320):
        for ya, yb in ((-hy, -hy + 12), (hy - 12, hy)):
            m.deco(x, ya, 14, x + 28, yb, wall_top - 12, 'concrete')
    for y in np.arange(-hy + 160, hy - 100, 320):
        for xa, xb in ((-hx, -hx + 12), (hx - 12, hx)):
            m.deco(xa, y, 14, xb, y + 28, wall_top - 12, 'concrete')

def lines(m, segs):
    """painted ground markings"""
    for x0, y0, x1, y1 in segs:
        m.deco(x0, y0, 0, x1, y1, 0.4, 'paint', True)

def depot():
    m = Map('depot', 1280, 960, 'asphalt')
    m.enclose('plaster')
    # centre: an open sided loading platform with cover
    m.box(-176, -112, 0, 176, 112, 48, 'metal')
    m.stairs(-176, 0, 48, 96, '+x', 'hazard', mirror=True)
    for x, y in ((-168, -104), (152, -104), (-168, 88), (152, 88)):
        m.box(x, y, 48, x + 16, y + 16, 168, 'trim')
    m.box(-184, -120, 168, 184, 120, 184, 'roof')
    crate(m, -64, 56, 40, 48)
    m.box(-8, -112, 48, 8, -24, 92, 'sandbag', True)
    # container lanes (every piece is mirrored through the centre)
    container(m, -520, 360, 'x', 'red')
    container(m, -130, 420, 'x', 'blue')
    container(m, 330, 330, 'y', 'green')
    container(m, -560, -20, 'y', 'blue')
    container(m, -360, -420, 'x', 'yellow')
    container(m, -860, -360, 'x', 'green')
    container(m, 90, -640, 'x', 'red')
    container(m, -560, -660, 'y', 'grey')
    container(m, -560, -660, 'y', 'red', 112)
    container(m, 620, -520, 'x', 'blue')
    container(m, -150, 760, 'x', 'grey')
    # a wall of containers across the front of each spawn: leave by either flank
    for y, color in ((-384, 'red'), (-128, 'yellow'), (128, 'blue'), (384, 'green')):
        container(m, 1000, y, 'y', color)
    # climbable stacks and low cover
    for c in ((-360, 368, 40), (-262, -340, 40), (-304, -356, 24), (480, -640, 48), (-720, 360, 40),
              (-330, 210, 40), (760, 620, 48), (806, 620, 32),
              (300, 700, 40), (-640, 720, 48), (-592, 724, 32)):
        crate(m, c[0], c[1], c[2])
    for b in ((-800, -140, -760, 20), (-310, -70, -270, 90), (-120, 230, 40, 262), (500, 130, 532, 290),
              (-1000, 560, -860, 592), (120, -350, 280, -318)):
        m.box(b[0], b[1], 0, b[2], b[3], 40, 'sandbag', True)
    m.box(-430, 640, 0, -398, 840, 96, 'brick', True)
    # corner catwalk with stairs
    m.box(-1280, 700, 112, -900, 960, 128, 'metal', True)
    m.stairs(-900, 752, 128, 96, '-x', 'metal', mirror=True)
    for px, py in ((-920, 700), (-1280, 700), (-920, 944)):
        m.box(px, py, 0, px + 20, py + 16, 112, 'trim', True)
    m.box(-1184, 700, 128, -900, 708, 164, 'hazard', True)
    lines(m, [(-1200, 196, -240, 204), (-240, -560, 700, -552), (-1000, -520, -992, -200), (420, 520, 428, 900),
              (560, -240, 1180, -232)])
    dress(m)
    for y, a in ((-800, 45), (-560, 20), (-200, 0), (120, 0), (440, 0), (880, -30)):
        m.spawn(-1190, y, a)
    m.spawn(-700, -860, 60); m.spawn(-250, 880, -60)
    m.site(900, 560); m.site(800, -640)
    m.side('attack', -1200, -360, 0); m.side('defend', 1200, -360, 180)
    m.screened = True
    return m

def house(m, x0, y0, x1, y1, tex, doors, h=128, mirror=True):
    """walls with door gaps; doors = {'n': offset, ...}; windows on the other sides"""
    t = 16
    for side in 'nsew':
        horiz = side in 'ns'
        a0, a1 = (x0, x1) if horiz else (y0 + t, y1 - t)
        fixed = {'n': (y1 - t, y1), 's': (y0, y0 + t), 'e': (x1 - t, x1), 'w': (x0, x0 + t)}[side]
        def seg(p, q, z0, z1):
            if q - p < 1:
                return
            if horiz:
                m.box(p, fixed[0], z0, q, fixed[1], z1, tex, mirror)
            else:
                m.box(fixed[0], p, z0, fixed[1], q, z1, tex, mirror)
        mid = (a0 + a1) / 2
        if side in doors:
            d = mid + doors[side]
            seg(a0, d - 40, 0, h); seg(d + 40, a1, 0, h); seg(d - 40, d + 40, 96, h)
        else:
            seg(a0, mid - 56, 0, h); seg(mid + 56, a1, 0, h)
            seg(mid - 56, mid + 56, 0, 40); seg(mid - 56, mid + 56, 80, h)

def outpost():
    m = Map('outpost', 1216, 1216, 'dirt')
    m.enclose('brick')
    # two large houses with walkable roofs
    house(m, -880, 240, -400, 640, 'plaster', {'s': -100, 'e': 0, 'n': 120})
    m.box(-880, 240, 128, -400, 640, 144, 'roof', True)
    m.stairs(-400, 560, 144, 80, '-x', 'concrete', mirror=True)
    for b in ((-880, 240, -400, 252), (-880, 628, -400, 640), (-880, 252, -868, 628)):
        m.box(b[0], b[1], 144, b[2], b[3], 180, 'plaster', True)
    m.box(-412, 252, 144, -400, 512, 180, 'plaster', True)
    crate(m, -700, 500, 40)
    crate(m, -800, 330, 48)
    # two smaller huts
    house(m, 440, 500, 760, 780, 'plaster', {'s': 0, 'w': 40})
    m.box(440, 500, 128, 760, 780, 144, 'roof', True)
    # courtyard: a broken wall ring around a raised well
    m.box(-72, -72, 0, 72, 72, 40, 'concrete')
    m.box(-24, -24, 40, 24, 24, 104, 'brick')
    for b in ((-320, -40, -296, 200), (-240, 280, -40, 304), (80, 200, 104, 360), (-200, -300, -40, -276)):
        m.box(b[0], b[1], 0, b[2], b[3], 72, 'brick', True)
    for b in ((-160, 120, -40, 148), (170, -80, 198, 80)):
        m.box(b[0], b[1], 0, b[2], b[3], 40, 'sandbag', True)
    # perimeter cover
    container(m, -940, -120, 'y', 'green')
    container(m, -160, 880, 'x', 'grey')
    container(m, 300, 960, 'y', 'yellow')
    container(m, -640, 960, 'x', 'red')
    container(m, 880, 180, 'x', 'blue')
    for c in ((-620, 40, 48), (-572, 40, 32), (-300, 560, 40), (260, 560, 48), (820, 640, 40),
              (868, 640, 32), (-1100, 520, 40), (-520, -200, 40), (120, 1090, 40), (960, -40, 48)):
        crate(m, c[0], c[1], c[2])
    for b in ((-800, 100, -660, 130), (600, 300, 632, 420), (-60, 640, 100, 668), (-1020, 800, -900, 830)):
        m.box(b[0], b[1], 0, b[2], b[3], 40, 'sandbag', True)
    dress(m)
    for x, y, a in ((-1120, -600, 20), (-1120, -200, 0), (-1120, 200, 0), (-1120, 800, -20), (-850, 1100, -70),
                    (-250, 1100, -90), (500, 1100, -90), (-640, 440, -90)):
        m.spawn(x, y, a)
    m.site(740, 330); m.site(560, -540)
    m.side('attack', -1150, -360, 0); m.side('defend', 1150, -360, 180)
    return m

def wall(m, x0, x1, y0, y1, tex, openings, top=128):
    """a wall running along x with (from, to, sill, head) openings in it, mirrored"""
    at = x0
    for p, q, z0, z1 in sorted(openings):
        m.box(at, y0, 0, p, y1, top, tex, True)
        if z0 > 0:
            m.box(p, y0, 0, q, y1, z0, tex, True)
        m.box(p, y0, z1, q, y1, top, tex, True)
        at = q
    m.box(at, y0, 0, x1, y1, top, tex, True)

def window(m, x0, x1, y, out, z0, z1, pane=False):
    """a white frame around an opening in the wall face at y; `out` is -1 or 1. Upper floors get glass too."""
    ya, yb = sorted((y, y + out * 3))
    for a in ((x0 - 6, x1 + 6, z1, z1 + 6), (x0 - 6, x1 + 6, z0 - 6, z0), (x0 - 6, x0, z0, z1), (x1, x1 + 6, z0, z1)):
        m.deco(a[0], ya, a[2], a[1], yb, a[3], 'whitewood', True)
    if pane:
        g = sorted((y, y + out * 1.5))
        m.deco(x0, g[0], z0, x1, g[1], z1, 'glass', True)
        m.deco((x0 + x1) / 2 - 2, ya, z0, (x0 + x1) / 2 + 2, yb, z1, 'whitewood', True)

def home(m, cx, tex, door):
    """a two storey house on the north side of the street (and its twin on the south):
    a walk through ground floor, shuttered upper floor and a pitched roof"""
    x0, x1, y0, y1, t = cx - 300, cx + 300, 520, 1000, 16
    front = [(cx + door - 44, cx + door + 44, 0, 104)]
    front += [(cx + k - 52, cx + k + 52, 40, 92) for k in (-190, 190, 0) if abs(k - door) > 130]
    wall(m, x0, x1, y0, y0 + t, tex, front)
    back = cx - door
    wall(m, x0, x1, y1 - t, y1, tex, [(back - 44, back + 44, 0, 104), (cx + (190 if back < cx + 1 else -190) - 52,
                                      cx + (190 if back < cx + 1 else -190) + 52, 40, 92)])
    for xa in (x0, x1 - t):      # side walls with one window
        for b in ((y0 + t, 700, 0, 128), (700, 820, 0, 40), (700, 820, 92, 128), (820, y1 - t, 0, 128)):
            m.box(xa, b[0], b[2], xa + t, b[1], b[3], tex, True)
    m.box(x0, y0, 128, x1, y1, 240, tex, True)                  # upper floor
    m.deco(x0 - 4, y0 - 4, 128, x1 + 4, y0, 140, 'whitewood', True)
    for p, q, z0, z1 in front:
        window(m, p, q, y0, -1, max(z0, 6), z1)
    for k in (-190, 0, 190):
        window(m, cx + k - 46, cx + k + 46, y0, -1, 164, 216, True)
        window(m, cx + k - 46, cx + k + 46, y1, 1, 164, 216, True)
    for i in range(7):                                          # pitched roof and chimney
        m.box(x0 - 20, y0 - 20 + i * 36, 240 + i * 20, x1 + 20, y1 + 20 - i * 36, 260 + i * 20, 'shingle', True)
    m.box(x1 - 110, 800, 260, x1 - 62, 848, 420, 'brick', True)
    # porch roof on two posts, and the path to the pavement
    d = cx + door
    m.box(d - 90, y0 - 80, 116, d + 90, y0, 128, 'shingle', True)
    for px in (d - 88, d + 76):
        m.box(px, y0 - 78, 0, px + 12, y0 - 66, 116, 'whitewood', True)
    m.deco(d - 40, 360, 0, d + 40, y0, 0.3, 'concrete', True)
    # something to hide behind indoors
    m.box(cx - 60, 740, 0, cx + 60, 780, 40, 'crate', True)

def car(m, x, y, color, along='x'):
    """a parked car (length runs along x unless told otherwise)"""
    def part(a0, b0, z0, a1, b1, z1, tex, solid=True):
        if along == 'x':
            (m.box if solid else m.deco)(x + a0, y + b0, z0, x + a1, y + b1, z1, tex, True)
        else:
            (m.box if solid else m.deco)(x + b0, y + a0, z0, x + b1, y + a1, z1, tex, True)
    part(-96, -44, 14, 96, 44, 46, 'car_' + color)
    part(-52, -40, 46, 40, 40, 74, 'glass')
    part(-48, -42, 74, 36, 42, 80, 'car_' + color)
    part(-92, -40, 0, 92, 40, 14, 'trim')
    for a in (-66, 66):
        for b in (-48, 40):
            part(a - 18, b, 0, a + 18, b + 8, 30, 'black', False)

def township():
    """one long suburban street with houses both sides and back yards to flank through.
    Everything mirrors through the centre."""
    m = Map('township', 2600, 1500, 'grass')
    m.luxel, m.spacing = 8.0, 112
    m.enclose('brick')
    # road, kerbs and pavements
    m.deco(-2600, -270, 0, 2600, 270, 0.3, 'asphalt')
    for y0, y1 in ((270, 370), (-370, -270)):
        m.deco(-2600, y0, 0, 2600, y1, 0.5, 'concrete')
    for x in range(-2500, 2500, 220):
        m.deco(x, -5, 0, x + 110, 5, 0.6, 'paint')
    for cx, tex, door in ((-1720, 'siding_yellow', 120), (-860, 'siding_white', -150), (0, 'siding_blue', 0),
                          (860, 'brick', 150), (1720, 'siding_white', -120)):
        home(m, cx, tex, door)
    # low garden fences with a gap for each path
    for a, b in ((-2020, -1670), (-1530, -1080), (-940, -560), (-260, -110), (110, 300), (640, 940), (1080, 1520), (1680, 2020)):
        m.box(a, 376, 0, b, 388, 40, 'whitewood', True)
    # between the houses: fences that leave a way through
    for x, side in ((-1290, 0), (-430, 1), (430, 0), (1290, 1)):
        m.box(x - 130 + side * 110, 760, 0, x + 20 + side * 110, 772, 96, 'crate', True)
    # back yards: sheds, fences and clutter
    for x in (-1700, -300, 700, 1900):
        m.box(x, 1330, 0, x + 180, 1480, 112, 'siding_white', True)
        m.box(x - 10, 1320, 112, x + 190, 1490, 126, 'shingle', True)
    for x in (-2100, -860, 180, 1010, 1620):
        m.box(x, 1150, 0, x + 16, 1500, 72, 'crate', True)
    for c in ((-1130, 1240, 48), (-1082, 1240, 32), (-560, 1380, 48), (460, 1180, 40), (1500, 1300, 48),
              (2150, 1150, 40), (-2350, 900, 48)):
        crate(m, c[0], c[1], c[2])
    # the street: parked cars, a removal lorry and a container across the middle
    for x, y, color in ((-1900, 190, 'red'), (-1150, -40, 'white'), (-560, 200, 'blue'), (700, 190, 'red'),
                        (1300, 60, 'blue'), (2000, 210, 'white')):
        car(m, x, y, color)
    container(m, 0, 60, 'x', 'grey')
    # road blocks across both ends of the street, so the teams cannot shoot spawn to spawn
    for y, color in ((-384, 'grey'), (-128, 'red'), (128, 'grey'), (384, 'blue')):
        container(m, 2240, y, 'y', color)
    for b in ((-1480, 120, -1340, 152), (380, -30, 412, 110), (1650, -180, 1682, -40)):
        m.box(b[0], b[1], 0, b[2], b[3], 40, 'sandbag', True)
    for x, y, a in ((-2500, 1400, -45), (-2500, 800, 0), (-2500, 150, 0), (-1500, 1250, 0), (-700, 1200, -90),
                    (100, 1400, -90), (900, 1300, -90), (2450, 1350, -135), (2500, 700, 180), (-2400, 460, 0),
                    (-1290, 480, -90), (430, 480, -90)):
        m.spawn(x, y, a)
    m.site(1290, 1200); m.site(1290, -1200)
    m.side('attack', -2470, -360, 0); m.side('defend', 2450, -360, 180)
    dress(m)
    m.screened = True
    return m

def wheels(m, x, y):
    """a two axle bogie each side of the track, roughly round"""
    for wx in (x - 22, x + 22):
        for ya, yb in ((y - 62, y - 52), (y + 52, y + 62)):
            m.deco(wx - 15, ya, 4, wx + 15, yb, 22, 'black')
            m.deco(wx - 9, ya, 0, wx + 9, yb, 26, 'black')
            m.deco(wx - 3, ya - 1, 10, wx + 3, yb + 1, 16, 'metal')

def mirrored(fn):
    """run a piece of scenery twice, the second time rotated half a turn"""
    def run(m, x, y, *a):
        fn(m, x, y, *a)
        fn(m, -x, -y, *a)
    return run

def across(m, fn, x, y, *a):
    """build something that runs along x, then turn it a quarter turn so it runs along y at (x, y)"""
    start = len(m.boxes)
    fn(m, y, -x, *a)
    for b in m.boxes[start:]:
        x0, y0, z0 = b.mn; x1, y1, z1 = b.mx
        b.mn = np.array((-y1, x0, z0)); b.mx = np.array((-y0, x1, z1))

@mirrored
def bogies(m, x, y):
    wheels(m, x - 90, y); wheels(m, x + 90, y)
    for ex in (x - 152, x + 140):       # couplers
        m.deco(ex, y - 7, 12, ex + 12, y + 7, 20, 'black')

def boxcar(m, x, y, color):
    """a container on a flat wagon: low enough underneath to block sight, tall enough to hide behind"""
    m.box(x - 140, y - 56, 0, x + 140, y + 56, 24, 'black', True)
    container(m, x, y, 'x', color, 24)
    bogies(m, x, y)

@mirrored
def engine(m, x, y):
    """a diesel locomotive, cab toward +x; about 560 long"""
    # frame and fuel tank
    m.box(x - 280, y - 58, 0, x + 280, y + 58, 34, 'black')
    m.deco(x - 282, y - 60, 30, x + 282, y + 60, 38, 'hazard')
    # long hood, cab and short nose
    m.box(x - 262, y - 42, 34, x + 120, y + 42, 124, 'container_red')
    m.box(x + 120, y - 56, 34, x + 214, y + 56, 152, 'container_red')
    m.box(x + 214, y - 40, 34, x + 268, y + 40, 92, 'container_red')
    m.deco(x + 116, y - 60, 152, x + 220, y + 60, 160, 'black')
    for sy in (y - 57, y + 55):
        for wx in (x + 132, x + 174):
            m.deco(wx, sy, 104, wx + 32, sy + 2, 138, 'glass')
    for wy in (y - 44, y + 8):          # windscreen and headlight
        m.deco(x + 213, wy, 108, x + 216, wy + 36, 140, 'glass')
    m.deco(x + 267, y - 12, 70, x + 271, y + 12, 84, 'whitewood')
    # grilles, exhaust, fans and handrails along the hood
    for gx in range(x - 240, x + 90, 44):
        m.deco(gx, y - 44, 56, gx + 30, y + 44, 106, 'metal')
    for fx in (x - 210, x - 150):
        m.deco(fx, y - 24, 124, fx + 44, y + 24, 132, 'black')
    m.deco(x - 30, y - 14, 124, x + 6, y + 14, 150, 'black')
    for sy in (y - 58, y + 56):
        m.deco(x - 270, sy, 76, x + 116, sy + 3, 80, 'metal')
        for px in range(x - 270, x + 116, 64):
            m.deco(px, sy, 34, px + 3, sy + 3, 78, 'metal')
    wheels(m, x - 190, y); wheels(m, x - 130, y); wheels(m, x + 110, y); wheels(m, x + 170, y)
    # plough
    for i, (a, z) in enumerate(((280, 10), (292, 4))):
        m.deco(x + a, y - 56 + i * 12, 0, x + a + 14, y + 56 - i * 12, z + 16, 'black')
    m.deco(x - 262, y - 44, 124, x + 120, y + 44, 127, 'snow')
    m.deco(x + 116, y - 60, 160, x + 220, y + 60, 164, 'snow')

def snowfall(m):
    """settled snow on everything with a flat top"""
    for b in list(m.boxes):
        t = b.tex.rsplit('/', 1)[-1]
        size = b.mx - b.mn
        if b.clip or b.sky or abs(b.mn[0]) >= m.hx or abs(b.mn[1]) >= m.hy or b.detail:
            continue
        if b.mx[2] < 20 or b.mx[2] > 260 or min(size[0], size[1]) < 14:
            continue
        if t.startswith('container_') and b.mx[2] not in (136, 112):
            continue
        if t.startswith('container_') or t in ('crate', 'sandbag', 'roof', 'brick', 'plaster', 'concrete'):
            m.deco(b.mn[0] + 1, b.mn[1] + 1, b.mx[2] + 0.5, b.mx[0] - 1, b.mx[1] - 1, b.mx[2] + 5, 'snow')

def warehouse(m, x0, y0, x1, y1, tex):
    """an open shed: wide doors front and back, pillars and a roof"""
    for y in (y0, y1 - 16):
        third = (x1 - x0) / 3
        for a, b in ((x0, x0 + third - 80), (x0 + third + 80, x1 - third - 80), (x1 - third + 80, x1)):
            m.box(a, y, 0, b, y + 16, 192, tex, True)
    for x in (x0, x1 - 16):
        mid = (y0 + y1) / 2
        m.box(x, y0 + 16, 0, x + 16, mid - 64, 192, tex, True)
        m.box(x, mid + 64, 0, x + 16, y1 - 16, 192, tex, True)
        m.box(x, mid - 64, 112, x + 16, mid + 64, 192, tex, True)
    m.box(x0, y0, 192, x1, y1, 208, 'roof', True)

def railyard():
    """freight trains standing across the yard, warehouses either side and a footbridge over the middle"""
    m = Map('railyard', 2800, 1600, 'snow')
    m.luxel, m.spacing = 8.0, 144
    m.skytex = SNOWSKY
    m.enclose('concrete')
    for x in (-2200, -1250, -420, 420, 1250, 2200):
        for dx in (-40, 32):
            m.deco(x + dx, -1600, 0, x + dx + 8, 1600, 4, 'metal')
        for y in range(-1560, 1560, 96):
            m.deco(x - 60, y, 0, x + 60, y + 24, 2, 'trim')
    # each pair of calls also places the mirror image on the other side of the yard.
    # a coupled train in front of each spawn: no gaps, go round the ends
    for y, color in ((-420, 'red'), (-140, 'grey'), (140, 'blue'), (420, 'yellow')):
        across(m, boxcar, 2200, y, color)
    for y in (-280, 0, 280):
        m.box(2144, y - 14, 24, 2256, y + 14, 136, 'black', True)       # gangways
    for x, y, color in ((1250, -760, 'green'), (1250, -230, 'yellow'),
                        (420, -620, 'red'), (420, 140, 'grey'), (420, 660, 'blue')):
        across(m, boxcar, x, y, color)
    across(m, engine, 1250, 480)
    warehouse(m, -1750, 940, -750, 1460, 'brick')
    warehouse(m, 250, 1000, 1050, 1500, 'plaster')
    for c in ((-1500, 1100, 64), (-1436, 1100, 40), (-1000, 1300, 64), (500, 1150, 64), (820, 1350, 48),
              (868, 1350, 32), (-2300, 420, 48), (-1150, 420, 40), (150, 420, 48), (1550, 450, 40),
              (2400, 420, 48), (-2500, 900, 48), (1350, 1050, 40), (-300, 1100, 48), (-252, 1100, 32),
              (1800, 830, 40), (-450, 40, 40)):
        crate(m, c[0], c[1], c[2])
    for x, y, along, color in ((-2200, 1200, 'y', 'green'), (-380, 1400, 'x', 'blue'), (1900, 1300, 'x', 'yellow'),
                               (2350, 950, 'y', 'blue')):
        container(m, x, y, along, color)
    for b in ((-2350, -90, -2318, 90), (-1100, -20, -960, 12), (1100, 850, 1132, 990), (1650, 1000, 1682, 1180),
              (-640, 860, -500, 892), (2000, 1100, 2140, 1132)):
        m.box(b[0], b[1], 0, b[2], b[3], 40, 'sandbag', True)
    # footbridge over all four tracks
    m.box(-56, -880, 160, 56, 880, 176, 'metal')
    for y in (-872, -448, -16, 416, 840):
        m.box(-56, y, 0, -40, y + 32, 160, 'trim')
        m.box(40, y, 0, 56, y + 32, 160, 'trim')
    for x in (-56, 48):
        m.box(x, -880, 176, x + 8, 880, 212, 'hazard')
    m.stairs(-56, 824, 176, 96, '+x', 'metal', mirror=True)
    m.box(-56, 872, 176, 56, 880, 212, 'hazard', True)
    dress(m)
    for x, y, a in ((-2700, 1450, -45), (-2700, 900, 0), (-2700, 420, 0), (-1900, 1500, -90), (-500, 1500, -90),
                    (100, 1450, -90), (1450, 1500, -90), (2400, 1500, -90), (2700, 850, 180), (-1250, 1200, -90),
                    (600, 1300, -90), (-900, 430, 0)):
        m.spawn(x, y, a)
    snowfall(m)
    m.site(1500, 840); m.site(1500, -840)
    m.side('attack', -2660, -360, 0); m.side('defend', 2650, -360, 180)
    m.screened = True
    return m

def build(root):
    os.makedirs(os.path.join(root, 'maps'), exist_ok=True)
    for fn in (depot, outpost, township, railyard):
        m = fn()
        compile_map(m, os.path.join(root, 'maps', m.name + '.bsp'))
