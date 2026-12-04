"""Binding pieces as game meshes, from the preview's own objects (art/binding.json, dumped by art/dump_binding.py
from a full print run). Coordinates are Skyrim units, z up.

  HQ_BookBlock.nif  the sewn text block. Hidden child nodes the plugin shows step by step, as the preview does:
                      HQ_Mark1..5  gold ring on the hole to click next      HQ_Hole1..5  punched hole
                      HQ_Sew1..5   string added at that hole (HQ_Sew1 is empty: the first hole only starts the thread;
                                   HQ_Sew5 holds the last wrap and the knot)
  HQ_Hide.nif       the whole hide with the chalk outline (alpha-tested cutout)
  HQ_Cover.nif      the cut cover in three hinged panels: back on the root, HQ_CoverSpine, and HQ_CoverFront on the
                    spine. Folding = HQ_CoverSpine then HQ_CoverFront turning 0..90 degrees about -y (the preview's
                    spG/frG rotation.z). Each panel has a clean and a pasted shape (:pasted hidden until pasted).
Layout relative to the press origin (from the preview: block, hide, cover rig) goes to art/binding_layout.json."""
import base64, io, json, os, sys
import numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from nifwrite import Nif, tangents
from build import dds, MATS, TP, MESH, noisy

D = json.load(open(os.path.join(HERE, 'binding.json')))
HID = 0x0008000F          # NiAVObject flags with AppCulled: hidden until the plugin shows it


def png(data_url):
    return Image.open(io.BytesIO(base64.b64decode(data_url.split(',')[1])))


def textures():
    dds(png(D['block']['top']).convert('RGB'), 'hqpapertop', 'dxt1')
    dds(png(D['block']['edge']).convert('RGB'), 'hqpageedges', 'dxt1')
    hide = png(D['hide']['tex']).convert('RGBA')
    dds(hide.resize((1024, 512)), 'hqhide', 'dxt5')          # 660x480 canvas to a power of two (the plane's UVs are 0..1)
    for k, name in (('tex', 'hqcover'), (None, 'hqcover_pasted')):
        im = png(D['rig']['tex'] if k else D['pasted']).convert('RGB')
        dds(im.resize((512, 512)), name, 'dxt1')
    dds(noisy((0xa8, 0x8a, 0x5a), 32, 6), 'hqstring', 'dxt1')     # linen string (preview 0xa88a5a)
    dds(noisy((0xc8, 0x90, 0x1e), 16, 2), 'hqgold', 'dxt1')       # the gold target ring
    dds(noisy((0x2a, 0x1a, 0x10), 16, 2), 'hqhole', 'dxt1')       # a punched hole


MATS.update({
    'papertop': ('hqpapertop', 'hq_flat_n', 8, .01), 'pageedges': ('hqpageedges', 'hq_flat_n', 8, .01),
    'hide': ('hqhide', 'hq_flat_n', 15, .04), 'cover': ('hqcover', 'hq_flat_n', 15, .05),
    'pasted': ('hqcover_pasted', 'hq_flat_n', 40, .15), 'string': ('hqstring', 'hq_flat_n', 8, .01),
    'gold': ('hqgold', 'hq_flat_n', 80, .8), 'hole': ('hqhole', 'hq_flat_n', 8, .0),
})


