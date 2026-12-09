"""Write data/Hearthquill.esp: a light (ESL-flagged) plugin, master Skyrim.esm.

  0x800-0x8F9  HQ_Book001..HQ_Book250  the fixed pool of BOOK forms (title, cover, value and text
                                       are restored per save by the SKSE plugin from the co-save)
  0xA00        HQ_PressActivator       ACTI, meshes\\Hearthquill\\HQ_Press.nif
  0xA01-0xA04  HQ_InkRoller, HQ_Awl, HQ_Needle, HQ_PasteBrush   STAT props for the print minigame
  0xA10        HQ_BooksellerPerk       PERK (hidden, given to the player): better prices with merchants in HQ_Booksellers,
                                       in even steps to 50% at the top level (buying x(1 - .5k/9), selling x(1 + .5k/9))
  0xA11        HQ_RepLevel             GLOB, the reputation level 0-9 (kept by the DLL)
  0xA12        HQ_Booksellers          FACT (hidden): merchants who've bought the player's books (joined by the DLL)
  0xB00-0xB2C  HQ_CoverArt_<cover>_<dye>  STAT inventory art (book menu + inventory) for each dyed cover:
                                       0xB00 + cover * 5 + (dye - 1), covers and dyes in BookPool.cpp's order

Form IDs are fixed: the DLL looks them up by these local IDs, so never renumber them."""
import os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..')
sys.path.insert(0, os.path.join(ROOT, 'art'))
from hdr import header

POOL = 250
BOOK_BASE = 0x800
PRESS_ID = 0xA00
PROPS = [('HQ_InkRoller', 'HQ_InkRoller.nif'), ('HQ_Awl', 'HQ_Awl.nif'), ('HQ_Needle', 'HQ_Needle.nif'), ('HQ_PasteBrush', 'HQ_PasteBrush.nif')]
VENDOR_ITEM_BOOK = 0x000937A2          # Skyrim.esm keyword VendorItemBook: merchants that buy books (937A5 is the spell tomes')
PERK_ID, GLOB_ID, FACT_ID = 0xA10, 0xA11, 0xA12
LEVELS = 10
COVER_ART = 0xB00
COVER_IDS = ['basicbook01', 'book02lowpoly02', 'book02lowpoly', 'basicbook03', 'basicbook04', 'basicbook05', 'basicbook06',
             'basicbook07', 'book02mg03lowpoly']
DYE_IDS = ['oxblood', 'forest', 'midnight', 'ebony', 'saddle']
DEFAULT_COVER = 'Clutter\\Books\\BasicBook01.nif'
MASTER = 'Skyrim.esm'

def sub(t, data): return t.encode() + struct.pack('<H', len(data)) + data
def z(s): return s.encode('cp1252') + b'\0'
def fid(local): return 0x01000000 | local          # load-order index 1 = this plugin (after Skyrim.esm)

def record(t, formid, subs, flags=0):
    data = b''.join(subs)
    return t.encode() + struct.pack('<IIIIHH', len(data), flags, formid, 0, 44, 0) + data

def grup(label, recs):
    body = b''.join(recs)
    return b'GRUP' + struct.pack('<I', 24 + len(body)) + label.encode() + struct.pack('<iHHI', 0, 0, 0, 0) + body

