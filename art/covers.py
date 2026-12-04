"""Recoloured book covers: 9 vanilla covers x 5 dyes, the preview's dyeTex() ported line for line.

Input  (vanilla, extracted): <VANILLA>/meshes/clutter/books/*.nif, <VANILLA>/textures/clutter/books/*.dds
Output data/meshes/Hearthquill/Covers/<cover>_<dye>.nif        (vanilla mesh, cover texture repointed)
       data/textures/Hearthquill/Covers/<Dye>/Book03.dds          (what the world mesh uses)
       data/textures/Hearthquill/Covers/<Dye>/LargeBook03.dds     (the book menu's large version, same folder)
Gilt and gold stay gold, as in the preview. Normal maps stay vanilla.
usage: python3 art/covers.py <meshes dir> <textures dir>"""
import os, struct, subprocess, sys, tempfile
import numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from hdr import header
OUT = os.path.join(HERE, '..', 'data')

# the preview's COVERS (id, vanilla mesh) and the cover texture each mesh uses: small (world) and large (book menu)
COVERS = [('basicbook01', 'basicbook01.nif', 'Book01a', 'LargeBook01'), ('book02lowpoly02', 'book02lowpoly02.nif', 'Book02', 'LargeBook02'),
          ('book02lowpoly', 'book02lowpoly.nif', 'Book02MQ103', 'LargeBook02MQ103'), ('basicbook03', 'basicbook03.nif', 'Book03', 'LargeBook03'),
          ('basicbook04', 'basicbook04.nif', 'Book04', 'LargeBook04'), ('basicbook05', 'basicbook05.nif', 'Book05', 'LargeBook05'),
          ('basicbook06', 'basicbook06.nif', 'Book06', 'LargeBook06'), ('basicbook07', 'basicbook07.nif', 'Book07', 'LargeBook07'),
          ('book02mg03lowpoly', 'book02mg03lowpoly.nif', 'BookMG03', 'LargeBookMG03')]
# the preview's DYES after Original
DYES = [('Oxblood', (.30, .075, .065)), ('Forest', (.13, .20, .12)), ('Midnight', (.10, .13, .22)), ('Ebony', (.085, .078, .072)), ('Saddle', (.40, .27, .16))]


def dye(rgb, c):
    """rgb: HxWx3 uint8. Exactly dyeTex(): gold kept, everything else recoloured by its relative luminance."""
    px = rgb.astype(np.float64)
    r, g, b = px[..., 0] / 255, px[..., 1] / 255, px[..., 2] / 255
    mx = np.maximum(np.maximum(r, g), b); mn = np.minimum(np.minimum(r, g), b)
    s = np.where(mx > 0, (mx - mn) / np.where(mx > 0, mx, 1), 0)
    d = np.where(mx > mn, mx - mn, 1)
    h = np.where(mx == r, np.fmod((g - b) / d, 6), np.where(mx == g, (b - r) / d + 2, (r - g) / d + 4)) * 60
    h = np.where(mx > mn, h, 0); h = np.where(h < 0, h + 360, h)
    gold = ((h > 22) & (h < 65)).astype(float) * np.clip((s - .25) * 5, 0, 1) * np.clip((mx - .30) * 4, 0, 1)
    lin = lambda v: (v / 255) ** 2.2
    L = (.2126 * lin(px[..., 0]) + .7152 * lin(px[..., 1]) + .0722 * lin(px[..., 2])).astype(np.float32).astype(np.float64)  # Float32Array, as the preview
    gold = gold.astype(np.float32).astype(np.float64)
    keep = gold < .5
    mean = np.cumsum(L[keep].ravel())[-1] / max(1, keep.sum())   # summed in order, as the preview's loop
    cc = [v ** 2.2 for v in c]; cl = .2126 * cc[0] + .7152 * cc[1] + .0722 * cc[2]
    f = L / mean; out = np.empty_like(px)
    for j in range(3):
        t = (cc[j] * .7 + cl * .3) * f
        srgb = np.floor(255 * np.clip(t, 0, 1) ** (1 / 2.2) + .5)
        out[..., j] = np.floor(px[..., j] * gold + srgb * (1 - gold) + .5)
    return out.astype(np.uint8)


