"""Build Hearthquill NIFs + DDS textures from the preview's own data, so the game matches the preview.
  press:  site/assets/press.json (Blender export: parts, pivots, tile UV, baked-AO UV2)
  tools:  nifbuild/tools.json (dumped from the running preview by dump_tools.py)
Output: out/meshes/Hearthquill/*.nif, out/textures/Hearthquill/*.dds"""
import json, os, subprocess, sys
import numpy as np
from PIL import Image, ImageDraw
sys.path.insert(0, os.path.dirname(__file__))
from nifwrite import Nif, tangents

HERE = os.path.dirname(os.path.abspath(__file__))
ASSETS = os.path.join(HERE, '..', 'preview', 'assets')
OUT = os.path.join(HERE, '..', 'data')
MESH = os.path.join(OUT, 'meshes', 'Hearthquill'); TEXD = os.path.join(OUT, 'textures', 'Hearthquill')
os.makedirs(MESH, exist_ok=True); os.makedirs(TEXD, exist_ok=True)
TP = 'textures\\Hearthquill\\'
rng = np.random.default_rng(7)

# ---------------------------------------------------------------- textures
def dds(img, name, fmt):
    png = os.path.join(OUT, '_tmp.png'); img.save(png)
    subprocess.run(['convert', png, '-define', f'dds:compression={fmt}', '-define', 'dds:mipmaps=99',
                    os.path.join(TEXD, name + '.dds')], check=True)
    os.remove(png)

def asset(n): return Image.open(os.path.join(ASSETS, n)).convert('RGB')

def noisy(color, size=256, amt=10, streak=False):
    a = np.ones((size, size, 3)) * np.array(color, float)
    n = rng.normal(0, amt, (size, size, 1))
    if streak: n = n + rng.normal(0, amt, (1, size, 1))
    return Image.fromarray(np.clip(a + n, 0, 255).astype('u1'))

def flat_n(size=64):
    return Image.new('RGBA', (size, size), (128, 128, 255, 255))

def with_alpha(img, a): img = img.convert('RGBA'); img.putalpha(a); return img

def make_textures():
    dds(asset('presswood.jpg'), 'presswood', 'dxt1')
    dds(with_alpha(asset('presswood_n.jpg'), 255), 'presswood_n', 'dxt5')
    dds(asset('pressiron.jpg'), 'pressiron', 'dxt1')
    dds(asset('pressstone.jpg'), 'pressstone', 'dxt1')
    dds(flat_n(), 'hq_flat_n', 'dxt5')
    dds(noisy((0xb9, 0xa8, 0x88), amt=8), 'presscloth', 'dxt1')            # platen blanket (preview: 0xb9a888)
    dds(noisy((0xcf, 0xd3, 0xda), 64, 5), 'hqsteel', 'dxt1')               # awl spike, needle
    dds(noisy((0xd8, 0xc9, 0xa0), 128, 14, True), 'hqbristle', 'dxt1')     # paste-brush bristles
    dds(Image.open(os.path.join(HERE, 'drum.png')).convert('RGB'), 'hqinkdrum', 'dxt1')
    # type forme (the clean forme drawn in P3.reset)
    im = Image.new('RGB', (512, 352), '#57524b'); d = ImageDraw.Draw(im)
    for r in range(11):
        for c in range(22):
            if r % 4 == 3 and c < 8: continue
            x, y = c * 23.27 + 3, r * 32 + 7; d.rectangle([x, y, x + 16, y + 17], fill='#b0a89c')
    dds(im.resize((512, 512)), 'hqforme', 'dxt1')
    # sheet: blank parchment, and printed (printSheet at q = .8, a Good pull)
    paper = Image.open(os.path.join(ASSETS, 'tgparchmentpaper.png')).convert('RGB')
    def sheet(q):
        im = Image.new('RGB', (512, 356), '#efe2c4'); im.paste(paper.resize((592, 416)), (-40, -30))
        if q is not None:
            ov = Image.new('RGBA', im.size, (0, 0, 0, 0)); d = ImageDraw.Draw(ov); a = int(255 * (.25 + .6 * q))
            for r in range(11):
                n = 12 if r == 0 else (13 + (r * 7) % 6 if r % 4 == 3 else 22)
                for c in range(n): d.rectangle([40 + c * 19.6, 40 + r * 25, 40 + c * 19.6 + 14, 40 + r * 25 + 11], fill=(25, 16, 10, a))
            im = Image.alpha_composite(im.convert('RGBA'), ov).convert('RGB')
        return im.resize((512, 512))
    dds(sheet(None), 'hqsheet', 'dxt1'); dds(sheet(.8), 'hqsheet_printed', 'dxt1')

