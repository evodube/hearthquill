"""Minimal Skyrim SE (20.2.0.7, bsver 100) NIF writer: BSFadeNode / NiNode tree, BSTriShape
(pos, uv, normal, tangent, vertex colour), BSLightingShaderProperty, BSShaderTextureSet,
BSXFlags and simple static convex-hull collision. Block layouts mirror vanilla meshes
(clutter/ruins/ruinsscissor01.nif, furniture/blacksmithworkbench01.nif)."""
import struct
import numpy as np

HAV = 0.0142875          # Skyrim units -> Havok units
MAT_WOOD = 500811281     # SKY_HAV_MAT_WOOD
VDESC = 0x0003B00007650408   # pos(full) | uv | normal | tangent | colour, 32-byte vertex (as vanilla)

# static bhkRigidBody from blacksmithworkbench01.nif (layer STATIC); first u32 is the shape ref
RB_STATIC = bytes.fromhex(
    "05000000010000007012430b0197d9120000000000000000000000800104ffff4004aa10010000007012430b000000000100"
    "ffff00000000000000000000000000000000000000000000000000000000ffff7f3f00000000000000000000000000000000"
    "0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
    "000000000000000000000000000000000000000000000000000000000000000000000000cc3d00004c3d0000803f0000803f"
    "0000003f00000000cdcccc3ecdccd0425c8ffc41cdcccc3d0501010000000300ffffffff6bc08243bcf30944000000000000")
assert len(RB_STATIC) == 250


def f32(*v): return struct.pack('<%df' % len(v), *v)
def u32(*v): return struct.pack('<%dI' % len(v), *v)
def i32(*v): return struct.pack('<%di' % len(v), *v)
IDENT = f32(1, 0, 0, 0, 1, 0, 0, 0, 1)


class Nif:
    def __init__(s): s.blocks = []; s.strings = []

    def sidx(s, name):
        if name is None: return -1
        if name not in s.strings: s.strings.append(name)
        return s.strings.index(name)

    def add(s, typ, data=b''):
        s.blocks.append([typ, data]); return len(s.blocks) - 1

    def set(s, i, data): s.blocks[i][1] = data

    # ---- block builders -------------------------------------------------------------------
    def av(s, name, extra, flags, t, coll):
        b = i32(s.sidx(name)) + u32(len(extra)) + i32(*extra) + i32(-1)
        return b + u32(flags) + f32(*t) + IDENT + f32(1) + i32(coll)

    def node(s, i, name, children, t=(0, 0, 0), extra=(), coll=-1, flags=0x0008000E):
        s.set(i, s.av(name, extra, flags, t, coll) + u32(len(children)) + i32(*children) + u32(0))

    def texset(s, paths):
        paths = (list(paths) + [''] * 9)[:9]
        return s.add('BSShaderTextureSet', i32(9) + b''.join(u32(len(p)) + p.encode('cp1252') for p in paths))

    def shader(s, tex, gloss=80.0, spec=1.0, double=True):
        ts = s.texset(tex)
        f2 = 0x00008021 | (0x10 if double else 0)      # zbuffer write, vertex colours, (two-sided)
        b = u32(0) + i32(-1) + u32(0) + i32(-1) + u32(0x82400301) + u32(f2)
        b += f32(0, 0, 1, 1) + i32(ts) + f32(0, 0, 0) + f32(1) + u32(3) + f32(1, 0, gloss) + f32(1, 1, 1) + f32(spec) + f32(0.3, 2.0)
        assert len(b) == 100
        return s.add('BSLightingShaderProperty', b)

    def alpha(s, threshold=128):
        """Alpha test (cutout), no blending: flags 0x12EC as vanilla cutouts (test on, GREATER)."""
        return s.add('NiAlphaProperty', i32(-1) + u32(0) + i32(-1) + struct.pack('<HB', 0x12EC, threshold))

    def trishape(s, name, pos, uv, nrm, tan, bit, col, tris, shader, flags=0x0008000E, alpha=-1):
        pos = np.asarray(pos, 'f4'); nv = len(pos); tris = np.asarray(tris).reshape(-1, 3); nt = len(tris)
        assert nv < 65536 and nt < 65536, (name, nv, nt)
        lo, hi = pos.min(0), pos.max(0); c = (lo + hi) / 2; r = float(np.linalg.norm(pos - c, axis=1).max())
        enc = lambda a: np.clip(np.round((np.asarray(a) + 1) * 127.5), 0, 255).astype('u1')
        N, T, B = enc(nrm), enc(tan), enc(bit)
        vb = np.zeros(nv, dtype=[('p', '<f4', 3), ('bx', '<f4'), ('uv', '<f2', 2), ('n', 'u1', 3), ('by', 'u1'),
                                 ('t', 'u1', 3), ('bz', 'u1'), ('c', 'u1', 4)])
        vb['p'] = pos; vb['bx'] = np.asarray(bit)[:, 0]; vb['uv'] = uv; vb['n'] = N; vb['by'] = B[:, 1]
        vb['t'] = T; vb['bz'] = B[:, 2]; vb['c'] = np.clip(np.round(np.asarray(col) * 255), 0, 255)
        assert vb.itemsize == 32
        data = vb.tobytes() + np.asarray(tris, '<u2').tobytes()
        b = s.av(name, (), flags, (0, 0, 0), -1) + f32(*c, r) + i32(-1, shader, alpha)
        b += struct.pack('<QHHI', VDESC, nt, nv, len(data)) + data + u32(0)
        return s.add('BSTriShape', b)

    def bsx(s, v): return s.add('BSXFlags', i32(s.sidx('BSX')) + u32(v))

    def hull_collision(s, target, pts):
        """Static convex hull (points in the target node's space, Skyrim units)."""
        from scipy.spatial import ConvexHull
        P = np.asarray(pts, float) * HAV
        h = ConvexHull(P)
        vs = P[h.vertices]
        planes = []
        for e in h.equations:
            if not any(np.allclose(e, q, atol=1e-4) for q in planes): planes.append(e)
        sh = u32(MAT_WOOD) + f32(0) + u32(0, 0, 0x80000000) + u32(0, 0, 0x80000000)
        sh += u32(len(vs)) + b''.join(f32(*v, 0) for v in vs) + u32(len(planes)) + b''.join(f32(*e) for e in planes)
        shape = s.add('bhkConvexVerticesShape', sh)
        body = s.add('bhkRigidBody', i32(shape) + RB_STATIC[4:])
        return s.add('bhkCollisionObject', i32(target) + struct.pack('<H', 0x81) + i32(body))

    # ---- output ---------------------------------------------------------------------------
    def bytes(s, author='Hearthquill'):
        types = []
        for t, _ in s.blocks:
            if t not in types: types.append(t)
        sstr = lambda x: bytes([len(x) + 1]) + x.encode() + b'\0'
        h = b'Gamebryo File Format, Version 20.2.0.7\n' + u32(0x14020007) + b'\x01' + u32(12, len(s.blocks), 100)
        h += sstr(author) + sstr('') + sstr('Hearthquill nifwrite')
        h += struct.pack('<H', len(types)) + b''.join(u32(len(t)) + t.encode() for t in types)
        h += struct.pack('<%dH' % len(s.blocks), *[types.index(t) for t, _ in s.blocks])
        h += u32(*[len(d) for _, d in s.blocks])
        h += u32(len(s.strings), max([len(x) for x in s.strings] + [0]))
        h += b''.join(u32(len(x)) + x.encode('cp1252') for x in s.strings) + u32(0)
        return h + b''.join(d for _, d in s.blocks) + u32(1, 0)


