"""Build the in-game menu (data/Magelight/Hearthquill) from the preview, so the game runs the preview's own page.

What changes, and only this:
  - the page's script is wrapped in hqMain(localStorage): the plugin boots it with the save's state (window.hqBoot), and
    every save() the page makes goes to the plugin (magelight.send('hq', state)), which applies it to the real game;
  - Magelight draws with Ultralight (no WebGL): the 3D cover viewer shows covers rendered from the preview instead
    (views/menu/thumbs, 9 covers x 6 dyes), and a print run starts on the real press in the world;
  - "Wait a week" goes: the market week passes in game days; browser-only lines (TEXT) are dropped;
  - fonts load from Data/Magelight/Hearthquill/fonts instead of Google Fonts.
usage: python3 tools/make_ingame.py           (needs Playwright + Chromium for the cover pictures)"""
import asyncio, base64, os, re, shutil, sys, urllib.request
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
OUT = os.path.join(ROOT, 'data', 'Magelight', 'Hearthquill')
VIEW = os.path.join(OUT, 'views', 'menu')
FONTS = os.path.join(ROOT, 'assets', 'fonts')

FONT_CSS = """<style>
@font-face{font-family:'Barlow Condensed';font-weight:400;src:url('../../fonts/BarlowCondensed-Regular.ttf')}
@font-face{font-family:'Barlow Condensed';font-weight:500;src:url('../../fonts/BarlowCondensed-Medium.ttf')}
@font-face{font-family:'Barlow Condensed';font-weight:600;src:url('../../fonts/BarlowCondensed-SemiBold.ttf')}
@font-face{font-family:'IM Fell English';font-style:normal;src:url('../../fonts/IMFellEnglish-Regular.ttf')}
@font-face{font-family:'IM Fell English';font-style:italic;src:url('../../fonts/IMFellEnglish-Italic.ttf')}
@font-face{font-family:'Cinzel';font-weight:500;src:url('../../fonts/Cinzel-Medium.ttf')}
@font-face{font-family:'Cinzel';font-weight:600;src:url('../../fonts/Cinzel-SemiBold.ttf')}
.frame img#hqCover{position:absolute;inset:26px;width:calc(100% - 52px);height:calc(100% - 52px);object-fit:contain}
</style>"""

ADAPTER = r"""<script>
// Hearthquill in game: the preview page, booted from the save by the plugin (Magelight UI).
// page -> plugin: magelight.send('hq', <state JSON>) on every save, magelight.send('ui', <JSON>) for the rest
// plugin -> page: hqBoot(state) once per page load, hqRefresh(partial state), hqTab(name)
(function(){
  const send=(k,v)=>{try{if(window.magelight)magelight.send(k,v)}catch(e){}};
  let booted=false;
  window.hqSend=send;
  window.hqBoot=function(json){
    if(booted)return;booted=true;
    hqMain({getItem:k=>k==='hq-draft'?json:null,setItem:(k,v)=>{if(k==='hq-draft')send('hq',v)},removeItem(){}});
    send('ui',JSON.stringify({booted:true}));
  };
  window.hqRefresh=function(json){const H=window.__hq;if(!H)return;Object.assign(H.state(),JSON.parse(json));H.refresh()};
  window.hqTab=function(t){if(window.__hq)window.__hq.show(t)};
})();
</script>"""

# runs at the end of hqMain, so it sees the page's own names
INJECT = r"""
;(function(){
  const send=window.hqSend;
  // covers: Ultralight has no WebGL, so the viewer shows the covers as the preview renders them
  G.thumb=(k,d)=>'thumbs/c'+k+'_d'+(d|0)+'.png';
  G.refreshStrip=()=>document.querySelectorAll('#strip img').forEach((im,k)=>im.src=G.thumb(k,state.dye));
  const big=document.createElement('img');big.id='hqCover';big.alt='';
  const gl=$('gl');if(gl)gl.replaceWith(big);const ld=$('loading');if(ld)ld.remove();
  G.setCover=(k,d)=>{big.src='thumbs/big/c'+k+'_d'+(d|0)+'.png';G.refreshStrip()};G.ok=true;
  G.setCover(state.cover,state.dye);
  // the market week passes in game days
  const wk=$('week');if(wk)wk.hidden=true;
  // a print run happens on the real press
  $('startPrint').onclick=()=>{const b=state.lib[P.book];if(!b||P.run)return;send('ui',JSON.stringify({run:{book:P.book,n:P.n}}))};
  window.__hq={state:()=>state,show,refresh(){updPurse();updateCount();renderLib();fillBind();renderPrint()}};
  window.__hq.refresh();
})();
"""


# lines that are only true in the browser
TEXT = [('<small>Browser preview: write, bind and read your own books</small>', '<small>Write, bind and read your own books</small>'),
        ("<p class=\"note\">Drag the book to turn it. Once it's bound,", "<p class=\"note\">Once it's bound,"),
        ('<p class="note">The first draft and the first three bound books are samples.</p>', '')]


def build_page():
    src = open(os.path.join(ROOT, 'preview', 'index.html'), encoding='utf-8').read()
    for a, b in TEXT:
        assert src.count(a) == 1, a
        src = src.replace(a, b)
    src = re.sub(r'<script src="https://cdnjs[^"]*three[^"]*"></script>\n?', '', src)
    src = re.sub(r'<link rel="preconnect"[^>]*>\n?', '', src)
    src = re.sub(r'<link href="https://fonts.googleapis.com[^>]*>\n?', '', src)
    src = src.replace('</head>', FONT_CSS + '\n</head>', 1)
    i = src.index('<script>'); j = src.rindex('</script>')
    body = src[i + len('<script>'):j]
    assert body.count('localStorage') == 2, 'the page reads/writes localStorage somewhere new: check the wrapper'
    k = body.rstrip().rindex('}')   # the page's script is one block { ... }: the hooks go inside it, to see its names
    assert body.lstrip().startswith('{'), 'the page script is no longer one block: check where INJECT goes'
    src = src[:i] + ADAPTER + '\n<script>\nfunction hqMain(localStorage){\n' + body[:k] + INJECT + body[k:] + '}\n</script>' + src[j + len('</script>'):]
    os.makedirs(VIEW, exist_ok=True)
    open(os.path.join(VIEW, 'index.html'), 'w', encoding='utf-8').write(src)


def build_fonts():
    d = os.path.join(OUT, 'fonts'); os.makedirs(d, exist_ok=True)
    for f in os.listdir(FONTS): shutil.copy(os.path.join(FONTS, f), d)


async def build_thumbs():
    from playwright.async_api import async_playwright
    three = open(os.path.join(ROOT, 'tools', 'three.min.js'), 'rb').read()
    td = os.path.join(VIEW, 'thumbs'); os.makedirs(td, exist_ok=True)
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
    build_page(); build_fonts(); asyncio.run(build_thumbs())
    print('built', os.path.relpath(VIEW, ROOT))