class Out:
    def __init__(s): s.nif = Nif(); s.cache = {}

    def sh(s, mat):
        if mat not in s.cache:
            d, n, g, sp = MATS[mat]; s.cache[mat] = s.nif.shader([TP + d + '.dds', TP + n + '.dds'], gloss=g, spec=sp)
        return s.cache[mat]

    def shape(s, kids, name, parts, mat, flip_v=True, uvmap=None, flags=0x0008000E, alpha=-1):
        P = np.concatenate([np.array(p['p']).reshape(-1, 3) for p in parts])
        N = np.concatenate([np.array(p['n']).reshape(-1, 3) for p in parts])
        U = np.concatenate([np.array(p['uv']).reshape(-1, 2) for p in parts]).astype(float)
        if uvmap: U = uvmap(U)
        if flip_v: U[:, 1] = 1 - U[:, 1]                      # canvas textures are flipped in three.js
        key = np.round(np.c_[P, N * 100, U * 1000], 3)
        _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
        P, N, U, tris = P[first], N[first], U[first], inv.ravel()
        T, B = tangents(P, U, N, tris)
        kids.append(s.nif.trishape(name, P, U, N, T, B, np.ones((len(P), 4)), tris, s.sh(mat), flags, alpha))

    def save(s, fname): open(os.path.join(MESH, fname), 'wb').write(s.nif.bytes())


def book_block():
    o = Out(); root = o.nif.add('BSFadeNode'); bsx = o.nif.bsx(0); kids = []
    blk = D['block']['block']
    o.shape(kids, 'HQ_BookBlock:top', [g for g in blk if g['mi'] in (2, 3)], 'papertop')
    o.shape(kids, 'HQ_BookBlock:edges', [g for g in blk if g['mi'] not in (2, 3)], 'pageedges')
    st = D['stitches']
    groups = {f'HQ_Mark{k + 1}': ([st[k]], 'gold') for k in range(5)}
    groups.update({f'HQ_Hole{k + 1}': ([st[5 + k]], 'hole') for k in range(5)})
    sew = {1: [], 2: st[10:13], 3: st[13:16], 4: st[16:19], 5: st[19:25]}
    for name, (objs, mat) in list(groups.items()) + [(f'HQ_Sew{k}', (v, 'string')) for k, v in sew.items()]:
        n = o.nif.add('NiNode'); nk = []
        if objs: o.shape(nk, name + ':' + mat, [m for obj in objs for m in obj], mat, flip_v=False)
        o.nif.node(n, name, nk, flags=HID); kids.append(n)
    o.nif.node(root, 'HQ_BookBlock', kids, extra=[bsx]); o.save('HQ_BookBlock.nif')


def hide():
    o = Out(); root = o.nif.add('BSFadeNode'); bsx = o.nif.bsx(0); kids = []
    o.shape(kids, 'HQ_Hide:leather', D['hide']['hide'], 'hide', alpha=o.nif.alpha())
    o.nif.node(root, 'HQ_Hide', kids, extra=[bsx]); o.save('HQ_Hide.nif')


def cover():
    OX, SP = 21.75, 2.0      # the preview's half width of the opened cover and half spine
    def panel(x0, x1):       # the preview's pm(): each panel shows its slice of the one cover texture
        return lambda U: np.c_[U[:, 0] * (x1 - x0) / (2 * OX) + (x0 + OX) / (2 * OX), U[:, 1]]
    o = Out(); root = o.nif.add('BSFadeNode'); bsx = o.nif.bsx(0)
    sp = o.nif.add('NiNode'); fr = o.nif.add('NiNode')
    rk, sk, fk = [], [], []
    for kids, parts, rng, nm in ((rk, D['rig']['back'], (-OX, -SP), 'Back'), (sk, D['rig']['spine'], (-SP, SP), 'Spine'), (fk, D['rig']['front'], (SP, OX), 'Front')):
        o.shape(kids, f'HQ_Cover{nm}:clean', parts, 'cover', uvmap=panel(*rng))
        o.shape(kids, f'HQ_Cover{nm}:pasted', parts, 'pasted', uvmap=panel(*rng), flags=HID)
    o.nif.node(fr, 'HQ_CoverFront', fk, t=D['rig']['frontPos'])
    o.nif.node(sp, 'HQ_CoverSpine', sk + [fr], t=D['rig']['spinePos'])
    o.nif.node(root, 'HQ_Cover', rk + [sp], extra=[bsx]); o.save('HQ_Cover.nif')


