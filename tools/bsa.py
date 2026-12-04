import struct, sys

def read_bsa(path):
    f = open(path, 'rb')
    hdr = f.read(36)
    magic, ver, foff, aflags, fcount, filecount, tfoldlen, tfilelen, fileflags = struct.unpack('<4sIIIIIIII', hdr)
    assert magic == b'BSA\0', magic
    f.seek(foff)
    folders = []
    for _ in range(fcount):
        if ver == 105:
            h, cnt, _u, off = struct.unpack('<QIIQ', f.read(24))
        else:
            h, cnt, off = struct.unpack('<QII', f.read(16))
        folders.append(cnt)
    entries = []
    for cnt in folders:
        name = ''
        if aflags & 1:
            n = f.read(1)[0]
            name = f.read(n)[:-1].decode('cp1252')
        for _ in range(cnt):
            h, size, off = struct.unpack('<QII', f.read(16))
            entries.append([name, None, size, off])
    if aflags & 2:
        names = f.read(tfilelen).split(b'\0')
        for e, n in zip(entries, names):
            e[1] = n.decode('cp1252')
    return f, aflags, entries

def extract(f, aflags, e):
    folder, name, size, off = e
    compressed = bool(aflags & 4) ^ bool(size & 0x40000000)
    size &= 0x3FFFFFFF
    f.seek(off)
    data = f.read(size)
    if aflags & 0x100:
        n = data[0]
        data = data[1 + n:]
    if compressed:
        raise RuntimeError('compressed: ' + folder + '\\' + name)
    return data

if __name__ == '__main__':
    f, fl, es = read_bsa(sys.argv[1])
    print('flags', hex(fl), len(es))
    for e in es:
        if 'strings' in e[0].lower():
            print(e[0], e[1], hex(e[2]))
