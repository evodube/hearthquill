import asyncio
from playwright.async_api import async_playwright
THREE=open('/home/claude/vendor/three.min.js','rb').read()+b";(function(){const _R=THREE.WebGLRenderer;THREE.WebGLRenderer=function(o){const r=new _R(o);r.shadowMap.enabled=false;Object.defineProperty(r.shadowMap,'enabled',{get(){return false},set(){}});r.setPixelRatio=function(){};return r}})();"

DUMPJS=r"""(what)=>{const P=window.__press;const toS=v=>[v.x,-v.z,v.y];
 const geo=(o,inv)=>{o.updateMatrixWorld(true);const M=new THREE.Matrix4().multiplyMatrices(inv,o.matrixWorld),NM=new THREE.Matrix3().getNormalMatrix(M);
  let g=o.geometry;const groups=g.groups&&g.groups.length?g.groups:[{start:0,count:g.index?g.index.count:g.attributes.position.count,materialIndex:0}];const out=[];
  for(const gr of groups){const idx=g.index?Array.from(g.index.array.slice(gr.start,gr.start+gr.count)):Array.from({length:gr.count},(_,k)=>gr.start+k);
   const pa=g.attributes.position,na=g.attributes.normal,ua=g.attributes.uv;const p=[],n=[],uv=[];const v=new THREE.Vector3();
   for(const i of idx){v.fromBufferAttribute(pa,i).applyMatrix4(M);p.push(...toS(v));if(na){v.fromBufferAttribute(na,i).applyMatrix3(NM).normalize();n.push(...toS(v))}else n.push(0,0,1);uv.push(ua?ua.getX(i):0,ua?ua.getY(i):0)}
   out.push({p,n,uv,mi:gr.materialIndex})}return out};
 const invOf=pos=>new THREE.Matrix4().makeTranslation(-pos.x,-pos.y,-pos.z);
 const img=t=>t&&t.image&&t.image.toDataURL?t.image.toDataURL('image/png'):null;
 if(what==='block'){const b=P.block,inv=invOf(b.position);const m=Array.isArray(b.material)?b.material:[b.material];
  return{block:geo(b,inv),top:img(m[2].map),edge:img(m[0].map),marks:P.marks.map(k=>geo(k,inv)[0])}}
 if(what==='stitches'){const inv=invOf(P.block.position);return P.stitches.map(s=>{const o=[];s.traverse(q=>{if(q.isMesh)o.push(...geo(q,inv))});return o})}
 if(what==='hide'){const h=P.hide.mesh;return{hide:geo(h,invOf(h.position)),tex:img(h.material.map)}}
 if(what==='rig'){const r=P.rig;r.updateMatrixWorld(true);const inv=new THREE.Matrix4().copy(r.matrixWorld).invert();const res={};
  const back=r.children.find(c=>c.isMesh),sp=r.children.find(c=>c.isGroup),fr=sp.children.find(c=>c.isGroup),spM=sp.children.find(c=>c.isMesh),frM=fr.children.find(c=>c.isMesh);
  const loc=g=>{g.updateMatrixWorld(true);return new THREE.Matrix4().copy(g.matrixWorld).invert()};
  return{back:geo(back,inv),spine:geo(spM,loc(sp)),front:geo(frM,loc(fr)),spinePos:toS(sp.position),frontPos:toS(fr.position),tex:img(back.material.map)}}
 if(what==='pasted'){const r=P.rig;const m=r.children.find(c=>c.isMesh).material.map;return img(m)}
}"""
import json
DUMPS={}
async def dump(pg,what): DUMPS[what]=await pg.evaluate(DUMPJS,what)
async def main():
    async with async_playwright() as p:
        b=await p.chromium.launch(args=['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader','--ignore-gpu-blocklist','--allow-file-access-from-files'])
        pg=await b.new_page(viewport={'width':760,'height':700})
        logs=[]
        pg.on('pageerror',lambda e:logs.append('ERR '+str(e)))
        pg.on('console',lambda m:logs.append(m.type+' '+m.text) if m.type in('error','warning') else None)
        async def route(r):
            u=r.request.url
            if 'three.min.js' in u: await r.fulfill(body=THREE,content_type='application/javascript')
            elif u.startswith('http'): await r.abort()
            else: await r.continue_()
        await pg.route('**/*',route)
        await pg.goto('file:///home/claude/hearthquill/preview/dumpb.html'); await pg.wait_for_timeout(1500)
        await pg.click('nav button[data-v=print]'); await pg.wait_for_timeout(300)
        await pg.click('#buyPress'); await pg.wait_for_timeout(7000)
        print('webgl ok?', await pg.evaluate("!document.getElementById('press3').hidden"), await pg.text_content('#p3load'))
        await pg.select_option('#pBook','1')
        for bt in await pg.query_selector_all('#mats button'): await bt.click()
        c=await pg.query_selector('#press3'); bb=await c.bounding_box()
        await c.screenshot(path='/home/claude/t_idle.png')
        await pg.click('#startPrint'); await pg.wait_for_timeout(2200)
        await c.screenshot(path='/home/claude/t_ink0.png')
        bb=await c.bounding_box();cx,cy,w,h=bb['x'],bb['y'],bb['width'],bb['height'];print('bb',bb)
        for lane in (0.36,0.64):
            x=cx+w*lane
            await pg.mouse.move(x,cy+h*0.25);await pg.mouse.down()
            for rep in range(2):
                for j in range(10): await pg.mouse.move(x,cy+h*(0.25+0.65*j/10),steps=1)
                for j in range(10): await pg.mouse.move(x,cy+h*(0.9-0.65*j/10),steps=1)
            await pg.mouse.up()
        await c.screenshot(path='/home/claude/t_ink1.png')
        print('cov',await pg.text_content('#p3label'));await pg.keyboard.press('Enter'); await pg.wait_for_timeout(4000)
        await c.screenshot(path='/home/claude/t_paper.png')
        sy=float(open('/tmp/dir').read()) if False else 1
        (sa,fb)=await pg.evaluate("window.__sheet()");print('sheet',sa,'forme',fb)
        await pg.mouse.move(cx+sa[0],cy+sa[1]);await pg.mouse.down()
        await pg.mouse.move(cx+fb[0],cy+fb[1],steps=10)
        await c.screenshot(path='/home/claude/t_paperdrag.png')
        await pg.mouse.up();await pg.wait_for_timeout(300);print('after drop',await pg.text_content('#p3label'))
        await pg.wait_for_timeout(2500); await c.screenshot(path='/home/claude/t_fold.png')
        await pg.wait_for_timeout(8000); await c.screenshot(path='/home/claude/t_pull0.png');print('step',await pg.text_content('#stepTitle'),await pg.text_content('#p3label'))
        x0=cx+w*.3;await pg.mouse.move(x0,cy+h/2);await pg.mouse.down()
        for j in range(1,9): await pg.mouse.move(x0+w*.45*.73*j/8,cy+h/2,steps=1)
        await pg.wait_for_timeout(1200);await c.screenshot(path='/home/claude/t_pull1.png')
        await pg.mouse.up()
        await pg.wait_for_timeout(5000);print('after pull1',await pg.text_content('#p3label'))
        x0=cx+w*.3;await pg.mouse.move(x0,cy+h/2);await pg.mouse.down()
        for j in range(1,9): await pg.mouse.move(x0+w*.45*.73*j/8,cy+h/2,steps=1)
        await pg.wait_for_timeout(1200);print("g",await pg.text_content("#p3label"))
        await pg.mouse.up(); await pg.wait_for_timeout(4000)
        await c.screenshot(path='/home/claude/t_out.png')
        await pg.wait_for_timeout(8000); await c.screenshot(path='/home/claude/t_bind.png');print('step',await pg.text_content('#stepTitle'));await dump(pg,'block')
        # sew: click each station; find its screen position from the page
        for k in range(10):
            if k==5: await c.screenshot(path='/home/claude/t_punched.png')
            xy=await pg.evaluate("window.__mark&&window.__mark()")
            if xy: await pg.mouse.click(cx+xy[0],cy+xy[1])
            else: await pg.keyboard.press('Space')
            if k==9: await c.screenshot(path='/home/claude/t_tied.png')
            await pg.wait_for_timeout(400)
        print('after sew',await pg.text_content('#p3label'));await dump(pg,'stitches')
        await pg.wait_for_timeout(2500); await c.screenshot(path='/home/claude/t_cut0.png');await dump(pg,'hide')
        pts=await pg.evaluate("window.__outline()")
        await pg.mouse.move(cx+pts[0][0],cy+pts[0][1]);await pg.mouse.down()
        for qi,q in enumerate(pts[1:]+[pts[0],pts[1]]):
            await pg.mouse.move(cx+q[0],cy+q[1],steps=14)
            if qi==1: await c.screenshot(path='/home/claude/t_cutmid.png')
            if qi==2: await c.screenshot(path='/home/claude/t_cutmid2.png')
        await c.screenshot(path='/home/claude/t_cut1.png');await pg.mouse.up()
        print('after cut',await pg.text_content('#p3label'))
        await pg.wait_for_timeout(2500); await c.screenshot(path='/home/claude/t_glue0.png');await dump(pg,'rig')
        g=await pg.evaluate("window.__glue()")
        await pg.mouse.move(cx+g[0][0],cy+g[0][1]);await pg.mouse.down()
        for qi,q in enumerate(g[1:]):
            await pg.mouse.move(cx+q[0],cy+q[1],steps=2)
            if qi==40: await c.screenshot(path='/home/claude/t_gluemid.png')
        await pg.mouse.up();print('after glue',await pg.text_content('#p3label'));await dump(pg,'pasted');json.dump(DUMPS,open('/home/claude/hearthquill/art/binding.json','w'))
        await pg.wait_for_timeout(1500);await c.screenshot(path='/home/claude/t_place0.png')
        bb2=await pg.evaluate("window.__book()");print('book',bb2)
        await pg.mouse.move(cx+bb2[0][0],cy+bb2[0][1]);await pg.mouse.down();await pg.mouse.move(cx+bb2[1][0],cy+bb2[1][1],steps=10);await pg.mouse.up()
        print('after place',await pg.text_content('#p3label'))
        f=await pg.evaluate("window.__fold()")
        await pg.mouse.move(cx+f[0][0],cy+f[0][1]);await pg.mouse.down()
        for j in range(1,13):
            await pg.mouse.move(cx+f[0][0]+(f[1][0]-f[0][0])*j/12*1.05,cy+f[0][1],steps=1)
            if j==6: await c.screenshot(path='/home/claude/t_fold1.png')
            if j==11: await c.screenshot(path='/home/claude/t_fold2.png')
        await pg.mouse.up();print('after fold',await pg.text_content('#p3label'))
        await pg.wait_for_timeout(1000);await c.screenshot(path='/home/claude/t_bound.png')
        await pg.wait_for_timeout(2500)
        await c.screenshot(path='/home/claude/t_done.png')
        print('result:', await pg.text_content('#stepTitle'), '|', await pg.text_content('#stepHint'))
        print('\n'.join(logs[:30]) or 'no errors')
        await b.close()
import sys
DIR=float(sys.argv[1]) if len(sys.argv)>1 else 1
asyncio.run(main())