def tangents(pos, uv, nrm, tris):
    """Per-vertex tangent (+dv) and bitangent (+du) as vanilla stores them, orthogonalised to the normal."""
    pos = np.asarray(pos, float); uv = np.asarray(uv, float); nrm = np.asarray(nrm, float)
    du = np.zeros_like(pos); dv = np.zeros_like(pos)
    t = np.asarray(tris).reshape(-1, 3)
    p0, p1, p2 = pos[t[:, 0]], pos[t[:, 1]], pos[t[:, 2]]
    w0, w1, w2 = uv[t[:, 0]], uv[t[:, 1]], uv[t[:, 2]]
    e1, e2 = p1 - p0, p2 - p0; d1, d2 = w1 - w0, w2 - w0
    r = d1[:, 0] * d2[:, 1] - d2[:, 0] * d1[:, 1]
    ok = np.abs(r) > 1e-12; r = np.where(ok, r, 1.0)
    sd = (e1 * d2[:, 1:2] - e2 * d1[:, 1:2]) / r[:, None]
    td = (e2 * d1[:, 0:1] - e1 * d2[:, 0:1]) / r[:, None]
    sd[~ok] = 0; td[~ok] = 0
    for k in range(3):
        np.add.at(du, t[:, k], sd); np.add.at(dv, t[:, k], td)
    n = nrm / np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-9)

    def ortho(v, fallback):
        v = v - n * np.sum(n * v, 1, keepdims=True)
        L = np.linalg.norm(v, axis=1, keepdims=True)
        bad = L[:, 0] < 1e-8
        v = np.where(bad[:, None], fallback, v / np.maximum(L, 1e-9))
        return v
    # fallback: any vector perpendicular to n
    a = np.where(np.abs(n[:, :1]) < .9, [[1, 0, 0]], [[0, 1, 0]])
    fb_u = np.cross(n, a); fb_u /= np.linalg.norm(fb_u, axis=1, keepdims=True)
    B = ortho(du, fb_u)
    T = ortho(dv, np.cross(n, B))
    return T, B
