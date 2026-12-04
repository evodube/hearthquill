"""Minimal Skyrim SE NIF reader: NiNode/BSFadeNode hierarchy + BSTriShape geometry + texture sets."""
import struct, sys, json, math
import numpy as np

class R:
    def __init__(s, b, p=0): s.b = b; s.p = p
    def u8(s): v = s.b[s.p]; s.p += 1; return v
    def u16(s): v = struct.unpack_from('<H', s.b, s.p)[0]; s.p += 2; return v
    def u32(s): v = struct.unpack_from('<I', s.b, s.p)[0]; s.p += 4; return v
    def i32(s): v = struct.unpack_from('<i', s.b, s.p)[0]; s.p += 4; return v
    def u64(s): v = struct.unpack_from('<Q', s.b, s.p)[0]; s.p += 8; return v
    def f(s, n=1):
        v = struct.unpack_from('<%df' % n, s.b, s.p); s.p += 4 * n
        return v if n > 1 else v[0]
    def raw(s, n): v = s.b[s.p:s.p + n]; s.p += n; return v
    def sstr(s): n = s.u8(); return s.raw(n).rstrip(b'\0').decode('cp1252')
    def szstr(s): n = s.u32(); return s.raw(n).decode('cp1252')

def read_nif(path):
    global bsver_g
    b = open(path, 'rb').read()
    nl = b.index(b'\n')
    r = R(b, nl + 1)
    ver = r.u32(); r.u8(); user = r.u32(); nblocks = r.u32()
    bsver = r.u32()
    r.sstr(); r.sstr(); r.sstr()
    if bsver >= 103: r.sstr()
    ntypes = r.u16()
    types = [r.szstr() for _ in range(ntypes)]
    btype = [types[r.u16()] for _ in range(nblocks)]
    bsize = [r.u32() for _ in range(nblocks)]
    nstr = r.u32(); r.u32()
    strings = [r.szstr() for _ in range(nstr)]
    ngroups = r.u32(); r.raw(4 * ngroups)
    offs = []
    p = r.p
    for s in bsize:
        offs.append(p); p += s
    blocks = {}
    for i, t in enumerate(btype):
        rr = R(b, offs[i])
        blk = {'type': t}
        if t in ('NiNode', 'BSFadeNode', 'BSTriShape', 'BSLeafAnimNode', 'BSOrderedNode', 'BSMultiBoundNode'):
            blk['name'] = rr.i32()
            ne = rr.u32(); rr.raw(4 * ne)
            rr.i32()  # controller
            rr.u32()  # flags
            blk['t'] = rr.f(3)
            blk['r'] = rr.f(9)
            blk['s'] = rr.f()
            rr.i32()  # collision
            if t == 'BSTriShape':
                rr.f(4)  # bounds
                blk['skin'] = rr.i32()
                blk['shader'] = rr.i32()
                blk['alpha'] = rr.i32()
                desc = rr.u64()
                ntri = rr.u16() if bsver < 130 else rr.u32()
                nv = rr.u16()
                dsize = rr.u32()
                vsize = (desc & 0xF) * 4
                flags = desc >> 44
                pos, uv, nrm, tan = [], [], [], []
                if dsize:
                    for v in range(nv):
                        st = rr.p
                        x, y, z = struct.unpack_from('<3f', b, rr.p); rr.p += 12
                        rr.p += 4  # bitangent x / unused w
                        if flags & 2:
                            u, vv = np.frombuffer(b[rr.p:rr.p + 4], dtype='<f2'); rr.p += 4
                            uv.append((float(u), float(vv)))
                        if flags & 8:
                            n = b[rr.p:rr.p + 3]; rr.p += 4
                            nrm.append(tuple(c / 127.5 - 1 for c in n))
                            if flags & 16:
                                tg = b[rr.p:rr.p + 3]; rr.p += 4
                                tan.append(tuple(c / 127.5 - 1 for c in tg))
                        pos.append((x, y, z))
                        rr.p = st + vsize
                    tris = list(struct.unpack_from('<%dH' % (ntri * 3), b, rr.p))
                else:
                    tris = []
                blk.update(pos=pos, uv=uv, nrm=nrm, tan=tan, tris=tris)
            else:
                nc = rr.u32(); blk['children'] = [rr.i32() for _ in range(nc)]
        elif t == 'NiSkinInstance':
            rr.i32(); blk['partition'] = rr.i32()
        elif t == 'NiSkinPartition':
            npart = rr.u32()
            dsize = rr.u32(); vsize = rr.u32(); desc = rr.u64()
            flags = desc >> 44
            vstart = rr.p
            nv = dsize // vsize if vsize else 0
            pos, uv, nrm = [], [], []
            for v in range(nv):
                q = vstart + v * vsize
                pos.append(struct.unpack_from('<3f', b, q)); q += 16
                if flags & 2:
                    u, vv = np.frombuffer(b[q:q + 4], dtype='<f2'); q += 4
                    uv.append((float(u), float(vv)))
                if flags & 8:
                    nrm.append(tuple(c / 127.5 - 1 for c in b[q:q + 3]))
            rr.p = vstart + dsize
            tris = []
            for _ in range(npart):
                pnv = rr.u16(); pnt = rr.u16(); nb = rr.u16(); ns = rr.u16(); nw = rr.u16()
                rr.raw(2 * nb)
                vmap = list(struct.unpack_from('<%dH' % pnv, b, rr.p + 1)) if b[rr.p] else list(range(pnv))
                rr.p += 1 + (2 * pnv if b[rr.p] else 0)
                hw = rr.u8()
                if hw: rr.raw(4 * pnv * nw)
                slen = [rr.u16() for _ in range(ns)]
                hf = rr.u8()
                if hf:
                    if ns == 0:
                        t3 = struct.unpack_from('<%dH' % (pnt * 3), b, rr.p); rr.p += 6 * pnt
                        tris += [vmap[i] for i in t3]
                    else:
                        for L in slen: rr.raw(2 * L)
                hb = rr.u8()
                if hb: rr.raw(pnv * nw)
                rr.u8(); rr.u8(); rr.u64()
                rr.raw(6 * pnt)
            blk.update(pos=pos, uv=uv, nrm=nrm, tris=tris)
        elif t == 'BSLightingShaderProperty':
            rr.u32(); rr.i32(); ne = rr.u32(); rr.raw(4 * ne); rr.i32()
            rr.u32(); rr.u32(); rr.f(4)
            blk['texset'] = rr.i32()
        elif t == 'BSShaderTextureSet':
            n = rr.i32(); blk['tex'] = [rr.szstr() for _ in range(n)]
        blocks[i] = blk
    return blocks, strings

