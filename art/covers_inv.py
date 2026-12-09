"""Recoloured inventory art: the vanilla 'character assets' book meshes (what the inventory shows and the book menu opens),
cover texture repointed to the dyed Large* textures art/covers.py makes. 9 covers x 5 dyes.

Input  (vanilla, extracted): <dir>/book02.nif etc. (meshes\\clutter\\books\\book02\\character assets\\)
Output data/meshes/Hearthquill/Covers/Inv/<cover>_<dye>.nif
usage: python3 art/covers_inv.py <character assets dir>"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from covers import repoint, header_offsets, COVERS, DYES, OUT
import struct

# each cover's inventory mesh (the one whose cover is that cover's Large texture)
INV = {'basicbook01': 'book02.nif', 'book02lowpoly02': 'book02large02.nif', 'book02lowpoly': 'book02large01.nif',
       'basicbook03': 'book03.nif', 'basicbook04': 'book04.nif', 'basicbook05': 'book05.nif', 'basicbook06': 'book06.nif',
       'basicbook07': 'book07.nif', 'book02mg03lowpoly': 'book02mg03.nif'}


def repoint_all(b, old, new):
    """every texture set whose diffuse is old"""
    n = 0
    while True:
        try: b = repoint(b, old, new); n += 1
        except ValueError: break
    if not n: raise ValueError('texture not found: ' + old)
    return b


def main(src):
    out = os.path.join(OUT, 'meshes', 'Hearthquill', 'Covers', 'Inv'); os.makedirs(out, exist_ok=True)
    for cid, _nif, _small, large in COVERS:
        vb = open(os.path.join(src, INV[cid]), 'rb').read()
        for dname, _c in DYES:
            new = repoint_all(vb, f'textures\\clutter\\books\\{large}.dds', f'textures\\Hearthquill\\Covers\\{dname}\\{large}.dds')
            open(os.path.join(out, f'{cid}_{dname.lower()}.nif'), 'wb').write(new)
        print(cid, INV[cid])


if __name__ == '__main__':
    main(sys.argv[1])
