import struct, zlib, sys, re, json, collections
sys.path.insert(0, '/home/claude/tools')
from bsa import read_bsa, extract

DATA = '/mnt/user-data/uploads/Data/'
PLUGINS = ['Skyrim.esm', 'Update.esm', 'Dawnguard.esm', 'HearthFires.esm', 'Dragonborn.esm']

f, fl, entries = read_bsa(DATA + 'Skyrim - Interface.bsa')
emap = {(e[1] or '').lower(): e for e in entries if 'strings' in e[0].lower()}

def load_strings(name, kind):
    data = extract(f, fl, emap[f'{name}_english.{kind}'])
    count, size = struct.unpack_from('<II', data, 0)
    base = 8 + count * 8
    out = {}
    for i in range(count):
        sid, off = struct.unpack_from('<II', data, 8 + i * 8)
        p = base + off
        if kind == 'strings':
            end = data.index(b'\0', p)
            out[sid] = data[p:end].decode('cp1252', 'replace')
        else:
            ln = struct.unpack_from('<I', data, p)[0]
            out[sid] = data[p + 4:p + 4 + ln].rstrip(b'\0').decode('cp1252', 'replace')
    return out

def fields(buf):
    i = 0
    big = None
    while i < len(buf):
        t = buf[i:i + 4].decode('ascii', 'replace')
        sz = struct.unpack_from('<H', buf, i + 4)[0]
        i += 6
        if t == 'XXXX':
            big = struct.unpack_from('<I', buf, i)[0]
            i += sz
            continue
        if big is not None:
            sz = big
            big = None
        yield t, buf[i:i + sz]
        i += sz

books = {}  # global key -> record
for plugin in PLUGINS:
    stem = plugin[:-4].lower()
    strs = {k: load_strings(stem, k) for k in ('strings', 'dlstrings')}
    raw = open(DATA + plugin, 'rb').read()
    # TES4 header
    hsize = struct.unpack_from('<I', raw, 4)[0]
    tflags = struct.unpack_from('<I', raw, 8)[0]
    localized = bool(tflags & 0x80)
    masters = [v.rstrip(b'\0').decode() for t, v in fields(raw[24:24 + hsize]) if t == 'MAST']
    pos = 24 + hsize
    while pos < len(raw):
        gsize = struct.unpack_from('<I', raw, pos + 4)[0]
        label = raw[pos + 8:pos + 12]
        if label == b'BOOK':
            p = pos + 24
            end = pos + gsize
            while p < end:
                typ = raw[p:p + 4]
                dsize, rflags, fid = struct.unpack_from('<III', raw, p + 4)
                body = raw[p + 24:p + 24 + dsize]
                p += 24 + dsize
                if typ != b'BOOK':
                    continue
                if rflags & 0x40000:
                    body = zlib.decompress(body[4:])
                idx = fid >> 24
                owner = masters[idx] if idx < len(masters) else plugin
                key = f'{owner}:{fid & 0xFFFFFF:06X}'
                rec = {'plugin': plugin, 'key': key}
                for t, v in fields(body):
                    if t == 'EDID':
                        rec['edid'] = v.rstrip(b'\0').decode('cp1252')
                    elif t in ('FULL', 'DESC', 'CNAM'):
                        if localized:
                            sid = struct.unpack('<I', v)[0]
                            tbl = strs['strings'] if t == 'FULL' else strs['dlstrings']
                            rec[t] = tbl.get(sid, f'<missing {sid}>') if sid else ''
                        else:
                            rec[t] = v.rstrip(b'\0').decode('cp1252')
                    elif t == 'MODL':
                        rec['model'] = v.rstrip(b'\0').decode('cp1252')
                    elif t == 'INAM':
                        rec['inam'] = struct.unpack('<I', v)[0]
                    elif t == 'DATA':
                        rec['flags'] = v[0]
                        rec['type'] = v[1]
                books[key] = rec
        pos += gsize

recs = list(books.values())
def visible(t):
    t = re.sub(r'<[^>]*>', '', t)
    t = re.sub(r'\[pagebreak\]', '', t, flags=re.I)
    return t
for r in recs:
    d = r.get('DESC', '')
    r['raw_len'] = len(d)
    r['vis_len'] = len(visible(d))
    r['words'] = len(visible(d).split())

json.dump(recs, open('/home/claude/books.json', 'w'), indent=1)
print('total BOOK records', len(recs))
top = sorted(recs, key=lambda r: -r['vis_len'])[:15]
for r in top:
    print(f"{r['vis_len']:7d} vis {r['raw_len']:7d} raw {r['words']:6d} words  {r.get('FULL','')!r} [{r.get('edid')}] {r['plugin']} {r.get('model')}")
models = collections.Counter(r.get('model', '').lower() for r in recs)
print('\nmodels:', len(models))
for m, c in models.most_common():
    print(f'{c:5d}  {m}')
