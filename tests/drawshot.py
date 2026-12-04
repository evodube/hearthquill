"""Rasterise an ImGui draw-data dump (tests/editor_test.cpp shot) with WebGL in Chromium -> PNG."""
import asyncio, base64, json, sys
from playwright.async_api import async_playwright
d = json.load(open(sys.argv[1])); atlas = open(sys.argv[1] + '.rgba', 'rb').read()
JS = r"""async ([d,atlasB64])=>{const c=document.createElement('canvas');c.width=1500;c.height=950;document.body.appendChild(c);
const g=c.getContext('webgl',{preserveDrawingBuffer:true});g.getExtension('OES_element_index_uint');
const sh=(t,s)=>{const x=g.createShader(t);g.shaderSource(x,s);g.compileShader(x);return x};const p=g.createProgram();
g.attachShader(p,sh(g.VERTEX_SHADER,'attribute vec2 a;attribute vec2 u;attribute vec4 k;varying vec2 U;varying vec4 K;uniform vec2 S;void main(){U=u;K=k;gl_Position=vec4(a.x/S.x*2.-1.,1.-a.y/S.y*2.,0,1);}'));
g.attachShader(p,sh(g.FRAGMENT_SHADER,'precision mediump float;varying vec2 U;varying vec4 K;uniform sampler2D T;void main(){gl_FragColor=K*texture2D(T,U);}'));
g.linkProgram(p);g.useProgram(p);g.uniform2f(g.getUniformLocation(p,'S'),1500,950);
const raw=Uint8Array.from(atob(atlasB64),ch=>ch.charCodeAt(0));const t=g.createTexture();g.bindTexture(g.TEXTURE_2D,t);
g.texImage2D(g.TEXTURE_2D,0,g.RGBA,d.w,d.h,0,g.RGBA,g.UNSIGNED_BYTE,raw);g.texParameteri(g.TEXTURE_2D,g.TEXTURE_MIN_FILTER,g.LINEAR);g.texParameteri(g.TEXTURE_2D,g.TEXTURE_WRAP_S,g.CLAMP_TO_EDGE);g.texParameteri(g.TEXTURE_2D,g.TEXTURE_WRAP_T,g.CLAMP_TO_EDGE);
g.clearColor(.09,.067,.047,1);g.clear(g.COLOR_BUFFER_BIT);g.enable(g.BLEND);g.blendFunc(g.SRC_ALPHA,g.ONE_MINUS_SRC_ALPHA);g.enable(g.SCISSOR_TEST);
for(const L of d.lists){const n=L.v.length/5,pos=new Float32Array(n*2),uv=new Float32Array(n*2),col=new Uint8Array(n*4);
 for(let i=0;i<n;i++){pos[i*2]=L.v[i*5];pos[i*2+1]=L.v[i*5+1];uv[i*2]=L.v[i*5+2];uv[i*2+1]=L.v[i*5+3];const q=L.v[i*5+4];col[i*4]=q&255;col[i*4+1]=q>>>8&255;col[i*4+2]=q>>>16&255;col[i*4+3]=q>>>24&255}
 const bind=(name,arr,sz,type,norm)=>{const b=g.createBuffer();g.bindBuffer(g.ARRAY_BUFFER,b);g.bufferData(g.ARRAY_BUFFER,arr,g.STATIC_DRAW);const l=g.getAttribLocation(p,name);g.enableVertexAttribArray(l);g.vertexAttribPointer(l,sz,type,norm,0,0)};
 bind('a',pos,2,g.FLOAT,false);bind('u',uv,2,g.FLOAT,false);bind('k',col,4,g.UNSIGNED_BYTE,true);
 const ib=g.createBuffer();g.bindBuffer(g.ELEMENT_ARRAY_BUFFER,ib);g.bufferData(g.ELEMENT_ARRAY_BUFFER,new Uint32Array(L.i),g.STATIC_DRAW);
 for(const [x0,y0,x1,y1,cnt,off] of L.c){if(!cnt)continue;g.scissor(x0,950-y1,Math.max(0,x1-x0),Math.max(0,y1-y0));g.drawElements(g.TRIANGLES,cnt,g.UNSIGNED_INT,off*4)}}
return c.toDataURL('image/png')}"""
async def main():
    async with async_playwright() as p:
        b = await p.chromium.launch(args=['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader']); pg = await b.new_page(viewport={'width': 1500, 'height': 950})
        url = await pg.evaluate(JS, [d, base64.b64encode(atlas).decode()])
        open(sys.argv[2], 'wb').write(base64.b64decode(url.split(',')[1])); await b.close()
asyncio.run(main())