# material -> (diffuse, normal, glossiness, specular strength)
MATS = {
    'wood':    ('presswood', 'presswood_n', 20, .06),
    'iron':    ('pressiron', 'hq_flat_n', 40, .3),
    'stone':   ('textures\\clutter\\blacksmith\\BlacksmithWorkbenchTop01', 'textures\\clutter\\blacksmith\\BlacksmithWorkbenchTop01_n', 20, .1),   # the game's own slab
    'cloth':   ('presscloth', 'hq_flat_n', 8, .02),
    'steel':   ('hqsteel', 'hq_flat_n', 90, .7),
    'bristle': ('hqbristle', 'hq_flat_n', 8, .02),
    'drum':    ('hqinkdrum', 'hq_flat_n', 90, .45),
    'forme':   ('hqforme', 'hq_flat_n', 12, .03),   # (lead type, dull: shiny it washed out)
    'sheet':   ('hqsheet', 'hq_flat_n', 8, .01),
    'printed': ('hqsheet_printed', 'hq_flat_n', 8, .01),
    'ruins':   ('textures\\clutter\\ruins\\RuinsTools', 'textures\\clutter\\ruins\\RuinsTools_n', 30, .3),   # the game's (the shears)
}

def texpath(t):
    """Ours under textures\\Hearthquill, or the game's own when given with its folder (textures\\...)."""
    return (t if t.lower().startswith('textures\\') else TP + t) + '.dds'

def shader(nif, mat, cache):
    if mat not in cache:
        d, n, g, s = MATS[mat]; cache[mat] = nif.shader([texpath(d), texpath(n)], gloss=g, spec=s)
    return cache[mat]

# ---------------------------------------------------------------- AO -> vertex colour
_img = {}
def sample(name, uv):
    if name not in _img: _img[name] = np.asarray(Image.open(os.path.join(ASSETS, name)).convert('L'), float) / 255
    im = _img[name]; H, W = im.shape
    x = (uv[:, 0] % 1) * W - .5; y = (uv[:, 1] % 1) * H - .5
    x0 = np.floor(x).astype(int); y0 = np.floor(y).astype(int); fx = x - x0; fy = y - y0
    g = lambda yy, xx: im[yy % H, xx % W]
    return (g(y0, x0) * (1 - fx) * (1 - fy) + g(y0, x0 + 1) * fx * (1 - fy) + g(y0 + 1, x0) * (1 - fx) * fy + g(y0 + 1, x0 + 1) * fx * fy)

def bake_colour(part, mat):
    n = len(part['p']) // 3
    if not part['uv2']: return np.ones((n, 4))
    uv2 = np.array(part['uv2']).reshape(-1, 2)
    ao = sample(f"press_ao_{part['ao']}.jpg", uv2); ed = sample(f"press_edge_{part['ao']}.jpg", uv2)
    w = 1.1 if mat == 'wood' else .6
    c = np.clip(ao * (.85 + .3 * ed * w), 0, 1)
    return np.c_[c, c, c, np.ones(n)]

def add_shape(nif, parent_children, name, pos, uv, nrm, col, tris, sh, flags=0x0008000E):
    T, B = tangents(pos, uv, nrm, tris)
    parent_children.append(nif.trishape(name, pos, uv, nrm, T, B, col, tris, sh, flags))

def plane(w, h, z):
    pos = np.array([[-w / 2, h / 2, z], [w / 2, h / 2, z], [w / 2, -h / 2, z], [-w / 2, -h / 2, z]])
    uv = np.array([[0, 0], [1, 0], [1, 1], [0, 1]], float)
    return pos, uv, np.tile([0, 0, 1.], (4, 1)), np.ones((4, 4)), [0, 2, 1, 0, 3, 2]