def mat(blk):
    m = np.eye(4)
    rot = np.array(blk['r']).reshape(3, 3)
    m[:3, :3] = rot * blk['s']
    m[:3, 3] = blk['t']
    return m

def shapes(path):
    blocks, strings = read_nif(path)
    out = []
    def walk(i, M):
        blk = blocks[i]
        M2 = M @ mat(blk)
        if blk['type'] == 'BSTriShape':
            if not blk['tris'] and blk.get('skin', -1) >= 0:
                part = blocks[blocks[blk['skin']]['partition']]
                blk = dict(blk, pos=part['pos'], uv=part['uv'], nrm=part['nrm'], tris=part['tris'])
            if not blk['tris']: return
            tex = []
            sh = blocks.get(blk['shader'])
            if sh and 'texset' in sh and sh['texset'] >= 0:
                tex = blocks[sh['texset']]['tex']
            P = np.array(blk['pos']); P = (np.c_[P, np.ones(len(P))] @ M2.T)[:, :3]
            R3 = M2[:3, :3] / np.linalg.norm(M2[:3, 0])
            N = np.array(blk['nrm']) @ R3.T if blk['nrm'] else None
            name = strings[blk['name']] if 0 <= blk['name'] < len(strings) else ''
            out.append(dict(name=name, pos=P, nrm=N, uv=np.array(blk['uv']), tris=np.array(blk['tris']),
                            tex=tex[0] if tex else '', ntex=tex[1] if len(tex) > 1 else ''))
            return
        for c in blk.get('children', []):
            if c >= 0 and c in blocks: walk(c, M2)
    walk(0, np.eye(4))
    return out

if __name__ == '__main__':
    for s in shapes(sys.argv[1]):
        print(s['name'], len(s['pos']), len(s['tris']) // 3, s['tex'], s['pos'].min(0).round(2), s['pos'].max(0).round(2))
