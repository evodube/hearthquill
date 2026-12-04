# put p3new.js into index.html, and a hooked copy into test.html
s=open('/home/claude/hearthquill/preview/p3new.js',encoding='utf-8').read()
def put(h,body):
    t=open(h,encoding='utf-8').read();i=t.index('/* ---------- 3D press');j=t.index('\nP3.init();',i)
    open(h,'w',encoding='utf-8').write(t[:i]+body.rstrip('\n')+t[j:])
put('/home/claude/hearthquill/preview/index.html',s)
hooked=s.replace("    const place=()=>press.sheetAt(x,y,lift);place();","""    const place=()=>press.sheetAt(x,y,lift);place();
    const scr=v=>{const r=c3.getBoundingClientRect(),q=v.clone().project(cam);return[(q.x+1)/2*r.width,(1-q.y)/2*r.height]};
    window.__sheet=()=>{const a=new THREE.Vector3(),b=new THREE.Vector3();sh.getWorldPosition(a);press.forme.mesh.getWorldPosition(b);return[scr(a),scr(b)]};""").replace("    // test-hooks","""    const scr=v=>{const r=c3.getBoundingClientRect(),q=v.clone().project(cam);return[(q.x+1)/2*r.width,(1-q.y)/2*r.height]};
    window.__mark=()=>{const h=target();return h?scr(h):null};
    window.__outline=()=>corners.map(([x,z])=>scr(new THREE.Vector3(H.X+x,Y0+.2,H.Z+z)));
    window.__glue=()=>{const o=[];for(let r=0;r<7;r++)for(let c=0;c<=10;c++){const cc=r%2?10-c:c;o.push(scr(new THREE.Vector3(H.X-OX+1+cc*(2*OX-2)/10,Y0+.2,H.Z-OZ+1+r*(2*OZ-2)/6)))}return o};
    window.__book=()=>[scr(bk.position),scr(bookHome)];
    window.__fold=()=>[scr(new THREE.Vector3(H.X+OX-3,Y0+.2,H.Z)),scr(new THREE.Vector3(H.X-OX,Y0+.2,H.Z))];""")
assert '__mark' in hooked and '__sheet' in hooked and '__fold' in hooked
t=open('/home/claude/hearthquill/preview/index.html',encoding='utf-8').read();open('/home/claude/hearthquill/preview/test.html','w',encoding='utf-8').write(t)
put('/home/claude/hearthquill/preview/test.html',hooked)
