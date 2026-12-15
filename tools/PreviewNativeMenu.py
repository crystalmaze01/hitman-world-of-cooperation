"""Build the standalone navigation preview from the installed menu definitions."""
from pathlib import Path
import json
import argparse
import base64
import os
from urllib.parse import quote

ROOT=Path(__file__).resolve().parents[1]
def pages(language):
    base=ROOT/'NativeMenu'/language/'SMF'
    result=[]
    for folder in ('WorldOfCooperationMenu','WorldOfCooperationPause'):
        path,=list((base/folder/'content'/'chunk0').glob('*.JSON.patch.json'))
        page=json.loads(path.read_text('utf-8'))['patch'][0]['value']
        result.append(page['children'][0]['children'])
    return result

def render(reference=''):
    config=json.dumps({lang: pages(lang) for lang in ('ru','en')},ensure_ascii=False)
    art={key:'data:image/png;base64,'+base64.b64encode((ROOT/'tools/tile-art'/(key+'.png')).read_bytes()).decode('ascii')
         for key in ('mission','controls')}
    return TEMPLATE.replace('/*ART*/',json.dumps(art)).replace('/*MENU*/',config.replace('<',r'\u003c')).replace('/*REFERENCE*/',json.dumps(reference))

TEMPLATE=r'''<!doctype html>
<html lang="ru"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; img-src file: data:; script-src 'unsafe-inline'; style-src 'unsafe-inline'">
<title>World of Cooperation / Build 29 · Revision 88 · Menu preview</title>
<style>
*{box-sizing:border-box}
:root{--accent:#ed0019;--ink:#13161b;--panel:#25282e;--gap:clamp(4px,.48vw,10px)}
body{margin:0;color:white;background:linear-gradient(116deg,#16191c 0%,#282d33 60%,#191d23);font:500 16px/1.2 'Segoe UI',Arial,sans-serif;min-height:100vh;display:flex;flex-direction:column}
button{color:inherit;border:0;cursor:pointer;font:inherit;background:transparent;text-align:left;padding:0}
button:focus-visible{outline:2px solid white;outline-offset:3px}
nav,footer{display:flex;align-items:center;gap:12px;padding:0 5vw;background:#0d1014e0;min-height:clamp(46px,8.7vh,68px);font-size:clamp(12px,1vw,20px);font-weight:650;text-transform:uppercase}
nav span{font-weight:900;letter-spacing:.24em;font-size:1.5em}
nav b{letter-spacing:.1em;color:#e3e5e9;font-size:.86em}
nav button{padding:10px;font-weight:700}
nav button:hover,footer button:hover{background:#373a42}
.spacer{flex:1}
main{width:90vw;max-width:1840px;margin:auto;padding:1.75vh 0}
header{display:flex;align-items:center;gap:6px;margin-bottom:1.8vw}
header button{background:#171a1ec7;min-width:16%;font-size:clamp(13px,1.1vw,21px);text-transform:uppercase;padding:1em 1.5em;font-weight:650}
header button:hover{background:#444b53}
header button[aria-pressed=true]{background:var(--accent)}
#grid{display:grid;grid-template-columns:repeat(10,1fr);grid-template-rows:repeat(2,1fr);gap:var(--gap);height:clamp(250px,min(30vw,52vh),580px)}
.tile{display:flex;flex-direction:column;position:relative;overflow:hidden;background:#15191e;box-shadow:0 6px 12px #0001}
.art{flex:1;min-height:0;position:relative;overflow:hidden;display:flex;justify-content:center;align-items:center;background:linear-gradient(128deg,#aeb3b7,#e3e5e5);color:#22252a}
.art:before{content:'';position:absolute;inset:0;background:linear-gradient(135deg,#fff1 48%,transparent 48%),linear-gradient(315deg,#0002 22%,transparent 22%)}
.art img{position:absolute;max-width:none;pointer-events:none;user-select:none;background:#191c21}
.art svg{position:relative;width:67%;height:78%}
.tile:nth-child(2) .art,.tile:nth-child(4) .art,.tile:nth-child(5) .art{background:linear-gradient(136deg,#3b4149,#171a1d);color:#f3f5f5}
.strip{padding:.52vw .74vw;display:flex;gap:.6vw;align-items:center;background:#101319;min-height:4.7vw}
.strip svg{width:2.2vw;height:2.2vw;flex:none}
.strip span{display:flex;flex-direction:column;min-width:0}
.strip small{color:#c3c6cb;font-size:clamp(9px,.8vw,16px);text-transform:uppercase}
.strip b{font-size:clamp(12px,1.25vw,25px);text-transform:uppercase;font-weight:700}
.tile.active .strip{background:var(--accent)}
.tile.active .strip small{color:white}
.tile.active .art{box-shadow:inset 0 0 0 3px var(--accent)}
.tile.active{outline-color:var(--accent)}
#headline{display:flex;align-items:center;gap:1vw;margin-top:1.8vw;height:min(6.4vw,11vh);text-transform:uppercase}
#headline svg{width:min(5vw,9vh);height:min(5vw,9vh)}
#headline small{font-size:clamp(12px,1.3vw,26px);color:#c8cbd0}
#headline b{font-size:clamp(22px,3vw,62px);display:block;letter-spacing:-.03em}
footer{min-height:clamp(40px,6.6vh,55px);gap:20px;letter-spacing:.02em}
footer span{font-size:.84em;color:#d6d7da;letter-spacing:.04em}
footer button{padding:9px}
dialog{background:transparent;padding:5px;border:0;color:white;width:min(53vw,850px);max-width:94vw;max-height:92vh}
dialog::backdrop{background:#000a;backdrop-filter:blur(2px)}
article{background:var(--panel);padding:clamp(16px,2.1vw,40px);margin-bottom:10px}
h1{font-size:clamp(21px,2.35vw,46px);text-transform:uppercase;margin:0 0 1.2vw;line-height:1.05}
p{font-size:clamp(15px,1.18vw,22px);margin:0;line-height:1.4;color:#ecedf0}
#buttons button{background:#25282e;width:100%;margin-bottom:4px;padding:.76em .9em;font-size:clamp(14px,1.2vw,24px);text-transform:uppercase;font-weight:680;display:flex;gap:1em;align-items:center}
#buttons button:before{content:'›';font:bold 1.34em/1 Arial;width:1em;text-align:center}
#buttons button:last-child:before{content:'×';background:white;color:var(--ink);border-radius:1px}
#buttons button:focus{background:var(--accent);outline:0}
#buttons button:focus:last-child:before{color:var(--accent)}
@media(max-width:980px){
#grid{grid-template-columns:repeat(2,1fr);grid-template-rows:repeat(3,minmax(120px,20vh));height:auto}
.tile{grid-column:auto!important;grid-row:auto!important}
.strip{min-height:45px;padding:6px 10px;gap:8px}.strip svg{width:21px;height:21px}
dialog{width:92vw} #headline{height:60px} nav b,footer .hint{display:none}
footer{gap:4px;flex-wrap:wrap}nav{gap:6px;min-height:52px}header{margin-bottom:16px}
}
@media(max-width:470px){.strip svg{display:none}.strip b{font-size:11px}nav button{padding:6px}header button{padding:12px}}
</style>
<nav><span>HITMAN</span><b>World of Cooperation</b><div class="spacer"></div><button id="lang">EN</button></nav>
<main><header><button id="main"></button><button id="pause"></button></header>
<section id="grid"></section><div id="headline"></div></main>
<footer><span id="label"></span><div class="spacer"></div><span class="hint" id="hint"></span><button id="about">BUILD 29 / REV 88</button></footer>
<dialog id="modal" aria-labelledby="dialogtitle"><article><h1 id="dialogtitle"></h1><p id="desc"></p></article><div id="buttons"></div></dialog>
<script>
const data=/*MENU*/;
const reference=/*REFERENCE*/;
// Slots in a 16:9 screenshot at the standard hub scale, in 2560 x 1440 units.
// Keep the original file local. Only the four unlabelled tile areas are visible.
const slots={host:[111,313,929,607],join:[1050,313,444,607],play:[1519,313,460,255],
             settings:[1993,313,455,255]};
const $=id=>document.getElementById(id);
const art={
host:'<path fill="currentColor" stroke="none" d="M37 18h17l-3 10H40zm3 13h11l5 36-10 15-11-15zM12 80V43q0-9 12-13l9-3-7 12 9 30-7 11zm45-53 11 4q10 3 10 12v37H63l-6-11 8-30z"/><path d="M78 11v22M67 22h22" stroke-width="5"/>',
join:'<path d="M41 14h41v72H41M9 50h53M41 29l21 21-21 21" stroke-width="6"/>',
play:'<circle cx="36" cy="33" r="13"/><path d="M10 80v-9a26 18 0 0152 0v9zm49-59a13 13 0 110 24m9 10q22 1 22 17v8H73"/>',
mission:'<path d="M30 20H17v65h66V20H70M37 13h26v15H37zM30 47h38M30 59h38M30 71h19"/>',
settings:'<path d="M10 25h18m15 0h47M10 50h48m15 0h17M10 75h26m15 0h39"/><circle cx="35" cy="25" r="7"/><circle cx="65" cy="50" r="7"/><circle cx="43" cy="75" r="7"/>',
controls:'<rect x="5" y="23" width="90" height="54" rx="3"/><path stroke-width="6" stroke-dasharray="7 5" d="M17 37h70M17 49h70"/><path stroke-width="5" d="M28 62h44"/>'};
function svg(key){return '<svg viewBox="0 0 100 100" fill="none" stroke="currentColor" stroke-width="4" aria-hidden="true">'+art[key]+'</svg>'}
let locale='ru',pause=0,selected=0;
const tr=(a,b)=>locale==='ru'?a:b;
const modal=$('modal'),buttons=$('buttons');
function btn(text,handler){
 let b=document.createElement('button');b.textContent=text;b.onclick=handler;
 b.onpointermove=()=>b.focus({preventScroll:true});buttons.appendChild(b);
}
function display(title,body,items){
 $('dialogtitle').textContent=title;$('desc').textContent=body;buttons.replaceChildren();
 items.forEach(item=>btn(item.label,item.run));if(!modal.open)modal.showModal();buttons.firstChild.focus();
}
function close(){modal.close();$('grid').children[selected].focus({preventScroll:true})}
function info(title,text){display(title,text,[{label:tr('Назад','Back'),run:close}])}
function show(action,caption,parent){
 let menu=action['show-modal'];
 if(menu){
   let c=menu.config;
   display(c.data.title,c.data.description,c.buttons.map((b,i)=>({
    label:b.label,run:b.type==='cancel'?close:()=>show(menu.onbutton[i],b.label,c.data.title)
   })));return;
 }
 const name=action['fire-page-pin'].name.split('_').slice(1).join('_');
 const change=/_on$|_off$/.test(name);
 const message=change?parent+' / '+(name.endsWith('_on')?tr('ВКЛ.','ON'):tr('ВЫКЛ.','OFF')):caption;
 info(message,change?tr('В игре выбор сохранится на этом ПК. В просмотре настройки не меняются.','The game saves this choice on this PC. Preview settings are temporary.'):
 tr('В игре эта кнопка передаёт команду моду. В просмотре соединения, буфер обмена и файлы не затрагиваются.','The game sends this choice to the mod. Preview leaves connections, clipboard and files untouched.'));
}
function paint(){
 document.documentElement.lang=locale;
 $('label').textContent=tr('Предпросмотр меню','Menu preview');$('lang').textContent=tr('EN','RU');
 $('hint').textContent=tr('Стрелки   /   Enter   /   Esc','Arrows   /   Enter   /   Esc');
 $('main').textContent=tr('Главное меню','Main menu');$('pause').textContent=tr('Пауза','Pause');
 $('main').setAttribute('aria-pressed',!pause);$('pause').setAttribute('aria-pressed',!!pause);
 let grid=$('grid');grid.replaceChildren();
 data[locale][pause].forEach((t,i)=>{
  const key=t.id.split('_').pop(),d=t.data,b=document.createElement('button');
  b.dataset.tile=key;b.className='tile';b.style.gridColumn=(t.col+1)+' / span '+t.ncols;
  b.style.gridRow=(1+t.row/1.5)+' / span '+(t.nrows/1.5);
  b.innerHTML='<div class="art">'+svg(key)+'</div><div class="strip">'+svg(key)+'<span><small></small><b></b></span></div>';
  if(photos[key]){
   const im=new Image();
   im.alt='';im.draggable=false;
   im.style.cssText='width:100%;height:100%;inset:0;object-fit:cover;object-position:50% '+(key==='controls'?55:50)+'%';
   b.querySelector('.art').replaceChildren(im);im.src=photos[key];
  } else if(reference && slots[key]){
   let [x,y,w,h]=slots[key],im=new Image();
   im.alt='';im.draggable=false;im.onerror=()=>im.remove();
   im.style.cssText='width:'+256000/w+'%;height:'+144000/h+'%;left:'+(-x*100/w)+'%;top:'+(-y*100/h)+'%';
   b.querySelector('.art').appendChild(im);im.src=reference;
  }
  b.querySelector('small').textContent=d.header;b.querySelector('b').textContent=d.title;
  b.onfocus=b.onmouseenter=()=>{
   grid.children[selected]?.classList.remove('active');selected=i;b.classList.add('active');
   $('headline').innerHTML=svg(key)+'<div><small></small><b></b></div>';
   $('headline').querySelector('small').textContent=d.header;$('headline').querySelector('b').textContent=d.title;
  };
  b.onclick=()=>{b.onfocus();show(t.actions.accept,d.title)};grid.appendChild(b);
 });grid.children[selected].onfocus();
}
$('lang').onclick=()=>{locale=tr('en','ru');paint()};
$('main').onclick=()=>{pause=0;paint()};$('pause').onclick=()=>{pause=1;paint()};
$('about').onclick=()=>info('World of Cooperation',tr('Здесь показаны подписи и действия из файлов мода. Размеры окон и значки условны. В игре их рисует HITMAN.','Labels and choices come from the mod files. Window sizes, icons and backgrounds are illustrative. HITMAN draws the in-game version.'));
modal.oncancel=e=>{e.preventDefault();close()};
document.onkeydown=e=>{
 let k=e.key;if(!k.startsWith('Arrow'))return;e.preventDefault();
 if(modal.open){
  let a=[...buttons.children];a[(a.indexOf(document.activeElement)+a.length+(['ArrowUp','ArrowLeft'].includes(k)?-1:1))%a.length].focus();
 }else{
  let moves={ArrowRight:[1,2,4,5,4,5],ArrowLeft:[0,0,1,1,2,3],ArrowUp:[0,1,2,2,4,4],ArrowDown:[0,1,3,3,5,5]};
  let index=matchMedia('(max-width:980px)').matches?Math.max(0,Math.min(5,selected+({ArrowUp:-2,ArrowDown:2,ArrowLeft:-1,ArrowRight:1})[k])):moves[k][selected];
  $('grid').children[index].focus();
 }
};
const photos=/*ART*/;
paint();
// Use the same image composition for the 16:9 game texture and the preview.
if(!reference && ['#mission-icon','#controls-icon'].includes(location.hash)){
 const key=location.hash.slice(1,-5);
 const button=document.querySelector('[data-tile="'+key+'"]');
 button.onmouseenter=null;
 button.style.cssText='position:fixed;inset:0;width:100vw;height:100vh;z-index:99;box-shadow:none';
 button.querySelector('.strip').hidden=true;
 button.querySelector('.strip').style.display='none';
}
if(location.hash==='#settings')$('grid').children[4].click();
if(location.hash==='#session')$('grid').children[2].click();
</script></html>'''

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('out',type=Path)
    parser.add_argument('--reference',type=Path,help='Optional local 16:9 screenshot from the co-op tab. Keep the resulting relative link private.')
    args=parser.parse_args()
    reference=''
    if args.reference:
        path=args.reference.resolve(strict=True)
        if path.suffix.lower() not in ('.png','.jpg','.jpeg') or path==args.out.resolve():
            parser.error('Use a separate PNG or JPEG file')
        reference=quote(Path(os.path.relpath(path,args.out.resolve().parent)).as_posix(),safe='/')
    args.out.write_text(render(reference),encoding='utf-8')
