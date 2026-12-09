"""Every text a player reads, into the translation template.

Scans src/ for T("..."), F("..."), hq::tr::F("...") and N_("...") (adjacent literals joined, C escapes decoded) and
writes data/SKSE/Plugins/Hearthquill/Translations/Hearthquill_english.po. Copy it to Hearthquill_<language>.po
(the game's sLanguage: french, german, italian, spanish, polish, russian, japanese, chinese...) and fill in each msgstr.
usage: python3 tools/gen_po.py"""
import os, re, glob

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
OUT = os.path.join(ROOT, 'data', 'SKSE', 'Plugins', 'Hearthquill', 'Translations', 'Hearthquill_english.po')
LIT = r'"(?:[^"\\]|\\.)*"'
CALL = re.compile(r'(?<![A-Za-z0-9_])(?:T|F|N_|hq::tr::F)\(\s*((?:%s\s*)+)' % LIT)
# the Magelight page's script: t(), tf(), N()
JSCALL = re.compile(r'(?<![A-Za-z0-9_.])(?:t|tf|N)\(\s*(%s)' % LIT)
PAGE = os.path.join(ROOT, 'data', 'Magelight', 'Hearthquill', 'views', 'menu', 'menu.js')


def decode(lits):
    b = bytearray()
    for lit in re.findall(LIT, lits):
        s = lit[1:-1]; i = 0
        while i < len(s):
            c = s[i]
            if c == '\\':
                n = s[i + 1]
                if n == 'u':
                    b += chr(int(s[i + 2:i + 6], 16)).encode('utf-8'); i += 6; continue
                if n == 'x':
                    m = re.match(r'[0-9A-Fa-f]{1,2}', s[i + 2:]); b.append(int(m.group(0), 16)); i += 2 + len(m.group(0)); continue
                b += {'n': b'\n', 't': b'\t', '"': b'"', '\\': b'\\', "'": b"'"}.get(n, n.encode()); i += 2; continue
            b += c.encode('utf-8'); i += 1
    return b.decode('utf-8')


def po(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n').replace('\t', '\\t') + '"'


def main():
    seen = {}
    for p in sorted(glob.glob(os.path.join(ROOT, 'src', '**', '*.*'), recursive=True)):
        if not p.endswith(('.cpp', '.h')) or p.endswith('Tr.h'): continue
        src = open(p, encoding='utf-8').read()
        for m in CALL.finditer(src):
            text = decode(m.group(1))
            if not re.search(r'[A-Za-z]{2,}', text): continue
            line = src.count('\n', 0, m.start()) + 1
            seen.setdefault(text, []).append(f'{os.path.relpath(p, ROOT)}:{line}')
    src = open(PAGE, encoding='utf-8').read()
    for m in JSCALL.finditer(src):
        text = decode(m.group(1))
        if not re.search(r'[A-Za-z]{2,}', text): continue
        line = src.count('\n', 0, m.start()) + 1
        seen.setdefault(text, []).append(f'{os.path.relpath(PAGE, ROOT)}:{line}')
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, 'w', encoding='utf-8', newline='\n') as f:
        f.write('# Hearthquill translation template (English).\n'
                '# Copy this file to Hearthquill_<language>.po, where <language> is the game\'s language setting\n'
                '# (sLanguage in Skyrim.ini: french, german, italian, spanish, polish, russian, japanese, chinese...),\n'
                '# and write each translation in msgstr. Leave a msgstr empty to keep the English.\n'
                '# Keep %s, %d, %lld and %% exactly as they are, in the same order. <b>...</b> marks bold.\n'
                '# Save as UTF-8. The menu fonts have the Latin letters of Western and Central European languages;\n# Cyrillic, Greek or Asian scripts would need a font with those letters added.\n\n'
                'msgid ""\nmsgstr ""\n"Content-Type: text/plain; charset=UTF-8\\n"\n\n')
        for text, where in seen.items():
            f.write(f'#: {" ".join(where[:3])}\nmsgid {po(text)}\nmsgstr ""\n\n')
    print(OUT, len(seen), 'texts')


if __name__ == '__main__':
    main()