def read_bstrishape(path):
    """The first BSTriShape of a game mesh (SSE, full-precision positions): positions, UVs, normals, colours, triangles."""
    import struct
    b = open(path, 'rb').read(); p = b.index(b'\n') + 1 + 5
    nb, = struct.unpack_from('<I', b, p + 4); p += 12
    for _ in range(3): p += 1 + b[p]
    nt, = struct.unpack_from('<H', b, p); p += 2; types = []
    for _ in range(nt):
        n, = struct.unpack_from('<I', b, p); p += 4; types.append(b[p:p + n].decode()); p += n
    bt = struct.unpack_from(f'<{nb}H', b, p); p += 2 * nb
    sz = struct.unpack_from(f'<{nb}I', b, p); p += 4 * nb
    ns, _ = struct.unpack_from('<II', b, p); p += 8
    for _ in range(ns):
        n, = struct.unpack_from('<I', b, p); p += 4 + n
    ng, = struct.unpack_from('<I', b, p); p += 4 + 4 * ng
    for i in range(nb):
        if types[bt[i]] == 'BSTriShape': break
        p += sz[i]
    _, ne = struct.unpack_from('<iI', b, p); p += 8 + 4 * ne + 4 + 4 + 12 + 36 + 4 + 4 + 16 + 12
    desc, = struct.unpack_from('<Q', b, p); p += 8
    ntri, nv, _ = struct.unpack_from('<HHI', b, p); p += 8
    vs = (desc & 0xF) * 4; o_uv = ((desc >> 8) & 0xF) * 4; o_n = ((desc >> 16) & 0xF) * 4; o_c = ((desc >> 24) & 0xF) * 4
    V = np.frombuffer(b[p:p + vs * nv], np.uint8).reshape(nv, vs); p += vs * nv
    P = V[:, 0:12].copy().view('<f4').reshape(nv, 3).astype(float)
    U = V[:, o_uv:o_uv + 4].copy().view('<f2').reshape(nv, 2).astype(float)
    N = V[:, o_n:o_n + 3].astype(float) / 127.5 - 1; N /= np.linalg.norm(N, axis=1, keepdims=True) + 1e-9
    C = V[:, o_c:o_c + 4].astype(float) / 255 if o_c else np.ones((nv, 4))
    I = np.frombuffer(b[p:p + 6 * ntri], '<u2').astype(int)
    return P, U, N, C, I

def build_shears():
    """The game's embalming scissors (Clutter\\Ruins\\RuinsScissor01) as their two halves, to open and close about the
    pivot (the origin, its axis z): each half a straight lever, its ring one side of the pivot and its blade the other.
    The pivot's own pieces go with A."""
    src = os.path.join(HERE, 'vanilla', 'ruinsscissor01.nif')   # (from Skyrim - Meshes0.bsa; kept out of the repo)
    if not os.path.exists(src): print('build_shears: no', src, '- ShearsA/B left as they are'); return
    P, U, N, C, I = read_bstrishape(src)
    T = I.reshape(-1, 3)
    # its pieces: the two blades apart (x > -2, below z 0), the handles and pivot welded as one - split by each
    # triangle's middle: a handle by the side it's on, a blade by the side it's on (crossing to the other handle's half)
    blade = np.zeros(len(P), bool)
    for comp in components(P, I):
        if P[comp][:, 0].min() > -3 and P[comp][:, 2].max() < .5: blade[comp] = True
    tside = np.zeros(len(T), int)
    for k, t in enumerate(T):
        c = P[t].mean(0)
        if blade[t[0]]: tside[k] = 0 if c[1] < 0 else 1
        elif abs(c[0]) < 1.6: tside[k] = 0                 # the pivot's rivet: with A
        else: tside[k] = 0 if c[1] > 0 else 1
    for k, nm in ((0, 'ShearsA'), (1, 'ShearsB')):
        tt = T[tside == k]
        used = np.unique(tt); remap = -np.ones(len(P), int); remap[used] = np.arange(len(used))
        lab_nif(nm, [(nm, P[used], U[used], N[used], C[used], remap[tt].ravel(), 'ruins', False)])
        print(nm, len(used), 'verts', len(tt), 'tris')

