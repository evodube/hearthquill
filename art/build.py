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
    'wood':    ('presswood', 'presswood_n', 30, .25),
    'iron':    ('pressiron', 'hq_flat_n', 60, .9),
    'stone':   ('pressstone', 'hq_flat_n', 40, .5),
    'cloth':   ('presscloth', 'hq_flat_n', 8, .05),
    'steel':   ('hqsteel', 'hq_flat_n', 120, 1.4),
    'bristle': ('hqbristle', 'hq_flat_n', 8, .05),
    'drum':    ('hqinkdrum', 'hq_flat_n', 150, 1.1),
    'forme':   ('hqforme', 'hq_flat_n', 70, .7),
    'sheet':   ('hqsheet', 'hq_flat_n', 8, .05),
    'printed': ('hqsheet_printed', 'hq_flat_n', 8, .05),
}

def shader(nif, mat, cache):
    if mat not in cache:
        d, n, g, s = MATS[mat]; cache[mat] = nif.shader([TP + d + '.dds', TP + n + '.dds'], gloss=g, spec=s)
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

def build_lab():
    pj = json.load(open(os.path.join(ASSETS, 'press.json')))
    for part, mats in pj['parts'].items():
        sh = []
        for p in mats:
            mat = 'wood' if p['mat'] == 'paper' else p['mat']
            sh.append((f'{part}:{mat}', np.array(p['p']).reshape(-1, 3), np.array(p['uv']).reshape(-1, 2), np.array(p['n']).reshape(-1, 3), bake_colour(p, mat), p['i'], mat, False))
        lab_nif('Press' + part, sh)
    pl = plane(44, 30, 0)
    lab_nif('Forme', [('forme', *pl[:5], 'forme', False)])
    lab_nif('Sheet', [('sheet', *pl[:5], 'sheet', False)])
    lab_nif('SheetPrinted', [('sheet', *pl[:5], 'printed', False)])
    fl = plane(1100, 1100, 0); fl = (fl[0], fl[1] * 5, fl[2], fl[3], fl[4])
    lab_nif('Floor', [('floor', *fl, 'floor', False)])

def add_shape(nif, kids, name, pos, uv, nrm, col, tris, sh, flags=0x0008000E, alpha=-1):
    T, B = tangents(pos, uv, nrm, tris)
    kids.append(nif.trishape(name, pos, uv, nrm, T, B, col, tris, sh, flags, alpha))

MATS['floor'] = ('pressfloor', 'hq_flat_n', 15, .1)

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
    build_lab(); build_lab_tools()
    print(sorted(os.listdir(LAB)))