def repoint(nif_bytes, old_tex, new_tex):
    """Copy of a vanilla NIF with one texture path changed (block size in the header updated)."""
    h = header_offsets(nif_bytes)
    for i, (t, off, size) in enumerate(h['blocks']):
        if t != 'BSShaderTextureSet': continue
        d = nif_bytes[off:off + size]; n = struct.unpack_from('<i', d, 0)[0]; p = 4; paths = []
        for _ in range(n):
            L = struct.unpack_from('<I', d, p)[0]; paths.append(d[p + 4:p + 4 + L].decode('cp1252')); p += 4 + L
        if paths[0].lower() != old_tex.lower(): continue
        paths[0] = new_tex
        nd = struct.pack('<i', n) + b''.join(struct.pack('<I', len(x)) + x.encode('cp1252') for x in paths)
        out = bytearray(nif_bytes[:off] + nd + nif_bytes[off + size:])
        struct.pack_into('<I', out, h['sizes_at'] + 4 * i, len(nd))
        return bytes(out)
    raise ValueError('texture not found: ' + old_tex)


def header_offsets(b):
    nl = b.index(b'\n'); p = nl + 1 + 4 + 1
    user, nb, bsver = struct.unpack_from('<III', b, p); p += 12
    for _ in range(3 + (bsver >= 103)): p += 1 + b[p]
    nt = struct.unpack_from('<H', b, p)[0]; p += 2; types = []
    for _ in range(nt):
        L = struct.unpack_from('<I', b, p)[0]; types.append(b[p + 4:p + 4 + L].decode()); p += 4 + L
    bt = struct.unpack_from('<%dH' % nb, b, p); p += 2 * nb
    sizes_at = p; bs = struct.unpack_from('<%dI' % nb, b, p); p += 4 * nb
    ns = struct.unpack_from('<I', b, p)[0]; p += 8
    for _ in range(ns): p += 4 + struct.unpack_from('<I', b, p)[0]
    p += 4 + 4 * struct.unpack_from('<I', b, p)[0]
    blocks = []
    for i in range(nb): blocks.append((types[bt[i]], p, bs[i])); p += bs[i]
    return dict(blocks=blocks, sizes_at=sizes_at)


def read_dds(path):
    with tempfile.TemporaryDirectory() as d:
        png = os.path.join(d, 'x.png')
        subprocess.run(['convert', path + '[0]', png], check=True)
        im = Image.open(png); has_a = im.mode in ('RGBA', 'LA')
        return np.asarray(im.convert('RGBA')), has_a


def write_dds(rgba, has_alpha, path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with tempfile.TemporaryDirectory() as d:
        png = os.path.join(d, 'x.png')
        (Image.fromarray(rgba, 'RGBA') if has_alpha else Image.fromarray(np.ascontiguousarray(rgba[..., :3]))).save(png)
        subprocess.run(['convert', png, '-define', f'dds:compression={"dxt5" if has_alpha else "dxt1"}', '-define', 'dds:mipmaps=99', path], check=True)


def main(meshes, textures):
    tex_out = os.path.join(OUT, 'textures', 'Hearthquill', 'Covers'); mesh_out = os.path.join(OUT, 'meshes', 'Hearthquill', 'Covers')
    os.makedirs(mesh_out, exist_ok=True)
    for cid, nif, small, large in COVERS:
        src = {}
        for name in (small, large):
            rgba, a = read_dds(os.path.join(textures, name.lower() + '.dds')); src[name] = (rgba, a)
        vb = open(os.path.join(meshes, nif), 'rb').read()
        for dname, c in DYES:
            for name, (rgba, a) in src.items():
                o = rgba.copy(); o[..., :3] = dye(rgba[..., :3], c)
                write_dds(o, a, os.path.join(tex_out, dname, name + '.dds'))
                if name == 'LargeBook01':      # the world mesh's Book01a: its large one under the matching name too
                    write_dds(o, a, os.path.join(tex_out, dname, 'LargeBook01a.dds'))
            new = repoint(vb, f'textures\\clutter\\books\\{small}.dds', f'textures\\Hearthquill\\Covers\\{dname}\\{small}.dds')
            open(os.path.join(mesh_out, f'{cid}_{dname.lower()}.nif'), 'wb').write(new)
        print(cid, 'done')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
