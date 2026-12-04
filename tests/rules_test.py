"""Run the C++ rules and the preview's own JS (lifted from preview/index.html) on the same inputs; they must match."""
import os,re,subprocess,sys,tempfile
H=os.path.dirname(os.path.abspath(__file__));html=open(os.path.join(H,'..','preview','index.html'),encoding='utf-8').read()
def line(start):
    m=re.search(r'^'+re.escape(start)+r'.*$',html,re.M);assert m,start;return m.group(0)
sell=re.search(r'^function sell\(i,n\)\{.*?\n\}',html,re.M|re.S).group(0)
js='\n'.join([line('const TAG='),line('const visible='),line('const LEVELS='),line('const REPM='),line('const GRADE='),line('const level='),
  line('function bookValue('),line('function needs('),line('function weekLimit('),line('function saleFactor('),sell])
js=re.sub(r'save\(\);.*renderPrint\(\);','',sell and js,flags=re.S).replace('const GRADE={Fine:1.1,Good:1,Smudged:.85},MINCH=500;','const GRADE={Fine:1.1,Good:1,Smudged:.85};')
drv=r'''
let state={xp:0,sold:{},everSold:{},gold:0,stock:[],lib:[]};let PAGES=1;const pagesOf=b=>PAGES;const toast=()=>{};
const out=[];const P=(...a)=>out.push(a.join(' '));
for(const t of ["Plain text.","<p align='center'><font size='40'>Title</font></p><br>Body <b>bold</b> <i>it</i>[pagebreak]x","<P ALIGN=\"left\">mixed <U>case</U></p><br/>","no <tags> here <b >x"])P('vis',visible(t).length);
for(const xp of [0,9,10,59,100,699,700,5000]){state.xp=xp;P('lvl',level())}
for(const v of [500,1234,40000])for(let l=0;l<10;l++)for(const g of ['Fine','Good','Smudged']){state.xp=LEVELS[l][0];P('val',bookValue({text:'x'.repeat(v)},g))}
for(const l of [0,4,9])for(let s=0;s<14;s++){state.xp=LEVELS[l][0];state.sold={T:s};P('sf',saleFactor('T').toFixed(6))}
for(const p of [1,7,33])for(const n of [1,4,10,11,25]){PAGES=p;const d=needs({},n);P('need',d.paper,d.ink,d.charcoal,d.strips,d.leather)}
for(const xp0 of [0,25,690])for(const n of [1,6,15]){const fresh=xp0===25;state={xp:xp0,gold:0,sold:fresh?{}:{T:2},everSold:fresh?{}:{T:2},stock:[{book:0,grade:'Fine',n:99}],lib:[{title:'T',text:'x'.repeat(2345)}]};
  sell(0,n);P('sell',state.gold,state.xp-xp0,state.xp)}
for(const a of [49.9,50,79.99,80])P('grade',a>=80?'Fine':a>=50?'Good':'Smudged');
console.log(out.join('\n'));'''
d=tempfile.mkdtemp();exe=os.path.join(d,'t')
subprocess.run(['g++','-std=c++20','-O1','-o',exe,os.path.join(H,'rules_test.cpp'),os.path.join(H,'..','src','Rules.cpp')],check=True)
c=subprocess.run([exe],capture_output=True,text=True,check=True).stdout.split('\n')
open(os.path.join(d,'r.js'),'w').write(js+drv)
j=subprocess.run(['node',os.path.join(d,'r.js')],capture_output=True,text=True,check=True).stdout.split('\n')
bad=[(a,b) for a,b in zip(c,j) if a!=b]
print(len([x for x in c if x]),'checks;',len(c)==len(j) and not bad and 'C++ matches the preview' or ('MISMATCH',bad[:10],len(c),len(j)))
sys.exit(1 if bad or len(c)!=len(j) else 0)