def layout():
    # where the preview puts them, in press space (three.js world -> Skyrim: x, -z, y). TX -87, TZ 14, Y0 54.2
    TX, TZ, Y0 = -87, 14, 54.2
    S = lambda x, y, z: [round(x, 3), round(-z, 3), round(y, 3)]
    L = {'HQ_BookBlock': S(TX + 12, Y0 + 1.7, TZ - 14), 'HQ_Hide': S(TX + 12, Y0 + .12, TZ - 14), 'HQ_Cover': S(TX + 12, Y0 + .2, TZ - 14),
         'bookOnCover': S(TX + 12 - 2 - .25 - 9, Y0 + .2 + 1.7, TZ - 14), 'note': 'press space, Skyrim units; fold = -y rotation of HQ_CoverSpine then HQ_CoverFront'}
    json.dump(L, open(os.path.join(HERE, 'binding_layout.json'), 'w'), indent=1)


if __name__ == '__main__' and 'lab' not in sys.argv:
    textures(); book_block(); hide(); cover(); layout()
    for f in ('HQ_BookBlock.nif', 'HQ_Hide.nif', 'HQ_Cover.nif'): print(f, os.path.getsize(os.path.join(MESH, f)))


def lab():
    """One NIF per piece for the print run's scene (meshes\\Hearthquill\\Lab): the block, each mark / hole / stitch group,
    the hide, each cover panel (clean and pasted)."""
    lab_dir = os.path.join(MESH, 'Lab'); os.makedirs(lab_dir, exist_ok=True)
    def one(name, parts, mat, flip=True, uvmap=None, alpha=False):
        o = Out(); root = o.nif.add('BSFadeNode'); bsx = o.nif.bsx(0); kids = []
        if parts: o.shape(kids, name + ':' + mat, parts, mat, flip_v=flip, uvmap=uvmap, alpha=o.nif.alpha() if alpha else -1)
        o.nif.node(root, name, kids, extra=[bsx])
        open(os.path.join(lab_dir, name + '.nif'), 'wb').write(o.nif.bytes())
    blk = D['block']['block']
    o = Out(); root = o.nif.add('BSFadeNode'); bsx = o.nif.bsx(0); kids = []
    o.shape(kids, 'Block:top', [g for g in blk if g['mi'] in (2, 3)], 'papertop')
    o.shape(kids, 'Block:edges', [g for g in blk if g['mi'] not in (2, 3)], 'pageedges')
    o.nif.node(root, 'Block', kids, extra=[bsx]); open(os.path.join(lab_dir, 'Block.nif'), 'wb').write(o.nif.bytes())
    st = D['stitches']
    for k in range(5):
        one(f'Mark{k + 1}', st[k], 'gold', flip=False)
        one(f'Hole{k + 1}', st[5 + k], 'hole', flip=False)
    sew = {2: st[10:13], 3: st[13:16], 4: st[16:19], 5: st[19:25]}
    for k, objs in sew.items(): one(f'Sew{k}', [m for obj in objs for m in obj], 'string', flip=False)
    one('Hide', D['hide']['hide'], 'hide', alpha=True)
    OX, SP = 21.75, 2.0
    panel = lambda x0, x1: (lambda U: np.c_[U[:, 0] * (x1 - x0) / (2 * OX) + (x0 + OX) / (2 * OX), U[:, 1]])
    for nm, key, rng in (('Back', 'back', (-OX, -SP)), ('Spine', 'spine', (-SP, SP)), ('Front', 'front', (SP, OX))):
        one('Cover' + nm, D['rig'][key], 'cover', uvmap=panel(*rng))
        one('Cover' + nm + 'Pasted', D['rig'][key], 'pasted', uvmap=panel(*rng))


if __name__ == '__main__' and 'lab' in sys.argv:
    lab(); print(sorted(os.listdir(os.path.join(MESH, 'Lab'))))
