# Independent check: read the built NIFs (blocks, node tree, vertex data incl. colour) and render them in three.js
import sys,os,struct,json,numpy as np,asyncio
sys.path.insert(0,'.');from hdr import header
def load(path,offset=(0,0,0),pose=None):
    h=header(path);B=h['blocks'];S=h['strings'];out=[]
    tex={}
    def walk(i,T,hidden):
        t,d=B[i];name=S[struct.unpack_from('<i',d,0)[0]]
        ne0=struct.unpack_from('<I',d,4)[0];o=12+4*ne0;flags=struct.unpack_from('<I',d,o)[0];tr=np.array(struct.unpack_from('<3f',d,o+4))
        if pose and name in pose: tr=tr+np.array(pose[name])
        T2=T+tr;hid=hidden or bool(flags&1)
        if t=='BSTriShape':
            sh=struct.unpack_from('<i',d,92)[0];ts=struct.unpack_from('<i',B[sh][1],40)[0];td=B[ts][1]
            n=struct.unpack_from('<I',td,4)[0];diff=td[8:8+n].decode().split('\\')[-1][:-4]
            nt,nv,ds=struct.unpack_from('<HHI',d,108);vb=np.frombuffer(d,dtype=[('p','<f4',3),('bx','<f4'),('uv','<f2',2),('n','u1',4),('t','u1',4),('c','u1',4)],count=nv,offset=116)
            tri=np.frombuffer(d,'<u2',nt*3,116+nv*32)
            if not hid: out.append(dict(name=name,tex=diff,p=(vb['p']+T2).ravel().round(3).tolist(),n=(vb['n'][:,:3]/127.5-1).ravel().round(3).tolist(),uv=vb['uv'].astype(float).ravel().round(4).tolist(),c=(vb['c'][:,:3]/255).ravel().round(3).tolist(),i=tri.tolist()))
            return
        if t in('NiNode','BSFadeNode'):
            ne=struct.unpack_from('<I',d,4)[0];q=4+4+4*ne+4+4+12+36+4+4;nc=struct.unpack_from('<I',d,q)[0]
            for c in struct.unpack_from('<%di'%nc,d,q+4): walk(c,T2,hid)
    walk(0,np.array(offset,float),False);return out
M='../data/meshes/Hearthquill/'
scene=load(M+'HQ_Press.nif')
scene+=load(M+'HQ_InkRoller.nif',(86.9,-40,75))+load(M+'HQ_Awl.nif',(120,-60,62))+load(M+'HQ_Needle.nif',(130,-60,64))+load(M+'HQ_PasteBrush.nif',(140,-60,58))
pulled=load(M+'HQ_Press.nif',(0,150,0),{'HQ_Carriage':(-86.9,0,0),'HQ_Platen':(0,0,-6.98)})
json.dump(scene+pulled,open('view/scene.json','w'))
html=r'''<html><body style="margin:0;background:#222"><script src="three.min.js"></script><script>
(async S=>{const R=new THREE.WebGLRenderer({antialias:true});R.setSize(1200,800);R.outputEncoding=THREE.sRGBEncoding;document.body.appendChild(R.domElement);
const sc=new THREE.Scene();sc.background=new THREE.Color(0x30302c);const cam=new THREE.PerspectiveCamera(35,1.5,1,3000);cam.up.set(0,0,1);cam.position.set(330,-330,260);cam.lookAt(30,75,60);
sc.add(new THREE.HemisphereLight(0xffffff,0x404040,.7));const L=new THREE.DirectionalLight(0xffffff,.9);L.position.set(200,-300,400);sc.add(L);
const TL=new THREE.TextureLoader(),tc={};const tx=n=>tc[n]||(tc[n]=new Promise(ok=>TL.load(n+'.png',t=>{t.flipY=false;t.wrapS=t.wrapT=THREE.RepeatWrapping;t.encoding=THREE.sRGBEncoding;ok(t)})));
for(const s of S){const g=new THREE.BufferGeometry();g.setAttribute('position',new THREE.Float32BufferAttribute(s.p,3));g.setAttribute('normal',new THREE.Float32BufferAttribute(s.n,3));g.setAttribute('uv',new THREE.Float32BufferAttribute(s.uv,2));g.setAttribute('color',new THREE.Float32BufferAttribute(s.c,3));g.setIndex(s.i);
 sc.add(new THREE.Mesh(g,new THREE.MeshStandardMaterial({map:await tx(s.tex),vertexColors:true,roughness:.7,side:THREE.DoubleSide})))}
R.render(sc,cam);window.done=1})(SCENE)</script></body></html>'''
open('view/index.html','w').write(html.replace('SCENE',open('view/scene.json').read()))
import shutil;shutil.copy(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','tools','three.min.js') if os.path.exists(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','tools','three.min.js')) else '/home/claude/vendor/three.min.js','view/')
from playwright.async_api import async_playwright
async def main():
    async with async_playwright() as p:
        b=await p.chromium.launch(args=['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader','--allow-file-access-from-files'])
        pg=await b.new_page(viewport={'width':1200,'height':800});pg.on('pageerror',lambda e:print('ERR',e))
        await pg.goto('file://'+os.path.abspath('view/index.html'));await pg.wait_for_function('window.done',timeout=120000)
        await pg.screenshot(path='/home/claude/nif_view.png');await b.close()
asyncio.run(main())