def forme_type(w=44, h=30, height=.5):
    """The forme: its chase (a plane) and a raised block of type for each cell the lines fill (Print.cpp's COLS x ROWS,
    lens and canvas: cell c, r at u = c, v = ROWS-1-r; its face inset 3 x 7 px of the 512 x 352 canvas), each face UV'd onto its
    cell, where Print.cpp draws the letter and its ink; the block's sides take the face's edge."""
    COLS, ROWS, CW, CH = 22, 11, 512 / 22, 352 / 11
    lens = [12 if r == 0 else 13 + (r * 7) % 6 if r % 4 == 3 else COLS for r in range(ROWS)]
    P, U, N, I = [], [], [], []
    def quad(ps, uvs, n):
        b = len(P); P.extend(ps); U.extend(uvs); N.extend([n] * 4); I.extend([b, b + 2, b + 1, b, b + 3, b + 2])
    X = lambda u: -w / 2 + u * w
    Y = lambda v: h / 2 - v * h
    quad([[X(0), Y(0), 0], [X(1), Y(0), 0], [X(1), Y(1), 0], [X(0), Y(1), 0]], [[0, 0], [1, 0], [1, 1], [0, 1]], [0, 0, 1])
    for r in range(ROWS):
        for c in range(lens[r]):
            cc, rr = c, ROWS - 1 - r   # (Print.cpp's canvas: on screen mirror writing, its lines from the right)
            u0, u1 = (cc * CW + 3) / 512, ((cc + 1) * CW - 3) / 512
            v0, v1 = (rr * CH + 7) / 352, ((rr + 1) * CH - 7) / 352
            x0, x1, y0, y1, z = X(u0), X(u1), Y(v0), Y(v1), height
            sd = [[1.5 / 512, 1.5 / 352]] * 4   # the sides: the lead patch Print.cpp paints in the canvas's corner
            quad([[x0, y0, z], [x1, y0, z], [x1, y1, z], [x0, y1, z]], [[u0, v0], [u1, v0], [u1, v1], [u0, v1]], [0, 0, 1])
            quad([[x0, y0, 0], [x1, y0, 0], [x1, y0, z], [x0, y0, z]], sd, [0, 1, 0])
            quad([[x1, y1, 0], [x0, y1, 0], [x0, y1, z], [x1, y1, z]], sd, [0, -1, 0])
            quad([[x1, y0, 0], [x1, y1, 0], [x1, y1, z], [x1, y0, z]], sd, [1, 0, 0])
            quad([[x0, y1, 0], [x0, y0, 0], [x0, y0, z], [x0, y1, z]], sd, [-1, 0, 0])
    P = np.array(P, float); U = np.array(U, float); N = np.array(N, float)
    return P, U, N, np.ones((len(P), 4)), I

# ---------------------------------------------------------------- press
def build_press():
    pj = json.load(open(os.path.join(ASSETS, 'press.json'))); PV = pj['pivots']
    nif = Nif(); cache = {}
    root = nif.add('BSFadeNode'); bsx = nif.bsx(0x0A)          # Havok + Complex, as the vanilla workbench
    nodes = {k: nif.add('NiNode') for k in ('Frame', 'Screw', 'Lever', 'Platen', 'Carriage', 'Tympan', 'Frisket')}
    kids = {k: [] for k in nodes}
    for part, mats in pj['parts'].items():
        for p in mats:
            mat = 'wood' if p['mat'] == 'paper' else p['mat']     # tympan and frisket are plain wood
            pos = np.array(p['p']).reshape(-1, 3); nrm = np.array(p['n']).reshape(-1, 3)
            uv = np.array(p['uv']).reshape(-1, 2)
            add_shape(nif, kids[part], f'HQ_{part}:{p["mat"]}', pos, uv, nrm, bake_colour(p, mat), p['i'], shader(nif, mat, cache))
    # type forme and the sheet ride on the carriage (carriage-local z: bed top 57.8 - pivot 55.7)
    fz = 57.8 + .15 - 55.7
    add_shape(nif, kids['Carriage'], 'HQ_Forme', *plane(44, 30, fz), shader(nif, 'forme', cache))
    sheet = nif.add('NiNode'); sk = []
    add_shape(nif, sk, 'HQ_SheetBlank', *plane(44, 30, fz + .12), shader(nif, 'sheet', cache))
    add_shape(nif, sk, 'HQ_SheetPrinted', *plane(44, 30, fz + .12), shader(nif, 'printed', cache), flags=0x0008000F)
    nif.node(sheet, 'HQ_Sheet', sk, flags=0x0008000F)          # hidden until the DLL lays the sheet
    kids['Carriage'].append(sheet)
    parent = {'Tympan': 'Carriage', 'Frisket': 'Tympan'}
    kids['Carriage'].append(nodes['Tympan']); kids['Tympan'].append(nodes['Frisket'])
    for k, i in nodes.items():
        q = PV[parent[k]] if k in parent else [0, 0, 0]
        t = [PV[k][j] - q[j] for j in range(3)]
        nif.node(i, 'HQ_' + k, kids[k], t=t)
    # collision: the press body (cheeks, head, rear braces) and the rails; moving parts have none
    F = np.concatenate([np.array(p['p']).reshape(-1, 3) for p in pj['parts']['Frame']])
    rails = nif.add('NiNode')
    rcol = nif.hull_collision(rails, F[F[:, 0] > 40])
    nif.node(rails, 'HQ_RailsCollision', [], coll=rcol)
    bcol = nif.hull_collision(root, F[F[:, 0] <= 40])
    nif.node(root, 'HQ_Press', [nodes[k] for k in ('Frame', 'Screw', 'Lever', 'Platen', 'Carriage')] + [rails],
             extra=[bsx], coll=bcol)
    open(os.path.join(MESH, 'HQ_Press.nif'), 'wb').write(nif.bytes())

