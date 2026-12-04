"""The preview's own dyeTex pixel code (lifted from preview/index.html, run in Chromium) vs art/covers.py dye()."""
import asyncio,base64,io,os,re,sys
import numpy as np
from PIL import Image
H=os.path.dirname(os.path.abspath(__file__));sys.path.insert(0,os.path.join(H,'..','art'))
from covers import dye,DYES
from playwright.async_api import async_playwright
html=open(os.path.join(H,'..','preview','index.html'),encoding='utf-8').read()
body=re.search(r"(const lin=v=>.*?)cx\.putImageData\(id,0,0\);",html,re.S).group(1)
JS="""async ([src,dc])=>{const im=new Image();im.src=src;await im.decode();const cv=document.createElement('canvas');cv.width=im.width;cv.height=im.height;
const cx=cv.getContext('2d');cx.drawImage(im,0,0);const id=cx.getImageData(0,0,cv.width,cv.height),px=id.data;const DYES=[{c:null},{c:dc}];const d=1;
"""+body+"""return Array.from(px)}"""
async def main():
    img=Image.open(os.path.join(H,'..','preview','assets','largebook03.jpg')).convert('RGB').resize((256,256))
    buf=io.BytesIO();img.save(buf,'PNG');src='data:image/png;base64,'+base64.b64encode(buf.getvalue()).decode()
    a=np.asarray(img)
    async with async_playwright() as p:
        b=await p.chromium.launch();pg=await b.new_page();worst=0
        for name,c in DYES:
            js=np.array(await pg.evaluate(JS,[src,list(c)]),dtype=np.int16).reshape(256,256,4)[...,:3]
            py=dye(a,c).astype(np.int16);diff=np.abs(js-py);worst=max(worst,int(diff.max()))
            print(name,'max diff',int(diff.max()),'pixels off',int((diff>0).sum()))
        await b.close()
    sys.exit(0 if worst<=1 else 1)
asyncio.run(main())
