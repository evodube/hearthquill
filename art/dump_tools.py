import asyncio,json,base64
from playwright.async_api import async_playwright
THREE=open('/home/claude/vendor/three.min.js','rb').read()
JS=r"""()=>{const P=window.__press;const out={};
const toS=(v)=>[v.x,-v.z,v.y]; // three y-up -> Skyrim z-up
for(const name of ['roller','brush','awl','needle']){const root=P[name];root.updateMatrixWorld(true);
 const inv=new THREE.Matrix4().copy(root.matrixWorld).invert();const parts=[];
 root.traverse(o=>{if(!o.isMesh)return;
  let node='root';let q=o;while(q&&q!==root){if(q===P.drum)node='drum';q=q.parent}
  const M=new THREE.Matrix4().multiplyMatrices(inv,o.matrixWorld);const NM=new THREE.Matrix3().getNormalMatrix(M);
  const g=o.geometry.index?o.geometry.toNonIndexed():o.geometry;const pa=g.attributes.position,na=g.attributes.normal,ua=g.attributes.uv;
  const p=[],n=[],uv=[];const v=new THREE.Vector3();
  for(let i=0;i<pa.count;i++){v.fromBufferAttribute(pa,i).applyMatrix4(M);p.push(...toS(v));v.fromBufferAttribute(na,i).applyMatrix3(NM).normalize();n.push(...toS(v));uv.push(ua?ua.getX(i):0,ua?ua.getY(i):0)}
  const m=o.material;let map=null;if(m.map&&m.map.image){const s=m.map.image.src||'';map=s?s.split('/').pop():'canvas'}
  parts.push({node,p,n,uv,map,color:'#'+m.color.getHexString(),metal:m.metalness,rough:m.roughness})});
 out[name]=parts}
// roller drum texture (canvas)
let dm=null;P.drum.traverse(o=>{if(o.isMesh&&o.material.map&&o.material.map.image&&o.material.map.image.toDataURL)dm=o.material.map.image.toDataURL('image/png')});
out.drumTex=dm;out.drumAxis=[0,0,0];return out}"""
async def main():
    async with async_playwright() as p:
        b=await p.chromium.launch(args=['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader','--allow-file-access-from-files'])
        pg=await b.new_page(viewport={'width':760,'height':700})
        async def route(r):
            u=r.request.url
            if 'three.min.js' in u: await r.fulfill(body=THREE,content_type='application/javascript')
            elif u.startswith('http'): await r.abort()
            else: await r.continue_()
        await pg.route('**/*',route)
        await pg.goto('file:///home/claude/site/dump.html'); await pg.wait_for_timeout(1500)
        await pg.click('nav button[data-v=print]'); await pg.wait_for_timeout(300)
        await pg.click('#buyPress')
        await pg.wait_for_function('window.__press && window.__press.roller && window.__press.awl',timeout=60000)
        d=await pg.evaluate(JS)
        open('/home/claude/nifbuild/drum.png','wb').write(base64.b64decode(d.pop('drumTex').split(',')[1]))
        json.dump(d,open('/home/claude/nifbuild/tools.json','w'))
        for k in ('roller','brush','awl','needle'): print(k,[(x['node'],len(x['p'])//9,x['map'],x['color']) for x in d[k]])
        await b.close()
asyncio.run(main())