# ---------------------------------------------------------------- hand tools
def tool_mat(part):
    m = part['map']
    if m == 'canvas': return 'drum'
    if m == 'pressiron.jpg': return 'iron'
    if m == 'presswood.jpg': return 'wood'
    return {'#cfd3da': 'steel', '#d8c9a0': 'bristle'}[part['color']]

def weld(pos, nrm, uv):
    key = np.round(np.c_[pos, nrm * 100, uv * 1000], 3)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    return pos[first], nrm[first], uv[first], inv.ravel()

def build_tool(name, parts, fname):
    nif = Nif(); cache = {}
    root = nif.add('BSFadeNode'); bsx = nif.bsx(0x00)
    groups = {}
    for p in parts: groups.setdefault((p['node'], tool_mat(p)), []).append(p)
    rootkids = []; drumkids = []; drum = None
    if any(p['node'] == 'drum' for p in parts): drum = nif.add('NiNode')
    for (node, mat), ps in sorted(groups.items()):
        pos = np.concatenate([np.array(p['p']).reshape(-1, 3) for p in ps])
        nrm = np.concatenate([np.array(p['n']).reshape(-1, 3) for p in ps])
        uv = np.concatenate([np.array(p['uv']).reshape(-1, 2) for p in ps])
        if mat == 'drum': uv[:, 1] = 1 - uv[:, 1]          # canvas textures are flipped in three.js; file textures are not
        P, N, U, tris = weld(pos, nrm, uv)
        add_shape(nif, drumkids if node == 'drum' else rootkids, f'{name}:{mat}', P, U, N, np.ones((len(P), 4)), tris, shader(nif, mat, cache))
    if drum is not None:
        nif.node(drum, 'HQ_RollerDrum', drumkids); rootkids.insert(0, drum)
    nif.node(root, name, rootkids, extra=[bsx])
    open(os.path.join(MESH, fname), 'wb').write(nif.bytes())

if __name__ == '__main__' and 'lab' not in sys.argv:
    make_textures()
    build_press()
    tools = json.load(open(os.path.join(HERE, 'tools.json')))
    build_tool('HQ_InkRoller', tools['roller'], 'HQ_InkRoller.nif')
    build_tool('HQ_PasteBrush', tools['brush'], 'HQ_PasteBrush.nif')
    build_tool('HQ_Awl', tools['awl'], 'HQ_Awl.nif')
    build_tool('HQ_Needle', tools['needle'], 'HQ_Needle.nif')
    for d in (MESH, TEXD):
        for f in sorted(os.listdir(d)): print(os.path.relpath(os.path.join(d, f), OUT), os.path.getsize(os.path.join(d, f)))


# ---------------------------------------------------------------- lab parts: one NIF per moving part, at its own pivot
# The print run draws the press in a scene of its own (src/lab, the Hearth series' renderer), part by part, as the
# preview does: meshes\Hearthquill\Lab\*.nif
LAB = os.path.join(MESH, 'Lab')

