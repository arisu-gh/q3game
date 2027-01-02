"""Menu and HUD art: font atlases, rank and prestige icons, weapon pictures, menu backdrop."""
import math, os, struct
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageEnhance, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = ''

def out(p):
    full = os.path.join(OUT, p)
    os.makedirs(os.path.dirname(full), exist_ok=True)
    return full

# ---------------------------------------------------------------- fonts
# 16 x 6 cells of 64 px, characters 32..127, glyphs 48 px tall on a shared baseline
def atlas(name, font):
    img = Image.new('L', (1024, 512), 0)
    d = ImageDraw.Draw(img)
    widths = []
    for c in range(32, 128):
        ch = chr(c) if c < 127 else ' '
        x, y = (c - 32) % 16 * 64, (c - 32) // 16 * 64
        d.text((x + 8, y + 49), ch, font=font, fill=255, anchor='ls')
        widths.append(min(56, int(round(font.getlength(ch)))))
    rgba = np.full((512, 1024, 4), 255, np.uint8)
    rgba[..., 3] = np.array(img)
    Image.fromarray(rgba, 'RGBA').save(out('gfx/font/%s.tga' % name))
    return widths

def fonts(header):
    body = ImageFont.truetype(os.path.join(HERE, 'fonts', 'Roboto.ttf'), 46)
    body.set_variation_by_axes([600, 75])  # weight, width
    head = ImageFont.truetype(os.path.join(HERE, 'fonts', 'Anton-Regular.ttf'), 44)
    text = '// written by tools/ui_art.py: glyph advances for characters 32..127, at 48 px\n'
    for name, font in (('body', body), ('head', head)):
        w = atlas(name, font)
        text += 'static const unsigned char font_%s_w[96] = {\n' % name
        for i in range(0, 96, 16):
            text += '\t' + ', '.join(map(str, w[i:i + 16])) + ',\n'
        text += '};\n'
    open(header, 'w').write(text)

# ---------------------------------------------------------------- gradient and backdrop
def misc():
    a = np.full((8, 256, 4), 255, np.uint8)
    a[..., 3] = (255 * np.clip(1 - np.linspace(0, 1, 256), 0, 1) ** 1.2).astype(np.uint8)
    Image.fromarray(a, 'RGBA').save(out('gfx/menu/grad.tga'))

    im = Image.open(os.path.join(HERE, 'menu_bg.jpg')).convert('RGB').resize((1024, 512), Image.LANCZOS)
    rgb = np.array(im, float)
    lum = rgb @ np.array((0.3, 0.59, 0.11))
    sep = np.stack((lum * 1.12, lum * 1.0, lum * 0.78), -1)
    rgb = (rgb * 0.4 + sep * 0.6) * 0.66
    rgb = (rgb - 60) * 1.08 + 60
    rgb += (np.random.default_rng(3).random((512, 1024)) - 0.5)[..., None] * 9
    Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8)).save(out('gfx/menu/bg.jpg'), quality=90)

# ---------------------------------------------------------------- icons, drawn on a 256 canvas
GOLD, SILVER, BRONZE = (232, 190, 74), (214, 218, 222), (196, 128, 70)
RED, GREEN, BLUE, BLACK = (200, 62, 48), (104, 150, 76), (78, 128, 190), (34, 34, 32)

def star(d, cx, cy, r, col, points=5, inner=0.42, rot=-90):
    p = []
    for i in range(points * 2):
        a = math.radians(rot + i * 180 / points)
        k = r if i % 2 == 0 else r * inner
        p.append((cx + math.cos(a) * k, cy + math.sin(a) * k))
    d.polygon(p, fill=col)

def chevron(d, y, col):
    d.polygon([(48, y + 44), (128, y), (208, y + 44), (208, y + 72), (128, y + 28), (48, y + 72)], fill=col)

def rocker(d, y, col):
    d.arc((48, y - 56, 208, y + 26), 25, 155, fill=col, width=20)

def finish(im, path):
    # dark rim so the icon reads over sky or wall
    alpha = im.split()[3]
    rim = alpha.filter(ImageFilter.MaxFilter(11))
    base = Image.new('RGBA', im.size, (10, 10, 8, 0))
    base.putalpha(rim)
    base.alpha_composite(im)
    base.resize((64, 64), Image.LANCZOS).save(out(path))

