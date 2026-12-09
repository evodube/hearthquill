"""The in-game menu page (data/Magelight/Hearthquill/views/menu) rendered headless at 1920x1080 over a dark game-like
backdrop, every tab, with a sample save. Needs the page's fonts/ and covers/ copied in (the build does that).
usage: python3 tools/menu_shot.py <out dir>"""
import asyncio, json, os, sys
from playwright.async_api import async_playwright

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
PAGE = os.path.join(ROOT, 'data', 'Magelight', 'Hearthquill', 'views', 'menu', 'index.html')
TEXT = ("<p align='center'><font size='32'>The Old Kingdom</font></p>\nIn the days before the Empire, the old kingdom stood among the pines. "
        "Its people were farmers and hunters, and their songs were of the snow and the long nights.\n" * 30)
STATE = {
    "title": "The Old Kingdom", "author": "Dan", "text": TEXT, "cover": 3, "dye": 1, "gold": 2340, "press": True, "xp": 47,
    "inv": {"paper": 6, "ink": 2, "charcoal": 9, "strips": 4, "leather": 1},
    "drafts": [{"id": "d1", "title": "The Old Kingdom", "author": "Dan", "text": TEXT, "saved": 1765300000000},
               {"id": "d2", "title": "Notes on Dwemer Pipes", "author": "Dan", "text": "Pipes. " * 40, "saved": 1765300000000}],
    "cur": "d1",
    "lib": [{"title": "Old Kingdom", "author": "Dan", "cover": 0, "dye": 0, "text": TEXT},
            {"title": "A Song of Snow", "author": "Dan", "cover": 5, "dye": 3, "text": TEXT[:3000]},
            {"title": "Whiterun Ledger", "author": "Belethor", "cover": 4, "dye": 1, "text": TEXT[:1200]}],
    "stock": [{"book": 0, "grade": "Good", "n": 3}, {"book": 1, "grade": "Fine", "n": 1}, {"book": 2, "grade": "Smudged", "n": 2}],
    "sold": {"Old Kingdom": 4}, "everSold": {}, "titleRep": {"Old Kingdom": 12.6, "A Song of Snow": 25},
    "readers": [{"n": 2}],
}
META = {"lib": [{"eff": 5200, "craft": .92}, {"eff": 1800, "craft": .66}, {"eff": 300, "craft": .15}],
        "meshes": [[f"Hearthquill\\Covers\\c{c}_{d}.nif" for d in range(6)] for c in range(9)],
        "items": {}, "key": {"dik": 64, "name": "F6"}, "vols": [.5, .7, .8, .8], "defs": [.5, .7, .8, .8], "lang": "english", "ntr": 0, "result": ""}


async def main(out):
    os.makedirs(out, exist_ok=True)
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path='/usr/bin/google-chrome', args=['--allow-file-access-from-files'])
        pg = await b.new_page(viewport={'width': 1920, 'height': 1080})
        errs = []
        pg.on('pageerror', lambda e: errs.append(str(e)))
        pg.on('console', lambda m: errs.append('console: ' + m.text) if m.type == 'error' else None)
        await pg.goto('file://' + os.path.abspath(PAGE))
        await pg.add_style_tag(content='html{background:url("covers/big/c2_d0.png") center/cover, #2a2420} body{background:linear-gradient(rgba(40,34,30,.85),rgba(20,16,14,.9))}')
        await pg.evaluate(f'hqMeta({json.dumps(json.dumps(META))}); hqBoot({json.dumps(json.dumps(STATE))}); hqOpen("desk")')
        await pg.wait_for_timeout(600)
        for tab in ['desk', 'prev', 'bind', 'lib', 'print', 'set']:
            await pg.evaluate(f'hqOpen("{tab}")')
            if tab == 'bind':
                await pg.evaluate('hqCraft({"craft":.92,"eff":5200})')
            await pg.wait_for_timeout(400)
            await pg.screenshot(path=os.path.join(out, f'{tab}.png'))
        # the reader and a print result
        await pg.evaluate('hqOpen("lib")'); await pg.click('[data-act=read]'); await pg.wait_for_timeout(500)
        await pg.screenshot(path=os.path.join(out, 'read.png'))
        await pg.keyboard.press('Escape')
        await pg.evaluate('hqMeta({result:"Good: 5 copies of \\"Old Kingdom\\"\\nInk 82, Paper 90, Press 74, Binding 88. Average 84.\\nCopies are in your pack."}); hqOpen("print")')
        await pg.wait_for_timeout(300)
        await pg.screenshot(path=os.path.join(out, 'print_result.png'))
        print('\n'.join(errs) or 'no errors')
        await b.close()

asyncio.run(main(sys.argv[1] if len(sys.argv) > 1 else '/tmp/shots'))