def lab_nif(name, shapes):
    """shapes: [(name, pos, uv, nrm, col, tris, mat, alpha)]"""
    os.makedirs(LAB, exist_ok=True)
    nif = Nif(); cache = {}; root = nif.add('BSFadeNode'); bsx = nif.bsx(0); kids = []
    for nm, pos, uv, nrm, col, tris, mat, alpha in shapes:
        add_shape(nif, kids, nm, pos, uv, nrm, col, tris, shader(nif, mat, cache), alpha=nif.alpha() if alpha else -1) if alpha else \
            add_shape(nif, kids, nm, pos, uv, nrm, col, tris, shader(nif, mat, cache))
    nif.node(root, name, kids, extra=[bsx])
    open(os.path.join(LAB, name + '.nif'), 'wb').write(nif.bytes())

def components(P, I):
    """Vertex index lists of the mesh's connected pieces (vertices at the same place count as one)."""
    key = {}; rep = np.array([key.setdefault(tuple(np.round(v, 3)), k) for k, v in enumerate(P)])
    par = list(range(len(P)))
    def f(a):
        while par[a] != a: par[a] = par[par[a]]; a = par[a]
        return a
    for t in np.array(I).reshape(-1, 3):
        a = f(rep[t[0]])
        for x in t[1:]: par[f(rep[x])] = a
    comps = {}
    for k in range(len(P)): comps.setdefault(f(rep[k]), []).append(k)
    return list(comps.values())

def lathe(Q, sides=40, rings=48):
    """A round piece (the lever's grip and bar) made again smooth: its axis and profile measured from the low-poly one,
    turned with many sides, the ends capped. Returns pos, uv, nrm, tris."""
    ctr = Q.mean(0); _, _, V = np.linalg.svd(Q - ctr); ax = V[0]
    t = (Q - ctr) @ ax; rad = np.linalg.norm((Q - ctr) - np.outer(t, ax), axis=1)
    t0, t1 = t.min(), t.max()
    ts = np.linspace(t0, t1, rings)
    prof = np.array([rad[np.abs(t - x) <= (t1 - t0) / rings * 1.5].max() if np.any(np.abs(t - x) <= (t1 - t0) / rings * 1.5) else rad.max() for x in ts])
    prof = np.convolve(np.pad(prof, 2, mode='edge'), np.ones(5) / 5, mode='valid')
    a1 = np.cross(ax, [0, 0, 1.0]); a1 = a1 / np.linalg.norm(a1) if np.linalg.norm(a1) > 1e-3 else np.array([1.0, 0, 0]); a2 = np.cross(ax, a1)
    P, U, N, T = [], [], [], []
    dr = np.gradient(prof, ts)
    for i, (x, r) in enumerate(zip(ts, prof)):
        for j in range(sides + 1):
            th = j / sides * 2 * np.pi; rv = np.cos(th) * a1 + np.sin(th) * a2
            P.append(ctr + ax * x + rv * r); U.append((j / sides * 2, (x - t0) / 24.0))
            n = rv - ax * dr[i]; N.append(n / np.linalg.norm(n))
    W = sides + 1
    for i in range(rings - 1):
        for j in range(sides):
            a, b = i * W + j, i * W + j + 1; c, d = a + W, b + W
            T += [a, c, b, b, c, d]
    for end, x, r, sgn in ((0, ts[0], prof[0], -1), (1, ts[-1], prof[-1], 1)):
        k0 = len(P); P.append(ctr + ax * x); U.append((.5, .5)); N.append(ax * sgn)
        for j in range(sides + 1):
            th = j / sides * 2 * np.pi; rv = np.cos(th) * a1 + np.sin(th) * a2
            P.append(ctr + ax * x + rv * r); U.append((.5 + .5 * np.cos(th), .5 + .5 * np.sin(th))); N.append(ax * sgn)
        for j in range(sides):
            T += [k0, k0 + 1 + j, k0 + 2 + j] if sgn > 0 else [k0, k0 + 2 + j, k0 + 1 + j]
    return np.array(P), np.array(U), np.array(N), T

