"""The print run's room: a small library round the press, made for the lab scene (data/meshes/Hearthquill/Lab):

  Library.nif   stone walls (plaster above a stone dado, a wood rail), bookshelves full of books along the back and
                right walls, window frames in the left wall
  Windows.nif   the window panes: lit by the plugin with the time of day (sky by day, a dim blue at night)
  Lantern.nif   an iron lantern hanging over the bench; its glass is lit by the plugin at night

Lab space is the press's own: z up, Skyrim units, the press at the origin, the cameras on the +y side looking toward -y.
"""
import os, sys
import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from build import dds, noisy, MATS, add_shape, shader, LAB, rng
from nifwrite import Nif

BACK, LEFT, RIGHT, H = -460.0, -500.0, 520.0, 430.0


def box(x0, y0, z0, x1, y1, z1, col=(1, 1, 1), uvk=1 / 128, faces='xXyYzZ'):
    """An axis box: 4 verts a face (own normals), UVs in world units * uvk, a colour per vertex."""
    P, N, U, T = [], [], [], []
    def quad(a, b, c, d, n, uv):
        k = len(P); P.extend([a, b, c, d]); N.extend([n] * 4); U.extend(uv); T.extend([k, k + 1, k + 2, k, k + 2, k + 3])
    x = (x0, x1); y = (y0, y1); z = (z0, z1)
    if 'x' in faces: quad((x0, y1, z0), (x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (-1, 0, 0), [(y1 * uvk, -z0 * uvk), (y0 * uvk, -z0 * uvk), (y0 * uvk, -z1 * uvk), (y1 * uvk, -z1 * uvk)])
    if 'X' in faces: quad((x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1), (1, 0, 0), [(y0 * uvk, -z0 * uvk), (y1 * uvk, -z0 * uvk), (y1 * uvk, -z1 * uvk), (y0 * uvk, -z1 * uvk)])
    if 'y' in faces: quad((x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1), (0, -1, 0), [(x0 * uvk, -z0 * uvk), (x1 * uvk, -z0 * uvk), (x1 * uvk, -z1 * uvk), (x0 * uvk, -z1 * uvk)])
    if 'Y' in faces: quad((x1, y1, z0), (x0, y1, z0), (x0, y1, z1), (x1, y1, z1), (0, 1, 0), [(x1 * uvk, -z0 * uvk), (x0 * uvk, -z0 * uvk), (x0 * uvk, -z1 * uvk), (x1 * uvk, -z1 * uvk)])
    if 'z' in faces: quad((x0, y1, z0), (x1, y1, z0), (x1, y0, z0), (x0, y0, z0), (0, 0, -1), [(x0 * uvk, y1 * uvk), (x1 * uvk, y1 * uvk), (x1 * uvk, y0 * uvk), (x0 * uvk, y0 * uvk)])
    if 'Z' in faces: quad((x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1), (0, 0, 1), [(x0 * uvk, y0 * uvk), (x1 * uvk, y0 * uvk), (x1 * uvk, y1 * uvk), (x0 * uvk, y1 * uvk)])
    c = np.tile([*col, 1.0], (len(P), 1))
    return [np.array(P, float), np.array(U, float), np.array(N, float), c, T]


class Mesh:
    """Boxes gathered by material, each material one or more shapes (under 60k vertices each)."""
    def __init__(s): s.parts = {}
    def add(s, mat, b):
        lst = s.parts.setdefault(mat, [[]])
        if sum(len(x[0]) for x in lst[-1]) + len(b[0]) > 60000: lst.append([])
        lst[-1].append(b)
    def shapes(s):
        out = []
        for mat, groups in s.parts.items():
            for gi, g in enumerate(groups):
                if not g: continue
                P, U, N, C, T, k = [], [], [], [], [], 0
                for b in g:
                    P.append(b[0]); U.append(b[1]); N.append(b[2]); C.append(b[3]); T.extend(np.array(b[4]) + k); k += len(b[0])
                out.append((f'{mat}{gi}', np.concatenate(P), np.concatenate(U), np.concatenate(N), np.concatenate(C), list(map(int, T)), mat))
        return out


def write(name, shapes):
    nif = Nif(); cache = {}; root = nif.add('BSFadeNode'); bsx = nif.bsx(0); kids = []
    for nm, P, U, N, C, T, mat in shapes:
        add_shape(nif, kids, nm, P, U, N, C, T, shader(nif, mat, cache))
    nif.node(root, name, kids, extra=[bsx])
    open(os.path.join(LAB, name + '.nif'), 'wb').write(nif.bytes())
    print(name, sum(len(s[1]) for s in shapes), 'verts')


def textures():
    # plaster: warm off-white, soft mottling
    a = np.asarray(noisy((206, 192, 166), 256, 7)).astype(float)
    blur = Image.fromarray(np.asarray(noisy((0, 0, 0), 64, 18)).astype('u1')).resize((256, 256), Image.BICUBIC)
    a += (np.asarray(blur, float) - 18)[..., :1] * .6
    dds(Image.fromarray(np.clip(a, 0, 255).astype('u1')), 'hqplaster', 'dxt1')
    # book spines: leather with gilt bands near the top and bottom and a title block; tinted per book by vertex colour
    im = Image.fromarray(np.asarray(noisy((200, 196, 188), 128, 9)))
    d = ImageDraw.Draw(im)
    for y in (10, 16, 110, 116): d.rectangle([0, y, 127, y + 2], fill=(236, 206, 120))
    d.rectangle([0, 40, 127, 58], fill=(70, 60, 50)); d.rectangle([0, 42, 127, 56], fill=(120, 100, 70))
    dds(im, 'hqspine', 'dxt1')
    # window: a pale square-paned glass
    g = Image.new('RGB', (128, 128), (255, 255, 255)); d = ImageDraw.Draw(g)
    for k in range(0, 129, 32): d.rectangle([k - 2, 0, k + 1, 127], fill=(40, 40, 40)); d.rectangle([0, k - 2, 127, k + 1], fill=(40, 40, 40))
    dds(g, 'hqwindow', 'dxt1')


MATS.update({
    'plaster': ('hqplaster', 'hq_flat_n', 8, .01), 'spine': ('hqspine', 'hq_flat_n', 12, .04),
    'window': ('hqwindow', 'hq_flat_n', 8, 0.0),
    'shelf': ('textures\\architecture\\farmhouse\\woodwall01', 'textures\\architecture\\farmhouse\\woodwall01_n', 16, .04),      # the game's own
    'wallstone': ('textures\\architecture\\farmhouse\\StoneWall01', 'textures\\architecture\\farmhouse\\StoneWall01_n', 10, .03), 'lanterniron': ('pressiron', 'hq_flat_n', 30, .2),
})

BOOK_COLS = [(.46, .12, .09), (.18, .26, .15), (.14, .17, .30), (.36, .24, .13), (.12, .1, .08), (.42, .33, .18), (.30, .1, .16),
             (.22, .2, .16), (.5, .38, .24), (.16, .22, .22)]


def bookshelf(m, x0, y0, along, width, depth=38.0, height=330.0):
    """A shelf unit against a wall. along: 'x' (back wall, faces +y) or 'y' (right wall, faces -x)."""
    def B(a0, d0, z0, a1, d1, z1, mat, col=(1, 1, 1), uvk=1 / 128):
        # a (along the wall), d (out from the wall), z
        if along == 'x': m.add(mat, box(x0 + a0, y0 + d0, z0, x0 + a1, y0 + d1, z1, col, uvk))
        else: m.add(mat, box(x0 - d1, y0 + a0, z0, x0 - d0, y0 + a1, z1, col, uvk))
    wood = (.85, .72, .6)
    B(0, 0, 0, 6, depth, height, 'shelf', wood); B(width - 6, 0, 0, width, depth, height, 'shelf', wood)   # sides
    B(0, 0, 0, width, 4, height, 'shelf', (.55, .45, .38))                                               # back
    B(-3, 0, height, width + 3, depth + 4, height + 8, 'shelf', wood)                                    # top
    B(0, 0, 0, width, depth, 14, 'shelf', (.7, .58, .48))                                                # plinth
    levels = [14, 84, 150, 214, 276]
    for z in levels[1:] + [height]:
        B(6, 0, z - 3, width - 6, depth, z, 'shelf', wood)
    for i, z in enumerate(levels):
        top = (levels[i + 1] if i + 1 < len(levels) else height) - 3
        a = 7.0
        while a < width - 8:
            if rng.random() < .07: a += rng.uniform(6, 16); continue                     # a gap
            w = rng.uniform(3.2, 6.5); h = min(top - z - 2, rng.uniform(.62, .92) * (top - z)); dd = rng.uniform(22, depth - 4)
            if a + w > width - 7: break
            col = BOOK_COLS[rng.integers(len(BOOK_COLS))]; col = tuple(min(1, c * rng.uniform(.85, 1.2) * 1.6) for c in col)
            lean = rng.random() < .05 and a > 20
            B(a, depth - dd - 1, z, a + w, depth - 1, z + h, 'spine', col, uvk=1 / 64)
            a += w + rng.uniform(0, .6)


def library():
    m = Mesh()
    F = 2.0
    # back wall (y = BACK), right wall (x = RIGHT), left wall (x = LEFT) with three windows
    def wall(x0, y0, x1, y1, z0, z1, faces):
        m.add('wallstone', box(x0, y0, z0, x1, y1, min(z1, 110), (.8, .78, .74), 1 / 96, faces)) if z0 < 110 else None
        if z1 > 110: m.add('plaster', box(x0, y0, max(z0, 110), x1, y1, z1, (1, 1, 1), 1 / 256, faces))
    wall(LEFT - 30, BACK - 30, RIGHT + 30, BACK, 0, H, 'Y')
    wall(RIGHT, BACK, RIGHT + 30, 560, 0, H, 'x')
    wins = [(-330, -190), (-60, 80), (210, 350)]   # y ranges of the left wall's windows, sills at 130, heads at 330
    ys = [BACK] + [v for w in wins for v in w] + [560]
    for k in range(0, len(ys), 2):
        wall(LEFT - 30, ys[k], LEFT, ys[k + 1], 0, H, 'X')
    for w0, w1 in wins:
        wall(LEFT - 30, w0, LEFT, w1, 0, 130, 'X'); wall(LEFT - 30, w0, LEFT, w1, 330, H, 'X')
        # reveals, sill, frame and a mullion
        m.add('plaster', box(LEFT - 30, w0, 130, LEFT, w0 + 1, 330, (.92, .9, .86), 1 / 256, 'Y'))
        m.add('plaster', box(LEFT - 30, w1 - 1, 130, LEFT, w1, 330, (.92, .9, .86), 1 / 256, 'y'))
        m.add('plaster', box(LEFT - 30, w0, 329, LEFT, w1, 330, (.92, .9, .86), 1 / 256, 'z'))
        m.add('shelf', box(LEFT - 30, w0 - 4, 124, LEFT + 10, w1 + 4, 132, (.8, .66, .54)))
        for (a, b) in ((w0, w0 + 6), (w1 - 6, w1), ((w0 + w1) / 2 - 3, (w0 + w1) / 2 + 3)):
            m.add('shelf', box(LEFT - 20, a, 130, LEFT - 12, b, 330, (.7, .58, .48)))
        m.add('shelf', box(LEFT - 20, w0, 228, LEFT - 12, w1, 234, (.7, .58, .48)))
    # a dark wood rail round the walls at the dado, and a skirting
    for z0, z1, d in ((106, 116, 5), (0, 14, 3)):
        m.add('shelf', box(LEFT, BACK, z0, RIGHT, BACK + d, z1, (.6, .48, .4)))
        m.add('shelf', box(RIGHT - d, BACK, z0, RIGHT, 560, z1, (.6, .48, .4)))
    # ceiling beams (seen from below when the camera looks up at the press)
    for x in np.arange(LEFT + 60, RIGHT, 170):
        m.add('shelf', box(x - 12, BACK, H - 26, x + 12, 560, H, (.5, .4, .32)))
    m.add('plaster', box(LEFT - 30, BACK - 30, H, RIGHT + 30, 560, H + 10, (.7, .68, .64), 1 / 256, 'z'))
    # bookshelves: along the back wall, and down the right wall
    x = LEFT + 30
    while x + 120 <= RIGHT - 50:
        bookshelf(m, x, BACK, 'x', 120); x += 126
    y = BACK + 60
    while y + 120 <= 420:
        bookshelf(m, RIGHT, y, 'y', 120); y += 126
    write('Library', m.shapes())
    # the panes: one shape, lit by the plugin
    w = Mesh()
    for w0, w1 in wins: w.add('window', box(LEFT - 16, w0, 130, LEFT - 15, w1, 330, (1, 1, 1), 1 / 50, 'X'))
    write('Windows', w.shapes())
    # the lantern over the bench: iron frame and chain; its glass a separate NIF (lit by the plugin at night)
    lx, ly, lz = -90.0, 60.0, 250.0
    lm = Mesh()
    for (a, b) in ((-9, -7), (7, 9)):
        for (c, d) in ((-9, -7), (7, 9)):
            lm.add('lanterniron', box(lx + a, ly + c, lz - 14, lx + b, ly + d, lz + 14, (.5, .5, .5)))
    lm.add('lanterniron', box(lx - 10, ly - 10, lz - 16, lx + 10, ly + 10, lz - 13, (.5, .5, .5)))
    lm.add('lanterniron', box(lx - 10, ly - 10, lz + 13, lx + 10, ly + 10, lz + 17, (.5, .5, .5)))
    lm.add('lanterniron', box(lx - 4, ly - 4, lz + 17, lx + 4, ly + 4, lz + 22, (.5, .5, .5)))
    lm.add('lanterniron', box(lx - .8, ly - .8, lz + 22, lx + .8, ly + .8, H, (.35, .35, .35)))
    write('Lantern', lm.shapes())
    g = Mesh(); g.add('window', box(lx - 7, ly - 7, lz - 13, lx + 7, ly + 7, lz + 13, (1, .85, .6), 1 / 20))
    write('LanternGlass', g.shapes())


if __name__ == '__main__':
    textures(); library()