def obnd_from_nif(path):
    """Bounds of every BSTriShape vertex (node translations included), as OBND int16s."""
    h = header(path); B = h['blocks']; lo = [1e9] * 3; hi = [-1e9] * 3
    def walk(i, off):
        t, d = B[i]
        ne = struct.unpack_from('<I', d, 4)[0]; o = 12 + 4 * ne
        tr = struct.unpack_from('<3f', d, o + 4); off = [off[k] + tr[k] for k in range(3)]
        if t == 'BSTriShape':
            nt, nv, _ = struct.unpack_from('<HHI', d, 108)
            for v in range(nv):
                p = struct.unpack_from('<3f', d, 116 + v * 32)
                for k in range(3): lo[k] = min(lo[k], p[k] + off[k]); hi[k] = max(hi[k], p[k] + off[k])
        elif t in ('NiNode', 'BSFadeNode'):
            q = o + 4 + 12 + 36 + 4 + 4; nc = struct.unpack_from('<I', d, q)[0]
            for c in struct.unpack_from('<%di' % nc, d, q + 4): walk(c, off)
    walk(0, [0, 0, 0])
    return struct.pack('<6h', *[int(v // 1) for v in lo], *[int(-(-v // 1)) for v in hi])

def book(i):
    n = i + 1
    return record('BOOK', fid(BOOK_BASE + i), [
        sub('EDID', z(f'HQ_Book{n:03d}')),
        sub('OBND', struct.pack('<6h', -9, -12, -3, 9, 12, 3)),
        sub('FULL', z('Unbound Manuscript')),
        sub('MODL', z(DEFAULT_COVER)),
        sub('DESC', z('')),                                            # text is supplied by the DLL
        sub('KSIZ', struct.pack('<I', 1)), sub('KWDA', struct.pack('<I', VENDOR_ITEM_BOOK)),
        sub('DATA', struct.pack('<BBHiIf', 0, 0, 0, -1, 10, 1.0)),     # flags, type book, -, teaches none, value, weight
        sub('CNAM', z('')),
    ])

def ctda(op, value, fn, p1):
    # compare op (high bits: 0x00 ==, 0x60 >=), value, function, param 1; run on subject
    return sub('CTDA', struct.pack('<B3xfHHIIIIi', op, value, fn, 0, p1, 0, 0, 0, -1))

def bookseller_perk():
    subs = [sub('EDID', z('HQ_BooksellerPerk')), sub('FULL', z("Bookseller's Friend")),
            sub('DESC', z('Merchants who sell your books trade on better terms, more so as your name grows.')),
            sub('DATA', bytes([0, 0, 1, 0, 1]))]                          # not a trait, level 0, 1 rank, not playable, hidden
    for k in range(1, LEVELS):
        step = .5 * k / (LEVELS - 1)                                     # even steps to 50% at the top level
        for ep, mult in ((0x08, 1 - step), (0x3C, 1 + step)):            # Mod Buy Prices, Mod Sell Prices (as Haggling/Allure)
            subs += [sub('PRKE', bytes([2, 0, 0])), sub('DATA', bytes([ep, 3, 2])),   # entry point, multiply value, 2 tabs
                     sub('PRKC', b'\0'), ctda(0x00, float(k), 74, fid(GLOB_ID)),     # perk owner: GetGlobalValue HQ_RepLevel == k
                     sub('PRKC', b'\1'), ctda(0x00, 1.0, 71, fid(FACT_ID)),          # speaker: GetInFaction HQ_Booksellers == 1
                     sub('EPFT', b'\1'), sub('EPFD', struct.pack('<f', mult)), sub('PRKF', b'')]
    return record('PERK', fid(PERK_ID), subs)

def main():
    mesh = os.path.join(ROOT, 'data', 'meshes', 'Hearthquill')
    recs = {'BOOK': [book(i) for i in range(POOL)]}
    recs['ACTI'] = [record('ACTI', fid(PRESS_ID), [
        sub('EDID', z('HQ_PressActivator')), sub('OBND', obnd_from_nif(os.path.join(mesh, 'HQ_Press.nif'))),
        sub('FULL', z('Printing Press')), sub('MODL', z('Hearthquill\\HQ_Press.nif')),
        sub('RNAM', z('Print')), sub('FNAM', struct.pack('<H', 0))])]
    recs['STAT'] = [record('STAT', fid(PRESS_ID + 1 + k), [
        sub('EDID', z(ed)), sub('OBND', obnd_from_nif(os.path.join(mesh, nif))),
        sub('MODL', z('Hearthquill\\' + nif)), sub('DNAM', struct.pack('<fI', 90.0, 0))]) for k, (ed, nif) in enumerate(PROPS)]
    for c, cid in enumerate(COVER_IDS):
        for d, dye in enumerate(DYE_IDS):
            nif = f'Covers\\Inv\\{cid}_{dye}.nif'
            recs['STAT'].append(record('STAT', fid(COVER_ART + c * 5 + d), [
                sub('EDID', z(f'HQ_CoverArt_{cid}_{dye}')), sub('OBND', obnd_from_nif(os.path.join(mesh, 'Covers', 'Inv', f'{cid}_{dye}.nif'))),
                sub('MODL', z('Hearthquill\\' + nif)), sub('DNAM', struct.pack('<fI', 90.0, 0))]))
    recs['GLOB'] = [record('GLOB', fid(GLOB_ID), [sub('EDID', z('HQ_RepLevel')), sub('FNAM', b's'), sub('FLTV', struct.pack('<f', 0))])]
    recs['FACT'] = [record('FACT', fid(FACT_ID), [sub('EDID', z('HQ_Booksellers')), sub('DATA', struct.pack('<I', 1))])]   # hidden from the player
    recs['PERK'] = [bookseller_perk()]
    order = ['GLOB', 'FACT', 'ACTI', 'BOOK', 'STAT', 'PERK']            # top-level groups in vanilla's order
    nrec = sum(len(v) for v in recs.values()) + len(recs)
    tes4 = record('TES4', 0, [
        sub('HEDR', struct.pack('<fII', 1.71, nrec, 0xFFF)),
        sub('CNAM', z('Dan')), sub('SNAM', z('Hearthquill: write, bind, print and sell your own books.')),
        sub('MAST', z(MASTER)), sub('DATA', struct.pack('<Q', 0))], flags=0x200)   # 0x200 = light plugin (ESL flag)
    out = tes4 + b''.join(grup(t, recs[t]) for t in order)
    path = os.path.join(ROOT, 'data', 'Hearthquill.esp')
    open(path, 'wb').write(out)
    print(path, len(out), 'bytes,', nrec, 'records + groups')

if __name__ == '__main__':
    main()