def smooth_lever(P, UV, Nn, I, col):
    """The lever's long round pieces (grip, bar) turned smooth; its small pieces (the hub, the knob) kept."""
    keepP, keepU, keepN, keepC, keepT = [], [], [], [], []
    I = np.array(I).reshape(-1, 3)
    for comp in components(P, I):
        Q = P[comp]
        ctr = Q.mean(0); _, S, _ = np.linalg.svd(Q - ctr)
        long = S[0] > 4 * S[1] and len(comp) > 60
        if long:
            p2, u2, n2, t2 = lathe(Q)
            k = sum(len(x) for x in keepP); keepP.append(p2); keepU.append(u2); keepN.append(n2)
            keepC.append(np.tile(col[comp].mean(0), (len(p2), 1))); keepT.append(np.array(t2) + k)
        else:
            idx = {v: i for i, v in enumerate(comp)}; sel = [t for t in I if t[0] in idx]
            k = sum(len(x) for x in keepP); keepP.append(P[comp]); keepU.append(UV[comp]); keepN.append(Nn[comp]); keepC.append(col[comp])
            keepT.append(np.array([[idx[v] for v in t] for t in sel]).ravel() + k)
    return np.concatenate(keepP), np.concatenate(keepU), np.concatenate(keepN), np.concatenate(keepC), list(map(int, np.concatenate(keepT)))

def cylinder(r, z0, z1, sides=40, cx=0.0, cy=0.0):
    """An upright closed cylinder (z up): pos, uv, nrm, tris."""
    P, U, N, T = [], [], [], []
    for z in (z0, z1):
        for j in range(sides + 1):
            th = j / sides * 2 * np.pi
            P.append((cx + r * np.cos(th), cy + r * np.sin(th), z)); U.append((j / sides * 3, z / 16)); N.append((np.cos(th), np.sin(th), 0))
    W = sides + 1
    for j in range(sides): T += [j, j + 1, W + j, j + 1, W + j + 1, W + j]
    for z, sg in ((z0, -1), (z1, 1)):
        k0 = len(P); P.append((cx, cy, z)); U.append((.5, .5)); N.append((0, 0, sg))
        for j in range(sides + 1):
            th = j / sides * 2 * np.pi; P.append((cx + r * np.cos(th), cy + r * np.sin(th), z)); U.append((.5 + .5 * np.cos(th), .5 + .5 * np.sin(th))); N.append((0, 0, sg))
        for j in range(sides): T += [k0, k0 + 1 + j, k0 + 2 + j] if sg > 0 else [k0, k0 + 2 + j, k0 + 1 + j]
    return np.array(P, float), np.array(U, float), np.array(N, float), T

