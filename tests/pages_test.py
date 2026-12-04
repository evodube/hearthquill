"""Native pagination (src/Book.cpp, ImGui font metrics) vs the preview's paginate() (browser layout), same books.
usage: python3 tests/pages_test.py <pagetest binary built from tests/pagetest.cpp>"""
import asyncio, json, os, subprocess, sys, tempfile
from playwright.async_api import async_playwright
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
FONTS = os.path.join(ROOT, 'assets', 'fonts')

def books(page_samples):
    import random
    r = random.Random(7)
    words = "the road from whiterun to riverwood bends twice before the river and the guards say a dragon was seen over the hills last night while bards sing of old kings".split()
    out = list(page_samples)
    for n in (60, 300, 900, 2500, 6000, 12000):
        paras = []
        while sum(len(p) for p in paras) < n:
            paras.append(' '.join(r.choice(words) for _ in range(r.randint(8, 70))).capitalize() + '.')
        t = '\n'.join(paras)
        out.append({'title': f'Test {n}', 'author': 'Dan', 'text': t})
        out.append({'title': f'Styled {n}', 'author': 'Dan', 'text': "<p align='center'><font size='32'>Chapter One</font></p>\n" + t.replace('. ', '. <b>Note</b> ', 3) + '\n[pagebreak]\n<i>The end.</i>'})
    return out

async def browser(bks):
    async with async_playwright() as p:
        b = await p.chromium.launch(args=['--allow-file-access-from-files'])
        pg = await b.new_page()
        await pg.route('**/*', lambda r: r.abort() if 'fonts.g' not in r.request.url and r.request.url.startswith('http') else r.continue_())
        await pg.goto('file://' + os.path.abspath(os.path.join(ROOT, 'preview', 'index.html')))
        # the page's own fonts, from the same files the game uses
        await pg.add_style_tag(content=f"@font-face{{font-family:'IM Fell English';font-style:normal;src:url('file://{FONTS}/IMFellEnglish-Regular.ttf')}}@font-face{{font-family:'IM Fell English';font-style:italic;src:url('file://{FONTS}/IMFellEnglish-Italic.ttf')}}")
        await pg.evaluate("document.fonts.ready"); await pg.wait_for_timeout(800)
        res = await pg.evaluate("bks=>bks.map(b=>paginate(tokenize(b.text,b.title,b.author)).length)", bks)
        await b.close(); return res

def main():
    samples = []   # the preview's own sample draft
    html = open(os.path.join(ROOT, 'preview', 'index.html'), encoding='utf-8').read()
    i = html.index('const SAMPLE=`') + len('const SAMPLE=`'); samples.append({'title': "A Courier's Guide to the Roads", 'author': 'Dragonborn', 'text': html[i:html.index('`', i)]})
    bks = books(samples)
    web = asyncio.run(browser(bks))
    with tempfile.NamedTemporaryFile('w', delete=False, suffix='.tsv') as f:
        for b in bks: f.write(b['title'] + '\t' + b['author'] + '\t' + b['text'].replace('\n', '\\n') + '\n')
    nat = [int(x) for x in subprocess.run([sys.argv[1], os.path.join(FONTS, 'IMFellEnglish-Regular.ttf'), os.path.join(FONTS, 'IMFellEnglish-Italic.ttf'), f.name], capture_output=True, text=True, check=True).stdout.split()]
    same = 0
    for b, w, n in zip(bks, web, nat):
        print(f"{b['title'][:32]:32} {len(b['text']):6} chars  browser {w:3}  native {n:3}  {'same' if w == n else 'off by %+d' % (n - w)}")
        same += w == n
    print(f'{same}/{len(bks)} identical')

main()