def rank_icon(tier, sub):
    im = Image.new('RGBA', (256, 256), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    g, s = GOLD, SILVER
    if tier < 10:
        chevrons, rockers, extra = [(1, 0, 0), (1, 1, 0), (0, 0, 1), (2, 0, 0), (3, 0, 0),
                                    (3, 1, 0), (3, 2, 0), (3, 3, 0), (3, 3, 2), (3, 3, 3)][tier]
        if extra == 1:
            d.polygon([(64, 50), (192, 50), (192, 130), (128, 190), (64, 130)], fill=g)
            star(d, 128, 104, 44, BLACK)
        top = 16 if rockers else 40 + (3 - chevrons) * 16
        for i in range(chevrons):
            chevron(d, top + i * 34, g)
        for i in range(rockers):
            rocker(d, top + chevrons * 34 + 36 + i * 26, g)
        if extra == 2:
            d.polygon([(128, 92), (152, 118), (128, 144), (104, 118)], fill=s)
        if extra == 3:
            star(d, 128, 120, 30, s)
    elif tier < 13:
        col = g if tier == 10 else s
        for x in ([128] if tier < 12 else [86, 170]):
            d.rounded_rectangle((x - 26, 32, x + 26, 192), 8, fill=col)
    elif tier < 15:
        col = g if tier == 13 else s
        for dx, dy, r in ((0, -44, 46), (-44, 6, 40), (44, 6, 40), (0, 24, 44)):
            star(d, 128 + dx, 108 + dy, r, col, 8, 0.72)
        d.rectangle((120, 140, 136, 200), fill=col)
    elif tier == 15:
        d.polygon([(16, 70), (104, 96), (128, 60), (152, 96), (240, 70), (206, 138), (156, 134),
                   (168, 188), (128, 166), (88, 188), (100, 134), (50, 138)], fill=s)
    else:
        n = {16: [(128, 112, 90)], 17: [(72, 112, 60), (184, 112, 60)],
             18: [(72, 68, 52), (184, 68, 52), (72, 160, 52), (184, 160, 52)]}[tier]
        for x, y, r in n:
            star(d, x, y, r, s if tier < 18 else g)
    pips = sub + 1 if tier < 18 else 0
    for i in range(pips):
        x = 128 + (i - (pips - 1) / 2) * 34
        d.ellipse((x - 12, 220, x + 12, 244), fill=SILVER)
    return im

def prestige_icon(n):
    im = Image.new('RGBA', (256, 256), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    def cross(col):
        for r in range(4):
            a = math.radians(r * 90)
            pts = [(0, 0), (118, -54), (96, 0), (118, 54)]
            d.polygon([(128 + x * math.cos(a) - y * math.sin(a), 128 + x * math.sin(a) + y * math.cos(a))
                       for x, y in pts], fill=col)
    def shield(col, inner):
        d.polygon([(30, 24), (226, 24), (226, 134), (128, 240), (30, 134)], fill=col)
        d.polygon([(52, 46), (204, 46), (204, 126), (128, 208), (52, 126)], fill=inner)
    def ring(col, r=112, w=22):
        d.ellipse((128 - r, 128 - r, 128 + r, 128 + r), outline=col, width=w)
    def crossed(col, knife):
        for sx in (1, -1):
            a, b = (128 - sx * 104, 232), (128 + sx * 104, 24)
            d.line([a, b], fill=col, width=20 if knife else 28)
            ux, uy = (b[0] - a[0]) / 233, (b[1] - a[1]) / 233
            if knife:
                p = (a[0] + ux * 62, a[1] + uy * 62)
                d.line([(p[0] - uy * 34, p[1] + ux * 34), (p[0] + uy * 34, p[1] - ux * 34)], fill=GOLD, width=16)
            else:
                p = (a[0] + ux * 100, a[1] + uy * 100)
                d.line([p, (p[0] - sx * uy * 46, p[1] + sx * ux * 46)], fill=col, width=22)
    if n == 1:
        cross(BRONZE); d.ellipse((92, 92, 164, 164), fill=BLACK); star(d, 128, 128, 32, BRONZE)
    elif n == 2:
        shield(SILVER, BLUE); star(d, 128, 112, 62, SILVER)
    elif n == 3:
        ring(GOLD); star(d, 128, 132, 96, GOLD)
    elif n == 4:
        crossed(SILVER, False); star(d, 128, 74, 48, RED)
    elif n == 5:
        d.polygon([(128, 8), (240, 128), (128, 248), (16, 128)], fill=GOLD)
        d.polygon([(128, 44), (204, 128), (128, 212), (52, 128)], fill=RED)
        star(d, 128, 128, 46, GOLD, 4, 0.3)
    elif n == 6:
        for sx in (1, -1):
            for i in range(3):
                y = 74 + i * 34
                d.polygon([(128, y + 24), (128 + sx * (124 - i * 18), y - 26), (128 + sx * (108 - i * 18), y + 16),
                           (128, y + 56)], fill=SILVER)
        star(d, 128, 118, 66, GOLD)
    elif n == 7:
        for sx in (1, -1):
            for i in range(8):
                a = math.radians(90 + sx * (18 + i * 19))
                x, y = 128 + math.cos(a) * 100, 128 + math.sin(a) * 100
                star(d, x, y, 30, GREEN, 4, 0.45, math.degrees(a) + sx * 50)
        star(d, 128, 124, 66, GOLD)
    elif n == 8:
        d.ellipse((22, 22, 234, 234), fill=RED); crossed(SILVER, True)
    elif n == 9:
        d.polygon([(28, 190), (20, 56), (78, 112), (128, 24), (178, 112), (236, 56), (228, 190)], fill=GOLD)
        d.rectangle((28, 204, 228, 232), fill=GOLD)
        for x, c in ((74, RED), (128, BLUE), (182, RED)):
            d.ellipse((x - 17, 144, x + 17, 178), fill=c)
    else:
        star(d, 128, 128, 126, GOLD, 8, 0.5); d.ellipse((60, 60, 196, 196), fill=BLACK)
        ring(SILVER, 62, 10); star(d, 128, 132, 52, RED)
    return im

def icons():
    for rank in range(55):
        finish(rank_icon(rank // 3, rank % 3), 'gfx/rank/r%02d.tga' % rank)
    for n in range(1, 11):
        finish(prestige_icon(n), 'gfx/rank/p%02d.tga' % n)

# ---------------------------------------------------------------- weapon pictures from the models
def md3_tris(model):
    b = open(os.path.join(OUT, 'models', model + '.md3'), 'rb').read()
    count, o = struct.unpack_from('<i', b, 84)[0], struct.unpack_from('<i', b, 100)[0]
    tris = []
    for _ in range(count):
        nf, nsh, nv, nt, ot, osh, ost, ov, oe = struct.unpack_from('<9i', b, o + 72)
        t = np.frombuffer(b, '<i4', nt * 3, o + ot).reshape(-1, 3)
        v = np.frombuffer(b, '<i2', nv * 4, o + ov).reshape(-1, 4)[:, :3] / 64.0
        shader = b[o + osh:o + osh + 64].split(b'\0')[0].decode()
        tris += [(v[i], shader) for i in t]
        o += oe
    return tris

def weapon_picture(name, key=None, suffix='', W=512, H=256):
    tris = md3_tris('w_' + name)
    for extra in ([key] if key else []) + ([] if key in ('dot', 'acog') else ['irons']):
        if os.path.exists(os.path.join(OUT, 'models', 'a_%s_%s.md3' % (name, extra))):
            tris += md3_tris('a_%s_%s' % (name, extra))
    pts = np.concatenate([t for t, _ in tris])
    lo, hi = pts.min(0), pts.max(0)
    # one scale for every gun keeps a pistol smaller than a rifle
    k = min((W - 24) / max(hi[0] - lo[0], 1), (H - 24) / max(hi[2] - lo[2], 1), 13.5)
    S = 3
    im = Image.new('RGBA', (W * S, H * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    light = np.array((0.3, -0.7, 0.65)); light /= np.linalg.norm(light)
    for t, shader in sorted(tris, key=lambda a: -a[0][:, 1].mean()):
        nrm = np.cross(t[1] - t[0], t[2] - t[0])
        length = np.linalg.norm(nrm)
        if length < 1e-6:
            continue
        lum = 0.3 + 0.7 * abs(np.dot(nrm / length, light))
        base = (176, 140, 100) if ('wood' in shader or 'tan' in shader) else (172, 174, 166)
        if 'black' in shader or 'polymer' in shader:
            base = tuple(int(c * 0.7) for c in base)
        d.polygon([((W / 2 + (v[0] - (lo[0] + hi[0]) / 2) * k) * S, (H / 2 - (v[2] - (lo[2] + hi[2]) / 2) * k) * S)
                   for v in t], fill=tuple(int(c * lum) for c in base) + (255,))
    im.resize((W, H), Image.LANCZOS).save(out('gfx/menu/w_%s%s.tga' % (name, suffix)))

def build(root, font_header):
    global OUT
    OUT = root
    fonts(font_header)
    misc()
    icons()
    for w in ('knife', 'ar', 'smg', 'shotgun', 'sniper', 'lmg', 'pistol', 'magnum',
              'ak', 'fal', 'uzi', 'p90', 'aa12', 'dragunov', 'barrett', 'rpd', 'glock', 'deagle', 'rpg'):
        weapon_picture(w)
        # in ATT_ order, so the menu can ask for w_<gun>_<n>
        for i, key in enumerate((None, 'dot', 'sil', 'grip', 'ext', 'acog', 'gl')):
            if key and os.path.exists(os.path.join(OUT, 'models', 'a_%s_%s.md3' % (w, key))):
                weapon_picture(w, key, '_%d' % i)