def build_lab():
    pj = json.load(open(os.path.join(ASSETS, 'press.json')))
    for part, mats in pj['parts'].items():
        sh = []
        if part == 'Platen':
            # the hose: the screw's iron tube carried on down to the platen's cup (it stopped short, floating), and a
            # collar round it that the cords' hooks hang from. Platen space: the cup's top at z 2.3, the screw's foot at
            # 20.7 (Screw pivot 114.957 - 17.8 - Platen pivot 76.46).
            for i, (r, z0, z1) in enumerate(((8.6, 1.8, 21.6), (11.4, 9.4, 12.2))):
                P, U, N, T = cylinder(r, z0, z1)
                sh.append((f'Platen:hose{i}', P, U, N, np.tile([.55, .55, .55, 1], (len(P), 1)), T, 'iron', False))
        for p in mats:
            if part == 'Frame':
                # the press model's own hose (a wooden block round the screw, its cord hooks and the screw's toe) is part of
                # the still frame: it stood where the platen's moving hose now is and showed through it. Dropped.
                P0 = np.array(p['p']).reshape(-1, 3); I0 = np.array(p['i']).reshape(-1, 3)
                drop = set()
                for comp in components(P0, I0):
                    q = P0[comp].mean(0)
                    if abs(q[0]) < 12 and abs(q[1]) < 12 and 76 < q[2] < 100: drop.update(comp)
                if drop:
                    keep = [k for k in range(len(P0)) if k not in drop]; idx = {v: i for i, v in enumerate(keep)}
                    tris = [t for t in I0 if t[0] in idx]
                    mat = p['mat']
                    sh.append((f'{part}:{mat}', P0[keep], np.array(p['uv']).reshape(-1, 2)[keep], np.array(p['n']).reshape(-1, 3)[keep],
                               bake_colour(p, mat)[keep], [idx[v] for t in tris for v in t], mat, False))
                    continue
            if part == 'Carriage' and p['mat'] == 'wood':
                # the coffin's wooden rims round the stone bed sat face to face with the stone (they flickered through it):
                # they're stone now, the bed and its track one slab texture. The rest of the carriage stays wood.
                P0 = np.array(p['p']).reshape(-1, 3); I0 = np.array(p['i']).reshape(-1, 3)
                rim = set()
                for comp in components(P0, I0):
                    q = P0[comp]
                    if q[:, 0].min() >= -29.8 and q[:, 0].max() <= 29.8 and q[:, 1].min() >= -36.2 and q[:, 1].max() <= 36.2 and len(comp) != 59: rim.update(comp)
                for name, sel, m2 in (('wood', [k for k in range(len(P0)) if k not in rim], 'wood'), ('rim', sorted(rim), 'stone')):
                    if not sel: continue
                    idx = {v: i for i, v in enumerate(sel)}; tris = [t for t in I0 if t[0] in idx]
                    PP = P0[sel] + ([0, 0, .08] if m2 == 'stone' else 0)
                    sh.append((f'{part}:{name}', PP, np.array(p['uv']).reshape(-1, 2)[sel], np.array(p['n']).reshape(-1, 3)[sel],
                               bake_colour(p, m2)[sel], [idx[v] for t in tris for v in t], m2, False))
                continue
            if part == 'Lever':
                mat = p['mat']
                P2, U2, N2, C2, T2 = smooth_lever(np.array(p['p']).reshape(-1, 3), np.array(p['uv']).reshape(-1, 2), np.array(p['n']).reshape(-1, 3), p['i'], bake_colour(p, mat))
                sh.append((f'{part}:{mat}', P2, U2, N2, C2, T2, mat, False))
                continue
            mat = 'wood' if p['mat'] == 'paper' else p['mat']
            P = np.array(p['p']).reshape(-1, 3)
            if part == 'Screw':   # its top stood 4.8 above the head beam (top at 128.03): cut flush just under it
                P = P.copy(); P[:, 2] = np.minimum(P[:, 2], 128.03 - 114.957 - .3)
            if p['mat'] == 'stone': P = P + [0, 0, .08]   # the bed's stone sat flush with the carriage's wood top: lifted clear
            sh.append((f'{part}:{mat}', P, np.array(p['uv']).reshape(-1, 2), np.array(p['n']).reshape(-1, 3), bake_colour(p, mat), p['i'], mat, False))
        lab_nif('Press' + part, sh)
    pl = plane(44, 30, 0)
    lab_nif('Forme', [('forme', *forme_type(), 'forme', False)])
    lab_nif('Sheet', [('sheet', *pl[:5], 'sheet', False)])
    lab_nif('SheetPrinted', [('sheet', *pl[:5], 'printed', False)])

def add_shape(nif, kids, name, pos, uv, nrm, col, tris, sh, flags=0x0008000E, alpha=-1):
    T, B = tangents(pos, uv, nrm, tris)
    kids.append(nif.trishape(name, pos, uv, nrm, T, B, col, tris, sh, flags, alpha))

MATS['floor'] = ('textures\\architecture\\farmhouse\\woodwalkway01', 'textures\\architecture\\farmhouse\\woodwalkway01_n', 10, .02)   # the game's own planks

def build_lab_tools():
    tools = json.load(open(os.path.join(HERE, 'tools.json')))
    for name, key in (('Roller', 'roller'), ('Awl', 'awl'), ('Needle', 'needle'), ('Brush', 'brush')):
        groups = {}
        for p in tools[key]: groups.setdefault((p['node'], tool_mat(p)), []).append(p)
        for node in ('root', 'drum'):
            sh = []
            for (n2, mat), ps in sorted(groups.items()):
                if n2 != node: continue
                pos = np.concatenate([np.array(p['p']).reshape(-1, 3) for p in ps]); nrm = np.concatenate([np.array(p['n']).reshape(-1, 3) for p in ps])
                uv = np.concatenate([np.array(p['uv']).reshape(-1, 2) for p in ps])
                if mat == 'drum': uv[:, 1] = 1 - uv[:, 1]
                P, N, U, tris = weld(pos, nrm, uv)
                sh.append((f'{name}:{mat}', P, U, N, np.ones((len(P), 4)), tris, mat, False))
            if sh: lab_nif(name + ('Drum' if node == 'drum' else ''), sh)

if __name__ == '__main__' and 'lab' in sys.argv:
    dds(asset('pressfloor.jpg'), 'pressfloor', 'dxt1')
    build_lab(); build_lab_tools(); build_shears()
    print(sorted(os.listdir(LAB)))
