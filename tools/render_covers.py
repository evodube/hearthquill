"""Pictures of the 9 covers x 6 colours as the preview renders them, for the menu's cover picker and library
(data/SKSE/Plugins/Hearthquill/Covers: c<k>_d<d>.png at 200x250, big/ at 600x750), and the menu's fonts
(assets/fonts -> data/SKSE/Plugins/Hearthquill/Fonts).
usage: python3 tools/render_covers.py           (needs Playwright + Chromium)"""
import asyncio, base64, os, shutil
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
OUT = os.path.join(ROOT, 'data', 'SKSE', 'Plugins', 'Hearthquill')
COVERS = os.path.join(OUT, 'Covers')
FONTS = os.path.join(ROOT, 'assets', 'fonts')


def build_fonts():
    d = os.path.join(OUT, 'Fonts'); os.makedirs(d, exist_ok=True)
    for f in os.listdir(FONTS): shutil.copy(os.path.join(FONTS, f), d)


async def build_thumbs():
    from playwright.async_api import async_playwright
    three = open(os.path.join(ROOT, 'tools', 'three.min.js'), 'rb').read()
    td = COVERS; os.makedirs(td, exist_ok=True)
    async with async_playwright() as p:
        b = await p.chromium.launch(args=['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--allow-file-access-from-files'])
        pg = await b.new_page(viewport={'width': 1100, 'height': 800})
        async def route(r):
            u = r.request.url
            if 'three.min.js' in u: await r.fulfill(body=three, content_type='application/javascript')
            elif u.startswith('http'): await r.abort()
            else: await r.continue_()
        await pg.route('**/*', route)
        page = open(os.path.join(ROOT, 'preview', 'index.html'), encoding='utf-8').read()
        a = 'const G={ok:false,run:false,start(){},stop(){}};'
        assert page.count(a) == 1
        tmp = os.path.join(ROOT, 'preview', '_thumbs.html')
        b1 = "const key=k+'|'+(d|0);"; b2 = 'R.setSize(200,250,false)'
        assert page.count(b1) == 1 and page.count(b2) == 1
        page = page.replace(b1, "const key=k+'|'+(d|0)+'|'+(window.__TS||[200])[0];").replace(b2, 'R.setSize(...(window.__TS||[200,250]),false)')
        open(tmp, 'w', encoding='utf-8').write(page.replace(a, a + 'window.__G=G;'))
        try:
            await pg.goto('file://' + os.path.abspath(tmp))
            await pg.click('nav button[data-v=bind]')
            await pg.wait_for_function('window.__G && __G.ok', timeout=120000)
        finally:
            os.remove(tmp)
        for size, folder in (([200, 250], td), ([800, 1000], os.path.join(td, 'big'))):
            os.makedirs(folder, exist_ok=True)
            await pg.evaluate('s=>window.__TS=s', size)
            for k in range(9):
                for d in range(6):
                    url = await pg.evaluate('([k,d])=>__G.thumb(k,d)', [k, d])
                    open(os.path.join(folder, f'c{k}_d{d}.png'), 'wb').write(base64.b64decode(url.split(',')[1]))
        await b.close()
    # the large ones: 600x750, 8-bit palette with alpha (29 MB -> 2.5 MB, no visible loss at this size)
    from PIL import Image
    for f in os.listdir(os.path.join(td, 'big')):
        p = os.path.join(td, 'big', f)
        Image.open(p).convert('RGBA').resize((600, 750), Image.LANCZOS).quantize(256, method=Image.FASTOCTREE, dither=Image.FLOYDSTEINBERG).save(p, optimize=True)


if __name__ == '__main__':
    build_fonts(); asyncio.run(build_thumbs())
    print('built', os.path.relpath(OUT, ROOT))
