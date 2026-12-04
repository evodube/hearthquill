/* ---------- 3D press: CC-BY press model (morzenmebs), vanilla props, vanilla-derived textures ---------- */
const P3={ok:false,init(){},show(){},reset(){},fail(){}};
(function(){
  if(!window.THREE)return;
  const c3=$('press3');let R;
  try{R=new THREE.WebGLRenderer({canvas:c3,antialias:true});}catch(e){return}
  R.outputEncoding=THREE.sRGBEncoding;R.shadowMap.enabled=true;R.shadowMap.type=THREE.PCFSoftShadowMap;R.setPixelRatio(Math.min(2,devicePixelRatio||1));
  R.toneMapping=THREE.ACESFilmicToneMapping;R.toneMappingExposure=1.05;
  const scene=new THREE.Scene();scene.background=new THREE.Color(0x150f0a);scene.fog=new THREE.Fog(0x150f0a,380,900);
  const cam=new THREE.PerspectiveCamera(38,1.6,1,2000);
  scene.add(new THREE.HemisphereLight(0xffe2bd,0x24160c,.6));
  const candle=new THREE.PointLight(0xffb060,1.6,700,1.4);candle.position.set(-110,200,-140);candle.castShadow=true;candle.shadow.mapSize.set(2048,2048);candle.shadow.bias=-.002;scene.add(candle);
  const key=new THREE.DirectionalLight(0xffe0b0,.55);key.position.set(160,260,-200);key.castShadow=true;key.shadow.mapSize.set(2048,2048);
  Object.assign(key.shadow.camera,{left:-260,right:260,top:260,bottom:-260,near:10,far:900});scene.add(key);
  const fill=new THREE.DirectionalLight(0x9fb4ff,.22);fill.position.set(200,120,220);scene.add(fill);
  const TL=new THREE.TextureLoader(),tcache={};
  const tex=(n,color,ext,flip)=>tcache[n]||(tcache[n]=new Promise(ok=>TL.load('assets/'+n+(ext||'.jpg'),t=>{t.flipY=!!flip;t.wrapS=t.wrapT=THREE.RepeatWrapping;if(color)t.encoding=THREE.sRGBEncoding;t.anisotropy=8;ok(t)},undefined,()=>ok(null))));
  const mat=(o)=>new THREE.MeshStandardMaterial(Object.assign({roughness:.8,metalness:0},o));
  const sky=g=>{const w=new THREE.Group();g.rotation.x=-Math.PI/2;w.add(g);return w}; // Skyrim/Blender are Z-up
  const world=new THREE.Group();scene.add(world);
  // layout (three.js units = Skyrim units, y up, the pressman stands on the -z side)
  const BEDX=86.9,BEDTOP=57.8,TX=-87,TZ=14,HALF=43.45;const Y0=54.2; // binding happens on the rail ends to the right of the press
  const press={};let built=false,showing=false;

  async function build(){
    $('p3load').textContent='Loading the press…';
    const [props,pj]=await Promise.all([fetch('assets/props.json').then(r=>r.json()),fetch('assets/press.json').then(r=>r.json())]);
    // floor
    const fl=await tex('pressfloor',1,'.jpg',true);if(fl)fl.repeat.set(5,5);
    const floor=new THREE.Mesh(new THREE.PlaneGeometry(1100,1100),mat({map:fl,roughness:.95}));floor.rotation.x=-Math.PI/2;floor.receiveShadow=true;world.add(floor);
    // the press: Blender-reduced CC-BY model, AO baked in Blender, vanilla-derived wood and iron
    const M={
      wood:mat({map:await tex('presswood',1),normalMap:await tex('presswood_n'),roughness:.78,side:THREE.DoubleSide}),
      iron:mat({map:await tex('pressiron',1),metalness:.55,roughness:.55,side:THREE.DoubleSide}),
      stone:mat({map:await tex('pressstone',1),metalness:.3,roughness:.6,side:THREE.DoubleSide}),
      cloth:mat({color:0xb9a888,roughness:1,side:THREE.DoubleSide}),
      paper:mat({color:0xe9dcc0,roughness:1,side:THREE.DoubleSide})};
    if(M.wood.normalMap)M.wood.normalScale.set(.7,-.7);
    const PV=pj.pivots,mkPart=async(name)=>{const g=new THREE.Group();
      const aoT={},edT={};
      for(const p of pj.parts[name]){const geo=new THREE.BufferGeometry();
        geo.setAttribute('position',new THREE.Float32BufferAttribute(p.p,3));geo.setAttribute('normal',new THREE.Float32BufferAttribute(p.n,3));
        geo.setAttribute('uv',new THREE.Float32BufferAttribute(p.uv,2));if(p.uv2.length)geo.setAttribute('uv2',new THREE.Float32BufferAttribute(p.uv2,2));geo.setIndex(p.i);
        const ao=await tex('press_ao_'+p.ao,0),edge=await tex('press_edge_'+p.ao,0);
        const m=(M[p.mat]||M.wood).clone();if(ao&&p.uv2.length){m.aoMap=ao;m.aoMapIntensity=1}
        if(edge&&p.uv2.length){m.lightMap=edge;m.lightMapIntensity=p.mat==='wood'?1.1:.6}
        // faces that sit exactly on another material's faces (stone bed inside the wooden coffin, iron straps on the tympan wood) are pushed back in depth so they never flicker
        if(p.mat==='stone'||(name==='Tympan'&&p.mat==='wood')){m.polygonOffset=true;m.polygonOffsetFactor=1;m.polygonOffsetUnits=4}
        const me=new THREE.Mesh(geo,m);me.userData.mat=p.mat;me.castShadow=me.receiveShadow=true;g.add(me)}
      return g};
    const at=(g,name,parent)=>{const p=PV[name],q=parent?PV[parent]:[0,0,0];g.position.set(p[0]-q[0],p[1]-q[1],p[2]-q[2]);return g};
    const root=new THREE.Group();root.rotation.x=-Math.PI/2;world.add(root); // everything below is in Skyrim/Blender space (z up)
    const frame=at(await mkPart('Frame'),'Frame'),screw=at(await mkPart('Screw'),'Screw'),lever=at(await mkPart('Lever'),'Lever'),platen=at(await mkPart('Platen'),'Platen');
    const carriage=at(await mkPart('Carriage'),'Carriage'),tympan=at(await mkPart('Tympan'),'Tympan','Carriage'),frisket=at(await mkPart('Frisket'),'Frisket','Tympan');
    root.add(frame,screw,lever,platen,carriage);carriage.add(tympan);tympan.add(frisket);
    Object.assign(press,{root,screw,lever,platen,platenRest:platen.position.z,carriage,tympan,frisket,carX:carriage.position.x});
    // type forme on the carriage (local z: bed top 57.8 - carriage pivot 55.7)
    const fc=document.createElement('canvas');fc.width=512;fc.height=352;const fx=fc.getContext('2d');const ftex=new THREE.CanvasTexture(fc);ftex.encoding=THREE.sRGBEncoding;
    const forme=new THREE.Mesh(new THREE.PlaneGeometry(44,30),mat({map:ftex,metalness:.4,roughness:.55}));forme.position.set(0,0,BEDTOP+.15-55.7);forme.receiveShadow=true;carriage.add(forme);
    press.forme={canvas:fc,ctx:fx,tex:ftex,mesh:forme};
    const parchImg=await tex('tgparchmentpaper',1,'.png');
    const sc_=document.createElement('canvas');sc_.width=512;sc_.height=356;const sx=sc_.getContext('2d');const stex=new THREE.CanvasTexture(sc_);stex.encoding=THREE.sRGBEncoding;
    press.sheetTex={canvas:sc_,ctx:sx,tex:stex,img:parchImg&&parchImg.image};
    // the sheet is laid straight onto the inked type on the bed, and rides in with the carriage
    const SZ=BEDTOP+.15-55.7+.12;
    const sheet=new THREE.Mesh(new THREE.PlaneGeometry(44,30),mat({map:stex,color:0xffe6b8,side:THREE.DoubleSide,roughness:.95}));sheet.castShadow=true;sheet.visible=false;carriage.add(sheet);
    press.sheet=sheet;press.sheetAt=(x,y,lift)=>sheet.position.set(x,y,SZ+(lift||0));
    // tympan and frisket are plain wood: their paper panels get the press wood
    [tympan,frisket].forEach(part=>part.children.forEach(c=>{if(c.userData.mat==='paper'){const m=M.wood.clone();m.aoMap=c.material.aoMap;m.lightMap=c.material.lightMap;m.lightMapIntensity=1.1;c.material=m}}));
    // hand ink roller: composition drum on an iron fork, turned wooden handle toward the pressman
    const RR=2.3,RL=22;
    const rc=document.createElement('canvas');rc.width=256;rc.height=64;const rx=rc.getContext('2d');
    rx.fillStyle='#16110e';rx.fillRect(0,0,256,64);
    // u runs round the drum: vary the ink film round the circumference (thin wet streaks, glossy patches, a worn seam) so the turning reads
    for(let i=0;i<14;i++){const x0=Math.random()*256,w=6+Math.random()*22,g=rx.createLinearGradient(x0,0,x0+w,0);const v=Math.random()<.5?'70,60,52':'4,2,1';g.addColorStop(0,`rgba(${v},0)`);g.addColorStop(.5,`rgba(${v},${.25+Math.random()*.3})`);g.addColorStop(1,`rgba(${v},0)`);rx.fillStyle=g;rx.fillRect(x0,0,w,64)}
    for(let i=0;i<500;i++){rx.fillStyle=`rgba(${Math.random()<.5?'80,68,58':'0,0,0'},${.1+Math.random()*.2})`;rx.fillRect(Math.random()*256,Math.random()*64,1,3+Math.random()*14)}
    rx.fillStyle='rgba(95,80,64,.55)';rx.fillRect(120,0,3,64);
    const rtex=new THREE.CanvasTexture(rc);rtex.encoding=THREE.sRGBEncoding;rtex.wrapS=rtex.wrapT=THREE.RepeatWrapping;
    const ironM=mat({map:await tex('pressiron',1),metalness:.6,roughness:.45});
    const roller=new THREE.Group(),drum=new THREE.Group();roller.add(drum);
    const dm=new THREE.Mesh(new THREE.CylinderGeometry(RR,RR,RL,40,1,true),mat({map:rtex,roughness:.28,metalness:.05}));dm.rotation.z=Math.PI/2;dm.castShadow=true;drum.add(dm);
    [-1,1].forEach(sd=>{const cap=new THREE.Mesh(new THREE.CylinderGeometry(RR*.98,RR*.98,.5,40),ironM);cap.rotation.z=Math.PI/2;cap.position.x=sd*(RL/2+.25);drum.add(cap);
      const ax=new THREE.Mesh(new THREE.CylinderGeometry(.45,.45,1.4,12),ironM);ax.rotation.z=Math.PI/2;ax.position.x=sd*(RL/2+.9);roller.add(ax);
      const nut=new THREE.Mesh(new THREE.CylinderGeometry(.75,.75,.5,6),ironM);nut.rotation.z=Math.PI/2;nut.position.x=sd*(RL/2+1.85);roller.add(nut)});
    const V=(x,y,z)=>new THREE.Vector3(x,y,z),H=V(0,6.2,-7.5);
    [-1,1].forEach(sd=>{const path=new THREE.CatmullRomCurve3([V(sd*(RL/2+1.6),0,0),V(sd*(RL/2+1.6),2.6,-1.4),V(sd*(RL/2-2),5,-4.6),V(sd*4,5.9,-6.6),H]);
      const t=new THREE.Mesh(new THREE.TubeGeometry(path,40,.42,10,false),ironM);t.castShadow=true;roller.add(t)});
    const ferrule=new THREE.Mesh(new THREE.CylinderGeometry(.8,.8,1.6,16),ironM);
    // turned handle: lathe profile, then aimed up and back toward the pressman
    const prof=[[.001,0],[.85,0],[.9,.4],[.75,1],[.95,2.5],[1.05,5],[.9,8],[.7,9.4],[.95,10.2],[.95,10.8],[.6,11.2],[.001,11.3]].map(([r,y])=>new THREE.Vector2(r,y));
    const handle=new THREE.Mesh(new THREE.LatheGeometry(prof,24),mat({map:await tex('presswood',1),roughness:.6}));handle.castShadow=true;
    const hg=new THREE.Group();hg.position.copy(H);hg.quaternion.setFromUnitVectors(V(0,1,0),V(0,.42,-1).normalize());
    ferrule.position.y=.4;hg.add(ferrule,handle);handle.position.y=1;roller.add(hg);
    roller.visible=false;world.add(roller);press.roller=roller;press.drum=drum;press.RR=RR;press.RL=RL;
    // side table with the vanilla materials
    const mk=async(parts)=>{const g=new THREE.Group();
      for(const p of parts){const geo=new THREE.BufferGeometry();geo.setAttribute('position',new THREE.Float32BufferAttribute(p.p,3));
        if(p.n.length)geo.setAttribute('normal',new THREE.Float32BufferAttribute(p.n,3));else geo.computeVertexNormals();
        geo.setAttribute('uv',new THREE.Float32BufferAttribute(p.uv,2));geo.setIndex(p.i);
        const png=p.tex==='leather01'||p.tex==='tgparchmentpaper';
        const m=mat({map:await tex(p.tex,1,png?'.png':'.jpg'),alphaTest:png?.5:0,side:png?THREE.DoubleSide:THREE.FrontSide});
        const nm=await (['furniturewood01','dresser01'].includes(p.tex)?tex(p.tex+'_n'):null);if(nm){m.normalMap=nm;m.normalScale.set(.8,-.8)}
        const me=new THREE.Mesh(geo,m);me.userData.mat=p.mat;me.castShadow=me.receiveShadow=true;g.add(me)}
      return sky(g)};
    // book block for binding, on the table
    const pageTex=await tex('largebookpaper01',1);
    // text block: plain paper top and bottom, stacked page edges on all four sides, so every face matches
    const ctex=(w,h,draw)=>{const c=document.createElement('canvas');c.width=w;c.height=h;draw(c.getContext('2d'),w,h);const t2=new THREE.CanvasTexture(c);t2.encoding=THREE.sRGBEncoding;return t2};
    const paperTop=ctex(256,256,(x,w,h)=>{x.fillStyle='#ece0c2';x.fillRect(0,0,w,h);for(let i=0;i<1400;i++){x.fillStyle=`rgba(${Math.random()<.5?'150,120,80':'255,250,235'},${.04+Math.random()*.06})`;x.fillRect(Math.random()*w,Math.random()*h,1+Math.random()*3,1+Math.random()*3)}
      const g=x.createRadialGradient(w/2,h/2,w*.3,w/2,h/2,w*.75);g.addColorStop(0,'rgba(0,0,0,0)');g.addColorStop(1,'rgba(120,85,40,.18)');x.fillStyle=g;x.fillRect(0,0,w,h)});
    const edges=ctex(256,64,(x,w,h)=>{x.fillStyle='#e6d8b6';x.fillRect(0,0,w,h);for(let y=0;y<h;y+=2){x.fillStyle=`rgba(${110+Math.random()*40},${85+Math.random()*30},${50+Math.random()*20},${.25+Math.random()*.3})`;x.fillRect(0,y,w,1)}});
    const topM=mat({map:paperTop,roughness:.95}),edgeM=mat({map:edges,roughness:.95});
    const block=new THREE.Mesh(new THREE.BoxGeometry(18,3.4,23),[edgeM,edgeM,topM,topM,edgeM,edgeM]);block.position.set(TX+12,Y0+1.7,TZ-14);block.castShadow=true;block.visible=false;world.add(block);press.block=block;
    press.marks=[];for(let k=0;k<5;k++){const m=new THREE.Mesh(new THREE.CylinderGeometry(.6,.6,.3,8),mat({color:0x3a2716}));m.rotation.z=Math.PI/2;m.position.set(block.position.x-9.05,Y0+1.7,block.position.z-9+k*4.5);m.visible=false;world.add(m);press.marks.push(m)}
    const needle=new THREE.Mesh(new THREE.CylinderGeometry(.25,.25,12,6),mat({color:0xcfd3da,metalness:.9,roughness:.25}));needle.visible=false;world.add(needle);press.needle=needle;
    press.stitches=[];
    // a whole hide to cut the cover from: one of the run's Leather (vanilla leather texture), drawn on a canvas so the chalk line and the knife cuts show
    const leatherT=await tex('leather01',1,'.png');
    const HW=66,HD=48,HX=TX+12,HZ=TZ-14,hc=document.createElement('canvas');hc.width=HW*10;hc.height=HD*10;const hx=hc.getContext('2d');
    const htex=new THREE.CanvasTexture(hc);htex.encoding=THREE.sRGBEncoding;
    const hide=new THREE.Mesh(new THREE.PlaneGeometry(HW,HD),mat({map:htex,alphaTest:.5,roughness:.75,side:THREE.DoubleSide}));hide.rotation.x=-Math.PI/2;hide.position.set(HX,Y0+.12,HZ);hide.receiveShadow=true;hide.visible=false;world.add(hide);
    const hidePath=[];for(let k=0;k<36;k++){const a=k/36*Math.PI*2,r=1+.06*Math.sin(a*5+1)+.04*Math.sin(a*9);hidePath.push([HW*5+Math.cos(a)*HW*4.85*r*(Math.abs(Math.cos(a))>.7?1:.97),HD*5+Math.sin(a)*HD*4.9*r])}
    press.hide={mesh:hide,ctx:hx,tex:htex,img:leatherT&&leatherT.image,path:hidePath,W:HW,D:HD,X:HX,Z:HZ};
    const steel=mat({color:0xcfd3da,metalness:.9,roughness:.25}),woodM=mat({map:await tex('presswood',1),roughness:.6});
    // shears: vanilla embalming scissors (clutter/ruins/ruinsscissor01.nif, RuinsTools texture), used as modelled
    const sj=await fetch('assets/shears.json').then(r=>r.json());const SM=mat({map:await tex('ruinstools',1),metalness:.55,roughness:.4,side:THREE.DoubleSide});
    const smesh=d=>{const g=new THREE.BufferGeometry();g.setAttribute('position',new THREE.Float32BufferAttribute(d.p,3));g.setAttribute('normal',new THREE.Float32BufferAttribute(d.n,3));g.setAttribute('uv',new THREE.Float32BufferAttribute(d.uv,2));g.setIndex(d.i);const m=new THREE.Mesh(g,SM);m.castShadow=true;return m};
    const sIn=new THREE.Group(),blades=[];sIn.add(smesh(sj.handles));
    ['bladeA','bladeB'].forEach(k=>{const bg=new THREE.Group();bg.add(smesh(sj[k]));bg.userData.open=sj[k].open;sIn.add(bg);blades.push(bg)});
    sIn.scale.setScalar(.32);const sW=sky(sIn);sW.rotation.y=-Math.PI/2; // tips point along +z, the way the cut runs
    // held as you'd cut with them: rolled up on their side, handles lifted, the blades' crotch on the cut and the lowest point resting on the leather
    sW.position.z=-1.3;const tilt=new THREE.Group();tilt.add(sW);tilt.rotation.set(.28,0,.95);tilt.updateMatrixWorld(true);tilt.position.y=-new THREE.Box3().setFromObject(tilt).min.y+.05;
    const shears=new THREE.Group();shears.add(tilt);shears.userData.blades=blades;shears.visible=false;world.add(shears);press.shears=shears;
    // paste brush
    const brush=new THREE.Group();const bh=new THREE.Mesh(new THREE.CylinderGeometry(.5,.6,8,10),woodM);bh.position.y=6.2;
    const ferr=new THREE.Mesh(new THREE.CylinderGeometry(.95,.95,1.3,14),ironM);ferr.position.y=1.9;
    const bris=new THREE.Mesh(new THREE.CylinderGeometry(1.05,.85,1.3,14),mat({color:0xd8c9a0,roughness:1}));bris.position.y=.65;
    brush.add(bh,ferr,bris);brush.traverse(o=>{if(o.isMesh)o.castShadow=true});brush.visible=false;world.add(brush);press.brush=brush;
    const awl=new THREE.Group();const spike=new THREE.Mesh(new THREE.ConeGeometry(.28,6,10),mat({color:0xcfd3da,metalness:.9,roughness:.25}));spike.rotation.x=Math.PI;spike.position.y=3;
    const ah=new THREE.Mesh(new THREE.SphereGeometry(1.4,16,12),mat({map:await tex('presswood',1),roughness:.6}));ah.scale.set(1,1.5,1);ah.position.y=7.4;awl.add(spike,ah);awl.traverse(o=>{if(o.isMesh)o.castShadow=true});awl.visible=false;world.add(awl);press.awl=awl;
    built=true;$('p3load').textContent='';P3.reset();
  }

  // camera tween
  const camPos=new THREE.Vector3(150,200,-330),camTo=new THREE.Vector3(-40,70,0),tgtPos=camPos.clone(),tgtTo=camTo.clone();
  const VIEWS={
    idle:()=>[[150,190,-320],[-40,72,0]],
    ink:()=>[[BEDX,118,-60],[BEDX,BEDTOP,3]],
    paper:()=>[[100,152,-60],[150,82,0]],
    pull:()=>[[115,128,-150],[8,82,0]],
    bind:()=>[[TX+12,Y0+44,TZ-52],[TX+11,Y0+2,TZ-14]],
    cut:()=>[[TX+12,Y0+66,TZ-50],[TX+12,Y0,TZ-12]],
    cover:()=>[[TX+12,Y0+72,TZ-54],[TX+12,Y0,TZ-1]]};
  function view(n,snap){const [p,t]=VIEWS[n]();tgtPos.set(...p);tgtTo.set(...t);if(snap){camPos.copy(tgtPos);camTo.copy(tgtTo)}}
  function size(){const w=c3.clientWidth,h=c3.clientHeight;if(!w||!h)return;if(c3.width!==Math.round(w*R.getPixelRatio())||c3.height!==Math.round(h*R.getPixelRatio()))R.setSize(w,h,false);cam.aspect=w/h;cam.updateProjectionMatrix()}
  function render(dt){camPos.lerp(tgtPos,Math.min(1,dt*3.5));camTo.lerp(tgtTo,Math.min(1,dt*3.5));cam.position.copy(camPos);cam.lookAt(camTo);
    candle.intensity=1.55+Math.sin(performance.now()/90)*.04+Math.sin(performance.now()/37)*.03;size();R.render(scene,cam)}
  let idleRaf=0,il=0;function idleLoop(t){if(!showing)return;const dt=Math.min(.05,(t-il)/1000||0);il=t;if(built&&!(P.run&&P.run.step)){stepBed(dt);render(dt)}idleRaf=requestAnimationFrame(idleLoop)}
  const label=(t,cls)=>{const l=$('p3label');l.textContent=t||'';l.className=cls||''};
  const ray=new THREE.Raycaster(),v2=new THREE.Vector2();
  function hitY(e,y){const r=c3.getBoundingClientRect();v2.set((e.clientX-r.left)/r.width*2-1,-((e.clientY-r.top)/r.height)*2+1);ray.setFromCamera(v2,cam);
    const pl=new THREE.Plane(new THREE.Vector3(0,1,0),-y),o=new THREE.Vector3();return ray.ray.intersectPlane(pl,o)}
  // carriage offset along x: 0 = out on the bench, -HALF = half in (first pull), -BEDX = fully in (second pull)
  function slideBed(x){press.bedTarget=x}
  function stepBed(dt){if(press.bedTarget===undefined)return;const c=press.carriage;c.position.x+=(press.carX+press.bedTarget-c.position.x)*Math.min(1,dt*3.2);runTweens(dt)}
  const formeX=()=>press.carriage.position.x;
  // simple tweens for the hinged parts
  const tweens=[];function tween(obj,key,to,dur,done){tweens.push({obj,key,from:obj.rotation[key],to,dur,t:0,done})}
  function runTweens(dt){for(let i=tweens.length-1;i>=0;i--){const w=tweens[i];w.t+=dt;const k=Math.min(1,w.t/w.dur),e=k<.5?2*k*k:1-Math.pow(-2*k+2,2)/2;
    w.obj.rotation[w.key]=w.from+(w.to-w.from)*e;if(k>=1){tweens.splice(i,1);w.done&&w.done()}}}
  const DEG=d=>d*Math.PI/180;
  function printSheet(q){ // what the sheet looks like after printing: the forme's text, inked as well as the run went
    const S=press.sheetTex,x=S.ctx;x.fillStyle='#efe2c4';x.fillRect(0,0,512,356);if(S.img)x.drawImage(S.img,-40,-30,592,416);
    if(q===undefined){S.tex.needsUpdate=true;return}
    x.fillStyle=`rgba(25,16,10,${.25+.6*q})`;for(let r=0;r<11;r++){const n=r===0?12:r%4===3?13+((r*7)%6):22;for(let c=0;c<n;c++)x.fillRect(40+c*19.6,40+r*25,15,12)}
    S.tex.needsUpdate=true}

  P3.ink=function(){
    view('ink');slideBed(0);press.sheet.visible=false;const RO=press.roller,RR=press.RR,HL=press.RL/2,Y0=BEDTOP+.15+RR;RO.visible=true;RO.position.set(BEDX,Y0+5,-24);
    const cols=22,rows=11,cov=new Float32Array(cols*rows),lens=[];for(let r=0;r<rows;r++)lens.push(r===0?12:r%4===3?13+((r*7)%6):cols);
    const inCell=(c,r)=>c<lens[r];let drag=null,doneF=false;const btn=$('inkDone');btn.hidden=false;
    const F=press.forme,OVER=2.6;
    function draw(){const x=F.ctx,W2=512,H2=352;x.fillStyle='#57524b';x.fillRect(0,0,W2,H2);
      const cw=W2/cols,rh=H2/rows;
      for(let r=0;r<rows;r++)for(let c=0;c<cols;c++){if(!inCell(c,r))continue;const i=r*cols+c,v=Math.min(1,cov[i]);
        const px=(cols-1-c)*cw,py=r*rh; // mirrored like real type
        x.fillStyle=`rgb(${Math.round(176-150*v)},${Math.round(168-146*v)},${Math.round(156-136*v)})`;x.fillRect(px+3,py+7,cw-6,rh-14);
        if(cov[i]>OVER){x.fillStyle='rgba(6,3,2,.85)';x.fillRect(px+1,py+4,cw-2,rh-8)}}
      F.tex.needsUpdate=true}
    function score(){let n=0,g=0,b=0;for(let r=0;r<rows;r++)for(let c=0;c<cols;c++){if(!inCell(c,r))continue;n++;const i=r*cols+c;if(cov[i]>OVER)b++;else if(cov[i]>=.8)g++}return{even:g/n,heavy:b,score:100*(g/n)-b*3}}
    // the drum touches the type along a line; ink goes on in proportion to how far it rolls (sliding sideways lays none)
    function roll(a,b){const fx0=formeX(),dz=b.z-a.z,steps=Math.max(1,Math.ceil(Math.abs(dz)/.2));
      for(let k=0;k<steps;k++){const x=a.x+(b.x-a.x)*(k+.5)/steps,z=a.z+dz*(k+.5)/steps,d=Math.abs(dz)/steps;
        for(let r=0;r<rows;r++){const czp=-15+(r+.5)*30/rows;if(Math.abs(czp-z)>.6)continue;
          for(let c=0;c<cols;c++){if(!inCell(c,r))continue;const cxp=fx0+22-(c+.5)*44/cols;if(Math.abs(cxp-x)<HL)cov[r*cols+c]+=d*.283}}}
      press.drum.rotation.x+=dz/RR}
    const clampZ=z=>Math.max(-19,Math.min(19,z));
    draw();
    const done=()=>{if(doneF)return;doneF=true;btn.hidden=true;RO.visible=false;const s3=score();label(s3.heavy?`${s3.heavy} over-inked`:s3.even>.85?'Evenly inked':'Patchy ink',s3.score>=75?'good':'bad');setTimeout(()=>label(''),900);nextStep(s3.score)};
    btn.onclick=done;
    return{frame(dt){stepBed(dt);const s3=score();label(`Even coverage ${Math.round(s3.even*100)}%${s3.heavy?` · ${s3.heavy} over-inked`:''}`,s3.heavy?'bad':'');render(dt)},done,
      down(p,kb,e){if(!e)return;const h=hitY(e,BEDTOP+.15);if(h){h.z=clampZ(h.z);drag=h;RO.position.set(h.x,Y0,h.z)}},
      move(p,kb,e){if(!e)return;const h=hitY(e,BEDTOP+.15);if(!h)return;h.z=clampZ(h.z);RO.position.set(h.x,drag?Y0:Y0+5,h.z);if(drag){roll(drag,h);drag=h;draw()}},
      up(){drag=null}};
  };
  P3.paper=function(){
    view('ink');slideBed(0);label('Drag the sheet onto the inked type');const sh=press.sheet;printSheet();sh.visible=true;
    let x=0,y=-34,lift=6,drag=null,placed=false;
    const place=()=>press.sheetAt(x,y,lift);place();
    return{frame(dt){stepBed(dt);if(!drag)lift=placed?Math.max(0,lift-dt*30):Math.max(2,lift-dt*20);place();render(dt)},
      down(p,kb,e){if(placed||!e)return;const h=hitY(e,BEDTOP+2);if(h){drag={hx:h.x,hz:h.z,x,y};lift=2.5}},
      move(p,kb,e){if(!drag||!e)return;const h=hitY(e,BEDTOP+2);if(!h)return;x=drag.x+(h.x-drag.hx);y=drag.y-(h.z-drag.hz)},
      up(){if(!drag)return;drag=null;const d=Math.hypot(x,y);if(d>3.5){label('Line it up over the type');return}
        x=0;y=0;placed=true;label('Laid square on the type','good');
        // frisket and tympan fold down over the sheet, then the rounce runs the carriage in under the platen
        setTimeout(()=>{label('');view('pull');tween(press.frisket,'y',DEG(-134),.7,()=>tween(press.tympan,'y',DEG(-136),.9,()=>{slideBed(-BEDX);setTimeout(()=>nextStep(100-d*4),1400)}))},600)}};
  };
  P3.pull=function(){
    view('pull');label('First pull');const g=$('gauge');g.hidden=false;
    let p=0,holding=false,drag=null,doneV=null,torn=false,ready=false,pull=0;const scores=[];const lo=.66,hi=.80;setTimeout(()=>ready=true,500);
    const travel=6.9;
    function gauge(){const arc=(a,b)=>{const A=Math.PI+a*Math.PI,B=Math.PI+b*Math.PI,r=80;return`M${100+Math.cos(A)*r} ${110+Math.sin(A)*r} A${r} ${r} 0 0 1 ${100+Math.cos(B)*r} ${110+Math.sin(B)*r}`};
      const a=Math.PI+p*Math.PI;g.innerHTML=`<path d="${arc(0,1)}" stroke="rgba(0,0,0,.55)" stroke-width="14" fill="none"/><path d="${arc(lo,hi)}" stroke="#d8b46a" stroke-width="14" fill="none"/><path d="${arc(.95,1)}" stroke="#a0453a" stroke-width="14" fill="none"/><line x1="100" y1="110" x2="${100+Math.cos(a)*74}" y2="${110+Math.sin(a)*74}" stroke="#ece2ce" stroke-width="4"/><circle cx="100" cy="110" r="7" fill="#5a3d22"/>`}
    function release(){if(doneV!==null)return;holding=false;drag=null;const mid=(lo+hi)/2,hw=(hi-lo)/2,d=Math.abs(p-mid);
      doneV=torn?10:d<=hw?100-d/hw*25:Math.max(0,75-(d-hw)*420);scores.push(doneV);
      label(torn?'The paper tore':doneV>=75?'A clean impression':'Uneven impression',torn||doneV<50?'bad':'good');
      setTimeout(()=>{
        if(pull===0&&!torn){pull=1;doneV=null;ready=false;label('Second pull');setTimeout(()=>ready=true,500);return}
        // run the carriage out, lift the tympan and frisket, show the printed sheet
        g.hidden=true;const avg=scores.reduce((a,b)=>a+b,0)/scores.length;label('');
        slideBed(0);view('ink');setTimeout(()=>tween(press.tympan,'y',0,.9,()=>{tween(press.frisket,'y',0,.7);printSheet(torn?.05:avg/100);setTimeout(()=>nextStep(avg),900)}),1100)},900)}
    return{frame(dt){stepBed(dt);
        if(holding&&doneV===null){p+=(.22+p*1.05)*dt;if(p>=1){p=1;torn=true;release()}}
        else if(drag&&doneV===null){p+=(drag.want-p)*Math.min(1,dt*14);if(p>=1){p=1;torn=true;release()}}
        else if(p>0)p=Math.max(0,p-dt*(doneV===null?.8:1.4));
        const ang=p*DEG(27);press.screw.rotation.z=ang;press.lever.rotation.z=ang; // bar pulled toward the pressman; the cheek stops it at 30°, so it never swings past 27°
        press.platen.position.z=press.platenRest-(Math.min(1,p/.66)*travel+Math.max(0,p-.66)*1.2); // platen comes straight down, never turns
        gauge();render(dt)},
      // mouse: hold and drag right to haul the bar round toward you; keyboard: hold Space
      down(_p,kb,e){if(doneV!==null||!ready)return;if(e)drag={x:e.clientX,want:p};else holding=true},
      move(_p,kb,e){if(!drag||!e)return;drag.want=Math.max(0,Math.min(1.02,(e.clientX-drag.x)/(c3.clientWidth*.45)))},
      up(){if((holding||drag)&&p>.08)release();holding=false;drag=null}};
  };
  // binding, the way a binder did it: sew the sections on their cords, cut the cover from a hide, cover the book
  P3.bind=function(){
    view('bind');slideBed(0);label('Punch the holes along the spine: click each gold mark');
    const bk=press.block,marks=press.marks,nd=press.needle,H=press.hide,sh=press.shears,br=press.brush;bk.visible=true;bk.position.set(TX+12,Y0+1.7,TZ-14);
    marks.forEach(m=>m.visible=false);
    press.stitches.forEach(s3=>s3.parent&&s3.parent.remove(s3));press.stitches=[];
    if(press.cover){world.remove(press.cover);press.cover=null}if(press.rig){world.remove(press.rig);press.rig=null}
    const b=state.lib[P.run.book];let phase='punch',next=0,t=0,sent=false,cover=null,cutScore=0,pT=0;nd.visible=false;
    // stab binding: five holes through the whole stack close to the spine, linen string sewn through each and tied off at the end
    const TOP=Y0+3.42,HX=bk.position.x+8.15,SPX=bk.position.x+9.06,holes=[-9.4,-4.7,0,4.7,9.4].map(dz=>new THREE.Vector3(HX,TOP,bk.position.z+dz));
    const add=o=>{world.add(o);press.stitches.push(o);return o};
    const goldM=new THREE.MeshBasicMaterial({color:0xc8901e});
    const dots=holes.map(h=>{const d=add(new THREE.Mesh(new THREE.TorusGeometry(1,.22,8,28),goldM));d.rotation.x=Math.PI/2;d.position.set(h.x,TOP+.08,h.z);return d});
    const stringM=mat({color:0xa88a5a,roughness:.9});
    function seg(a,b2,r){const v=b2.clone().sub(a),m=add(new THREE.Mesh(new THREE.CylinderGeometry(r||.17,r||.17,v.length(),8),stringM));m.position.copy(a).addScaledVector(v,.5);m.quaternion.setFromUnitVectors(new THREE.Vector3(0,1,0),v.normalize());m.castShadow=true;return m}
    function wrap(h){seg(new THREE.Vector3(h.x,TOP+.15,h.z),new THREE.Vector3(SPX,TOP+.15,h.z));seg(new THREE.Vector3(SPX,TOP+.15,h.z),new THREE.Vector3(SPX,Y0+.05,h.z))}
    const ORDER=[0,1,2,3,4];let si=0,last=null;const aw=press.awl;aw.visible=true;aw.position.set(holes[0].x-3,TOP+4,holes[0].z);
    const target=()=>phase==='punch'?holes[next]:phase==='sew'?holes[ORDER[si]]:null;
    function lightNext(){dots.forEach(d=>d.visible=false);const h=target();if(!h)return;const k=holes.indexOf(h);dots[k].visible=true}
    lightNext();
    // the cover laid out flat on the hide: back board, spine, front board, plus 2 of turn-in all round
    const OX=21.75,OZ=13.5,SP=2,per=[]; // spine panel a little wider than the block so the stitching sits inside the cover
    const corners=[[-OX,-OZ],[OX,-OZ],[OX,OZ],[-OX,OZ]];for(let e=0;e<4;e++){const [x0,z0]=corners[e],[x1,z1]=corners[(e+1)%4],L=Math.hypot(x1-x0,z1-z0),n=Math.round(L/.5);for(let k=0;k<n;k++)per.push([x0+(x1-x0)*k/n,z0+(z1-z0)*k/n])}
    const cut=new Uint8Array(per.length),path=[];let devSum=0,devN=0,drag=null,moveT=-9;
    const px=(x,z)=>[(x-H.X+H.W/2)*10,(z-H.Z+H.D/2)*10];
    function drawHide(){const x=H.ctx,W=H.W*10,D=H.D*10;x.clearRect(0,0,W,D);x.save();x.beginPath();H.path.forEach(([a,c],k)=>k?x.lineTo(a,c):x.moveTo(a,c));x.closePath();x.clip();
      x.fillStyle='#5e3d26';x.fillRect(0,0,W,D);if(H.img){x.fillStyle=x.createPattern(H.img,'repeat');x.fillRect(0,0,W,D)}
      x.globalCompositeOperation='multiply';x.fillStyle='#9a6a44';x.fillRect(0,0,W,D);x.globalCompositeOperation='source-over';x.restore();
      // chalk line, with the spine folds marked faintly
      x.setLineDash([9,7]);x.lineWidth=4;x.strokeStyle='rgba(245,238,220,.95)';const [a0,c0]=px(H.X-OX,H.Z-OZ);x.strokeRect(a0,c0,OX*20,OZ*20);
      x.lineWidth=1.5;x.strokeStyle='rgba(240,232,210,.4)';[-SP,SP].forEach(dx=>{const [a,c]=px(H.X+dx,H.Z-OZ+2),[,c2]=px(0,H.Z+OZ-2);x.beginPath();x.moveTo(a,c);x.lineTo(a,c2);x.stroke()});x.setLineDash([]);
      x.lineCap='round';x.lineJoin='round';const strokeCut=(w,c)=>{x.strokeStyle=c;x.lineWidth=w;for(const sg of path){x.beginPath();sg.forEach(([a,c2],k)=>{const [u,v]=px(a,c2);k?x.lineTo(u,v):x.moveTo(u,v)});x.stroke()}};
      // the cut shows as a pale raw edge over the chalk, with a dark line in the middle where the leather parted
      strokeCut(7,'rgba(232,200,150,.95)');strokeCut(2,'#1a0f08');
      H.tex.needsUpdate=true}
    // nearest point on the chalk line: the shears stay on it, and wander off it as far as your hand does (a third as much)
    function nearest(lx,lz){let qx=Math.max(-OX,Math.min(OX,lx)),qz=Math.max(-OZ,Math.min(OZ,lz));
      if(lx>-OX&&lx<OX&&lz>-OZ&&lz<OZ){const d=[lx+OX,OX-lx,lz+OZ,OZ-lz],m=Math.min(...d);if(m===d[0])qx=-OX;else if(m===d[1])qx=OX;else if(m===d[2])qz=-OZ;else qz=OZ}return[qx,qz]}
    function cutTo(h){const lx=h.x-H.X,lz=h.z-H.Z,[qx,qz]=nearest(lx,lz),d=Math.hypot(lx-qx,lz-qz);
      if(d>5){sh.position.set(h.x,Y0+3,h.z);path.push([]);label('Bring the shears to the chalk line');return}
      const cx=H.X+qx+(lx-qx)*.33,cz=H.Z+qz+(lz-qz)*.33;let sg=path[path.length-1];if(!sg){sg=[];path.push(sg)}
      const lastP=sg[sg.length-1];if(lastP&&Math.hypot(cx-lastP[0],cz-lastP[1])>4){sg=[];path.push(sg)}
      const from=sg[sg.length-1]||[cx,cz],L=Math.hypot(cx-from[0],cz-from[1]),n=Math.max(1,Math.ceil(L/.25));
      for(let k=1;k<=n;k++){const x=from[0]+(cx-from[0])*k/n,z=from[1]+(cz-from[1])*k/n;per.forEach(([a,c],i)=>{if(Math.hypot(a+H.X-x,c+H.Z-z)<.9)cut[i]=1})}
      if(L>.05){devSum+=d*n;devN+=n;moveT=t}
      // turn the shears along the cut gradually, from movement over a short distance, so tiny jitters don't spin them
      if(L>.4){let want=Math.atan2(cx-from[0],cz-from[1]),cur=sh.rotation.y;let dA=want-cur;dA=Math.atan2(Math.sin(dA),Math.cos(dA));if(Math.abs(dA)>2.6)dA=0;sh.rotation.y=cur+dA*.35}
      sg.push([cx,cz]);sh.position.set(cx,Y0+.12,cz)}
    const coverage=()=>cut.reduce((s2,v)=>s2+v,0)/per.length;
    // test-hooks
    function startCut(){phase='cut';view('cut');bk.visible=false;nd.visible=false;aw.visible=false;
      press.stitches.forEach(o=>bk.attach(o)); // string and knot ride with the book from here on
      H.mesh.visible=true;sh.visible=true;sh.position.set(H.X-OX-5,Y0+3,H.Z-OZ);drawHide();label('Cut the cover from this run\'s Leather: shears along the chalk line')}
    // after cutting: the cover piece in three hinged panels (back board, spine, front board) so it can fold round the book
    let cleanTex=null,rig=null,spG=null,frG=null,pieceCtx=null,pieceTex=[],glue=null,fold=0,foldBase=0,bookHome=null,bookAt=null;
    function finishCut(){cutScore=Math.max(0,Math.min(100,Math.round(100-Math.max(0,devSum/Math.max(1,devN)-.5)*22)));sh.visible=false;
      label(cutScore>=80?'A clean cut':cutScore>=50?'A little wavy':'Ragged edges',cutScore>=50?'good':'bad');
      const c2=document.createElement('canvas');c2.width=OX*20;c2.height=OZ*20;pieceCtx=c2.getContext('2d');pieceCtx.fillStyle='#4a2f1d';pieceCtx.fillRect(0,0,c2.width,c2.height);const [a0,c0]=px(H.X-OX,H.Z-OZ);pieceCtx.drawImage(H.ctx.canvas,a0,c0,OX*20,OZ*20,0,0,OX*20,OZ*20);
      const base=new THREE.CanvasTexture(c2);base.encoding=THREE.sRGBEncoding;const clean=document.createElement('canvas');clean.width=c2.width;clean.height=c2.height;clean.getContext('2d').drawImage(c2,0,0);cleanTex=new THREE.CanvasTexture(clean);cleanTex.encoding=THREE.sRGBEncoding;
      const pm=(x0,x1)=>{const tx=base.clone();tx.needsUpdate=true;tx.repeat.set((x1-x0)/(2*OX),1);tx.offset.set((x0+OX)/(2*OX),0);pieceTex.push(tx);
        const g=new THREE.PlaneGeometry(x1-x0,OZ*2);g.rotateX(-Math.PI/2);g.translate((x1-x0)/2,0,0);const m=new THREE.Mesh(g,mat({map:tx,roughness:.75,side:THREE.DoubleSide}));m.castShadow=m.receiveShadow=true;return m};
      rig=new THREE.Group();rig.position.set(H.X,Y0+.2,H.Z);world.add(rig);press.rig=rig;
      const back=pm(-OX,-SP);back.position.x=-OX;rig.add(back);spG=new THREE.Group();spG.position.x=-SP;rig.add(spG);spG.add(pm(-SP,SP));
      frG=new THREE.Group();frG.position.x=2*SP;spG.add(frG);frG.add(pm(SP,OX));
      const x=H.ctx;const [b0,d0]=px(H.X-OX,H.Z-OZ);x.clearRect(b0+1,d0+1,OX*20-2,OZ*20-2);H.tex.needsUpdate=true;
      setTimeout(()=>{H.mesh.visible=false;phase='glue';view('cover');br.visible=true;br.position.set(H.X+OX+4,Y0+4,H.Z);glue={cols:24,rows:12,cov:new Uint8Array(24*12)};label('Brush paste over the leather')},900)}
    function paste(h){const lx=h.x-H.X,lz=h.z-H.Z;let n=0;const G2=glue;
      const cw=2*OX/G2.cols*10;let fresh=false;
      if(!G2.mask){G2.mask=document.createElement('canvas');G2.mask.width=pieceCtx.canvas.width;G2.mask.height=pieceCtx.canvas.height}const mx=G2.mask.getContext('2d');
      for(let r=0;r<G2.rows;r++)for(let c=0;c<G2.cols;c++){const cx=-OX+(c+.5)*2*OX/G2.cols,cz=-OZ+(r+.5)*2*OZ/G2.rows,i=r*G2.cols+c;
        if(!G2.cov[i]&&Math.hypot(cx-lx,cz-lz)<3.4){G2.cov[i]=1;fresh=true;mx.fillStyle='rgb(236,226,196)';mx.beginPath();mx.arc((cx+OX)*10,(cz+OZ)*10,cw*1.05,0,7);mx.fill()}
        n+=G2.cov[i]}
      // paste shows as a thin milky sheen over the leather: the glued area is capped at a fixed strength, so overlaps never pile up
      if(fresh){const x=pieceCtx;x.globalAlpha=1;x.drawImage(cleanTex.image,0,0);x.globalAlpha=.22;x.drawImage(G2.mask,0,0);x.globalAlpha=1;pieceTex.forEach(tx=>tx.needsUpdate=true)}
      return n/(G2.cols*G2.rows)}
    function startPlace(){phase='place';br.visible=false;bookHome=new THREE.Vector3(H.X-SP-.25-9,Y0+.2+1.7,H.Z);bk.position.set(bookHome.x,Y0+1.7+.2,H.Z+27);bk.visible=true;label('Drag the sewn book onto the pasted leather')}
    return{frame(dt){t+=dt;stepBed(dt);
        if(phase==='punch'&&aw.visible){const k=aw.userData.hit!==undefined?t-aw.userData.hit:9;const h0=holes[Math.min(next,holes.length-1)];
          if(k<.35)aw.position.y=TOP+4-Math.sin(k/.35*Math.PI)*3.6;else{aw.position.x+=(h0.x+0-aw.position.x)*Math.min(1,dt*8);aw.position.z+=(h0.z-aw.position.z)*Math.min(1,dt*8);aw.position.y=TOP+4}}
        
        if(phase==='fold'||phase==='done'){spG.rotation.z=Math.min(1,fold*2)*Math.PI/2;frG.rotation.z=Math.max(0,fold*2-1)*Math.PI/2}
        if(phase==='done'){const k=t-pT;
          if(k>.5&&!cover){rig.visible=false;
            if(G.makeCover){cover=sky(G.makeCover(b.cover,b.dye));cover.rotation.y=Math.PI;cover.updateMatrixWorld(true);const s4=new THREE.Box3().setFromObject(cover);cover.position.set(bk.position.x-(s4.min.x+s4.max.x)/2,Y0+.2-s4.min.y,bk.position.z-(s4.min.z+s4.max.z)/2);cover.traverse(o=>{if(o.isMesh)o.castShadow=true});world.add(cover);press.cover=cover}
            bk.visible=false;label('Bound','good')}
          if(k>2.4&&!sent){sent=true;label('');nextStep(cutScore)}}
        render(dt)},
      down(p,kb,e){
        if(phase==='punch'||phase==='sew'){const h0=target();if(!h0)return;if(e){const h=hitY(e,TOP);if(!h||Math.hypot(h.x-h0.x,h.z-h0.z)>3){label(phase==='punch'?'Punch at the gold mark':'Pass the needle through the gold-marked hole');return}}
          if(phase==='punch'){aw.position.set(h0.x,TOP+4,h0.z);aw.userData.hit=t;
            const hole=add(new THREE.Mesh(new THREE.CylinderGeometry(.35,.35,.06,12),mat({color:0x120b06})));hole.position.set(h0.x,TOP+.03,h0.z);
            next++;if(next<holes.length){label(`Punched ${next} of ${holes.length}`);lightNext()}else{aw.visible=false;phase='sew';nd.visible=true;label('Sew the string through each hole in turn','good');lightNext()}return}
          // sewing: needle down through the hole, string runs along the top and wraps round the spine
          nd.position.set(h0.x,TOP+2,h0.z);const top=new THREE.Vector3(h0.x,TOP+.15,h0.z);if(last)seg(last,top);if(si>0)wrap(h0);last=top;si++;
          if(si<ORDER.length){label(`Stitch ${si} of ${ORDER.length}`);lightNext()}
          else{lightNext();nd.visible=false;const knot=add(new THREE.Mesh(new THREE.SphereGeometry(.38,12,10),stringM));knot.scale.y=.6;knot.position.set(h0.x-.6,TOP+.2,h0.z);
            seg(knot.position,new THREE.Vector3(h0.x-2.6,TOP+.2,h0.z-1.4),.13);seg(knot.position,new THREE.Vector3(h0.x-2.4,TOP+.2,h0.z+1.7),.13);
            phase='tied';label('Tied off','good');setTimeout(startCut,1800)}
          return}
        if(!e)return;const h=hitY(e,Y0+.2);if(!h)return;
        if(phase==='cut'){drag=true;path.push([]);cutTo(h)}
        else if(phase==='glue'){drag=true;br.position.set(h.x,Y0+.25,h.z)}
        else if(phase==='place'){if(Math.hypot(h.x-bk.position.x,h.z-bk.position.z)<14)drag={dx:bk.position.x-h.x,dz:bk.position.z-h.z}}
        else if(phase==='fold'){if(h.x>H.X+SP-2)drag={x:h.x}}},
      move(p,kb,e){if(!e)return;const h=hitY(e,Y0+.2);if(!h)return;
        if(phase==='cut'){if(drag){cutTo(h);drawHide();const c=coverage();label(`Cut ${Math.round(Math.min(1,c/.97)*100)}%`);if(c>=.97){drag=false;phase='cutdone';finishCut()}}else sh.position.set(h.x,Y0+3,h.z)}
        else if(phase==='glue'){br.position.set(h.x,drag?Y0+.25:Y0+4,h.z);if(drag){const c=paste(h);label(`Pasted ${Math.round(Math.min(1,c/.92)*100)}%`);if(c>=.92){drag=false;label('Pasted','good');setTimeout(startPlace,600)}}}
        else if(phase==='place'&&drag){bk.position.set(h.x+drag.dx,Y0+1.7+1.6,h.z+drag.dz)}
        else if(phase==='fold'&&drag){fold=Math.max(0,Math.min(1,foldBase+(drag.x-h.x)/24));if(fold>=.97){fold=1;drag=null;phase='done';pT=t;label('Folded over','good')}}},
      up(){if(phase==='place'&&drag){drag=null;if(Math.hypot(bk.position.x-bookHome.x,bk.position.z-bookHome.z)<3.5){bk.position.copy(bookHome);phase='fold';[spG,frG].forEach(g=>{const m=g.children.find(o=>o.isMesh);const tx=cleanTex.clone();tx.needsUpdate=true;tx.repeat.copy(m.material.map.repeat);tx.offset.copy(m.material.map.offset);m.material.map=tx;m.material.needsUpdate=true});label('Fold the leather over: drag the free side across the book','good')}else{bk.position.y=Y0+1.7+.2;label('Set it on the leather, spine to the fold line')}return}
        if(phase==='fold'){foldBase=fold}drag=false}};
  };
  P3.reset=function(grade){if(!built)return;view('idle');slideBed(0);tweens.length=0;press.tympan.rotation.y=0;press.frisket.rotation.y=0;if(!grade)press.sheet.visible=false;press.roller.visible=false;press.platen.position.z=press.platenRest;press.screw.rotation.z=0;press.lever.rotation.z=0;
    press.block.visible=false;press.marks.forEach(m=>m.visible=false);press.needle.visible=false;press.hide.mesh.visible=false;press.shears.visible=false;press.brush.visible=false;press.awl.visible=false;if(press.rig){world.remove(press.rig);press.rig=null}press.stitches.forEach(s3=>s3.parent&&s3.parent.remove(s3));press.stitches=[];$('inkDone').hidden=true;$('gauge').hidden=true;
    if(press.cover&&!grade){world.remove(press.cover);press.cover=null}press.stitches.forEach(s3=>s3.parent&&s3.parent.remove(s3));press.stitches=[];
    const x=press.forme.ctx;x.fillStyle='#57524b';x.fillRect(0,0,512,352);x.fillStyle='#b0a89c';for(let r=0;r<11;r++)for(let c=0;c<22;c++){if(r%4===3&&c<8)continue;x.fillRect(c*23.27+3,r*32+7,17,18)}press.forme.tex.needsUpdate=true;
    label(grade?`Printed: ${P.result}`:'',grade?'good':'')};
  P3.show=function(on){showing=on&&P3.ok;if(showing){if(!built&&!press.loading){press.loading=true;build().catch(err=>P3.fail(err))}cancelAnimationFrame(idleRaf);il=performance.now();idleRaf=requestAnimationFrame(idleLoop)}};
  P3.fail=function(err){console.error('3D press failed, using the flat version',err);P3.ok=false;showing=false;c3.hidden=true;cv.hidden=false;$('p3label').textContent='';$('inkDone').hidden=true;$('gauge').hidden=true;$('p3load').textContent='';
    if(P.run){const i=P.run.scores.length;P.run.step=null;startStep(i)}};
  P3.init=function(){};
  c3.addEventListener('pointerdown',e=>{c3.setPointerCapture(e.pointerId);const s2=P.run&&P.run.step;if(s2&&s2.down)s2.down(null,false,e)});
  c3.addEventListener('pointermove',e=>{const s2=P.run&&P.run.step;if(s2&&s2.move)s2.move(null,false,e)});
  c3.addEventListener('pointerup',e=>{const s2=P.run&&P.run.step;if(s2&&s2.up)s2.up(null,false,e)});
  P3.ok=true;c3.hidden=false;cv.hidden=true;view('idle',true);
})();
