"""The in-game menu page (data/Magelight/Hearthquill/views/menu) the way Magelight runs it: no WebGL, a stand-in
`magelight` that records what the page sends, booted as the plugin boots it (hqBoot with a new save's state).
Then plays it: write, bind, buy the press and materials, start a run, open again with hqRefresh."""
import asyncio, json, os, sys
from playwright.async_api import async_playwright
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
PAGE = os.path.abspath(os.path.join(ROOT, 'data', 'Magelight', 'Hearthquill', 'views', 'menu', 'index.html'))
SHOTS = sys.argv[1] if len(sys.argv) > 1 else None

NEW_SAVE = {"title": "", "author": "Dan", "text": "", "cover": 0, "dye": 0, "lib": [], "drafts": [], "cur": None, "stock": [],
            "xp": 0, "sold": {}, "everSold": {}, "gold": 2300, "inv": {"paper": 0, "ink": 0, "charcoal": 0, "strips": 0, "leather": 0},
            "press": False}
TEXT = ("The road from Whiterun to Riverwood bends twice before the river. " * 12).strip()


async def main():
    fails = []
    def check(ok, what):
        print(('ok   ' if ok else 'FAIL ') + what)
        if not ok: fails.append(what)
    async with async_playwright() as p:
        b = await p.chromium.launch(args=['--allow-file-access-from-files', '--disable-webgl', '--disable-3d-apis'])
        pg = await b.new_page(viewport={'width': 1280, 'height': 800})
        errs = []
        pg.on('pageerror', lambda e: errs.append(str(e)))
        await pg.route('**/*', lambda r: r.abort() if r.request.url.startswith('http') else r.continue_())
        await pg.add_init_script("window.__sent=[];window.magelight={send:(k,v)=>window.__sent.push([k,v])};")
        await pg.goto('file://' + PAGE)
        await pg.wait_for_timeout(500)
        check(await pg.evaluate('typeof hqBoot') == 'function' and await pg.evaluate('typeof THREE') == 'undefined', 'page loads without three.js and waits for hqBoot')
        await pg.evaluate('s=>hqBoot(s)', json.dumps(NEW_SAVE))
        await pg.wait_for_timeout(500)
        sent = await pg.evaluate('__sent')
        check(any(k == 'ui' and 'booted' in v for k, v in sent), 'boot reported to the plugin')
        check(await pg.evaluate("document.querySelector('#hqCover').src.includes('thumbs/big/c0_d0.png')"), 'cover viewer shows the pre-rendered cover')
        check(await pg.evaluate("[...document.querySelectorAll('#strip img')].every(i=>i.src.includes('thumbs/c'))"), 'cover strip uses the pre-rendered pictures')
        check(await pg.evaluate("document.getElementById('week').hidden"), '"Wait a week" hidden (game days instead)')
        check((await pg.text_content('#goldTxt')).strip().startswith('2,300'), 'purse shows the real gold')
        # write a book
        await pg.evaluate('hqTab("desk")')
        await pg.fill('#title', 'Roads of the Hold')
        await pg.click('#text'); await pg.keyboard.type(TEXT, delay=0)
        await pg.evaluate('hqTab("bind")')
        if SHOTS: await pg.screenshot(path=os.path.join(SHOTS, 'ig_bind.png'))
        await pg.click('#strip [data-k="3"]')
        await pg.click('#dyes [data-k="1"]')
        print('     cover now:', await pg.evaluate("document.querySelector('#hqCover').src.split('/').slice(-2).join('/')"), await pg.evaluate("__hq.state().cover+','+__hq.state().dye"))
        check(await pg.evaluate("document.querySelector('#hqCover').src.includes('thumbs/big/c3_d1.png')"), 'picking cover 4 + Oxblood shows that picture')
        print('     bind button disabled:', await pg.evaluate("document.getElementById('bindBtn').disabled"), await pg.text_content('#bindWarn'), 'text chars', await pg.evaluate("__hq.state().text.length"))
        await pg.click('#bindBtn')
        await pg.wait_for_timeout(300)
        last = json.loads([v for k, v in await pg.evaluate('__sent') if k == 'hq'][-1])
        check(len(last['lib']) == 1 and last['lib'][0]['title'] == 'Roads of the Hold' and last['lib'][0]['cover'] == 3 and last['lib'][0]['dye'] == 1,
              'binding sends the new book (title, cover, dye) to the plugin')
        # print tab: buy the press, then the materials
        await pg.evaluate('hqTab("print")')
        await pg.click('#buyPress'); await pg.wait_for_timeout(200)
        last = json.loads([v for k, v in await pg.evaluate('__sent') if k == 'hq'][-1])
        check(last['press'] is True and last['gold'] == 1300, 'buying the press: press on, 1,000g spent')
        while (bt := await pg.query_selector('#mats button')): await bt.click()
        last = json.loads([v for k, v in await pg.evaluate('__sent') if k == 'hq'][-1])
        check(all(last['inv'][k] > 0 for k in ('paper', 'ink', 'charcoal', 'strips', 'leather')) and last['gold'] < 1300,
              'buying materials: items up, gold down (%dg left)' % last['gold'])
        if SHOTS: await pg.screenshot(path=os.path.join(SHOTS, 'ig_print.png'))
        await pg.click('#startPrint')
        runs = [json.loads(v) for k, v in await pg.evaluate('__sent') if k == 'ui' and 'run' in v]
        check(runs and runs[-1]['run']['book'] == 0, 'starting a run hands it to the plugin (real press)')
        # open again later: the plugin refreshes gold, materials and the week's sales
        await pg.evaluate('s=>hqRefresh(s)', json.dumps({"gold": 999, "inv": {"paper": 9, "ink": 9, "charcoal": 9, "strips": 9, "leather": 9}, "press": True, "sold": {}}))
        check((await pg.text_content('#goldTxt')).strip().startswith('999'), 'hqRefresh updates the purse')
        await pg.evaluate('hqTab("lib")')
        if SHOTS: await pg.screenshot(path=os.path.join(SHOTS, 'ig_lib.png'))
        check(await pg.evaluate("[...document.querySelectorAll('#shelf img')].some(i=>i.src.includes('thumbs/c3_d1.png'))"), 'library shows the bound book with its cover and dye')
        check(not errs, 'no page errors' + ('' if not errs else ': ' + '; '.join(errs[:3])))
        await b.close()
    sys.exit(1 if fails else 0)

asyncio.run(main())
