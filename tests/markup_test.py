"""The native editor's Parse+Serialize vs the preview's load()+serialize() (run in Chromium), on the same markup."""
import asyncio, os, subprocess, sys, tempfile
from playwright.async_api import async_playwright
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
html = open(os.path.join(ROOT, 'preview', 'index.html'), encoding='utf-8').read()
i = html.index('const SAMPLE=`') + len('const SAMPLE=`'); SAMPLE = html[i:html.index('`', i)]
CASES = [SAMPLE, '', 'Plain line', 'one\ntwo\n\nfour',
         "<font size='32'>Chapter Two</font>\nBody <b>bold</b> and <i>italic</i> and <b><i>both</i></b>.",
         "<p align='center'>Centred line</p>\n<p align='center'><font size='32'>Centred heading</font></p>",
         "<p align='center'>\nMulti\nline centre\n</p>\nafter", "before [pagebreak] after", "a\n[pagebreak]\n[pagebreak]\nb",
         "<font size='20'>small font is not a heading</font>", "<u>underline dropped</u> <br> tags <br/> dropped",
         "unclosed <b>bold to the end", "nested <b>bold <i>both</i> bold</b> plain", "  spaced   out  ", "Café — dash"]

async def browser():
    async with async_playwright() as p:
        b = await p.chromium.launch(args=['--allow-file-access-from-files']); pg = await b.new_page()
        await pg.route('**/*', lambda r: r.abort() if r.request.url.startswith('http') else r.continue_())
        await pg.goto('file://' + os.path.abspath(os.path.join(ROOT, 'preview', 'index.html')))
        out = await pg.evaluate("cs=>cs.map(c=>{load(c);return serialize()})", CASES)
        await b.close(); return out

web = asyncio.run(browser())
with tempfile.NamedTemporaryFile('w', delete=False, encoding='utf-8') as f:
    for c in CASES: f.write(c.replace('\n', '\\n') + '\n')
nat = subprocess.run([sys.argv[1], 'roundtrip', f.name], capture_output=True, text=True, encoding='utf-8', check=True).stdout.split('\n')
same = 0
for c, w, n in zip(CASES, web, nat):
    n = n.replace('\\n', '\n'); ok = w == n; same += ok
    if not ok: print('DIFF for', repr(c[:60]), '\n  preview:', repr(w[:200]), '\n  native: ', repr(n[:200]))
print(f'{same}/{len(CASES)} identical')
sys.exit(0 if same == len(CASES) else 1)
