// Web settings page, styled after the iOS Settings app (Apple Human Interface Guidelines).
#pragma once
#include <pgmspace.h>

const char INDEX_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="de">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="color-scheme" content="light dark">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-title" content="JADE">
<meta name="theme-color" content="#f2f2f7" media="(prefers-color-scheme: light)">
<meta name="theme-color" content="#000000" media="(prefers-color-scheme: dark)">
<title>JADE</title>
<style>
:root{--bg:#f2f2f7;--cell:#fff;--label:#000;--sec:rgba(60,60,67,.6);--ter:rgba(60,60,67,.3);--sep:rgba(60,60,67,.29);
--blue:#007aff;--green:#34c759;--red:#ff3b30;--fill:rgba(120,120,128,.16);--fill2:rgba(118,118,128,.12)}
@media (prefers-color-scheme:dark){:root{--bg:#000;--cell:#1c1c1e;--label:#fff;--sec:rgba(235,235,245,.6);--ter:rgba(235,235,245,.3);
--sep:rgba(84,84,88,.65);--blue:#0a84ff;--green:#30d158;--red:#ff453a;--fill:rgba(120,120,128,.32);--fill2:rgba(118,118,128,.24)}}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html{-webkit-text-size-adjust:100%}
body{margin:0;background:var(--bg);color:var(--label);
font:17px/22px -apple-system,BlinkMacSystemFont,"SF Pro Text","Helvetica Neue",Helvetica,Arial,sans-serif;
letter-spacing:-.41px;-webkit-font-smoothing:antialiased;
padding:env(safe-area-inset-top) env(safe-area-inset-right) calc(48px + env(safe-area-inset-bottom)) env(safe-area-inset-left)}
main{max-width:600px;margin:0 auto;padding:0 16px}
h1{font:700 34px/41px -apple-system,BlinkMacSystemFont,"SF Pro Display","Helvetica Neue",sans-serif;letter-spacing:.37px;margin:44px 4px 18px}
h2{font-size:13px;line-height:18px;font-weight:400;letter-spacing:-.08px;color:var(--sec);margin:30px 16px 7px}
.foot{font-size:13px;line-height:18px;letter-spacing:-.08px;color:var(--sec);margin:7px 16px 0}
.device{background:#000;border-radius:22px;padding:18px;box-shadow:0 0 0 1px rgba(255,255,255,.06) inset,0 12px 32px rgba(0,0,0,.18)}
.device canvas{display:block;width:100%;height:auto;aspect-ratio:2/1;filter:drop-shadow(0 0 3px rgba(190,225,255,.35))}
.caption{display:flex;justify-content:space-between;margin:9px 16px 0;font-size:13px;line-height:18px;color:var(--sec)}
.live::before{content:"";display:inline-block;width:7px;height:7px;border-radius:50%;background:var(--green);margin-right:6px;vertical-align:1px}
.live.off::before{background:var(--ter)}
.group{background:var(--cell);border-radius:10px;overflow:hidden}
.row{display:flex;align-items:center;gap:12px;min-height:44px;padding:8px 16px;position:relative;width:100%;
background:none;border:0;color:inherit;font:inherit;letter-spacing:inherit;text-align:left}
.row+.row::before{content:"";position:absolute;top:0;left:16px;right:0;border-top:.5px solid var(--sep)}
.t{flex:1;min-width:0}
.t small{display:block;font-size:13px;line-height:18px;letter-spacing:-.08px;color:var(--sec);margin-top:1px;
overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.t small.err{color:var(--red)}
.v{color:var(--sec);text-align:right}
input.f{flex:1;min-width:0;border:0;background:none;color:var(--sec);font:inherit;letter-spacing:inherit;text-align:right;outline:none;padding:0}
input.f:focus{color:var(--label)}
input.f::placeholder{color:var(--ter)}
.sw{appearance:none;-webkit-appearance:none;flex:none;width:51px;height:31px;margin:0;border-radius:16px;background:var(--fill);
position:relative;cursor:pointer;transition:background-color .25s}
.sw::after{content:"";position:absolute;top:2px;left:2px;width:27px;height:27px;border-radius:50%;background:#fff;
box-shadow:0 3px 8px rgba(0,0,0,.15),0 3px 1px rgba(0,0,0,.06);transition:transform .3s cubic-bezier(.25,.8,.35,1)}
.sw:checked{background:var(--green)}
.sw:checked::after{transform:translateX(20px)}
.num{width:3ch;border:0;background:none;color:var(--label);font:inherit;text-align:right;outline:none;padding:0;-moz-appearance:textfield}
.num::-webkit-inner-spin-button,.num::-webkit-outer-spin-button{-webkit-appearance:none;margin:0}
.unit{color:var(--sec);margin-left:-8px}
.step{display:flex;flex:none;background:var(--fill2);border-radius:8px;height:32px}
.step button{width:47px;border:0;background:none;color:var(--label);font-size:24px;font-weight:300;line-height:32px;padding:0;cursor:pointer;border-radius:8px}
.step button+button{border-left:.5px solid var(--sep);border-radius:0 8px 8px 0}
.step button:active{background:var(--fill)}
.slider{gap:14px}
.slider svg{flex:none;color:var(--sec)}
input[type=range]{flex:1;-webkit-appearance:none;appearance:none;height:4px;border-radius:2px;margin:0;outline:none;
background:linear-gradient(var(--blue),var(--blue)) 0/var(--p,50%) 100% no-repeat,var(--fill)}
input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:28px;height:28px;border-radius:50%;background:#fff;
box-shadow:0 .5px 4px rgba(0,0,0,.12),0 6px 13px rgba(0,0,0,.12);cursor:pointer}
input[type=range]::-moz-range-thumb{width:28px;height:28px;border:0;border-radius:50%;background:#fff;box-shadow:0 .5px 4px rgba(0,0,0,.12),0 6px 13px rgba(0,0,0,.12)}
.btn{justify-content:center;color:var(--red);cursor:pointer}
.btn:active{background:var(--fill2)}
:focus-visible{outline:2px solid var(--blue);outline-offset:2px}
#toast{position:fixed;left:50%;bottom:calc(28px + env(safe-area-inset-bottom));transform:translate(-50%,16px);opacity:0;
padding:10px 18px;border-radius:20px;font-size:15px;font-weight:600;color:var(--label);pointer-events:none;
background:rgba(242,242,247,.8);-webkit-backdrop-filter:saturate(180%) blur(20px);backdrop-filter:saturate(180%) blur(20px);
box-shadow:0 8px 24px rgba(0,0,0,.14);transition:opacity .25s,transform .35s cubic-bezier(.25,.8,.35,1)}
@media (prefers-color-scheme:dark){#toast{background:rgba(44,44,46,.8)}}
#toast.show{opacity:1;transform:translate(-50%,0)}
@media (prefers-reduced-motion:reduce){*{transition:none!important}}
</style>
</head>
<body>
<main>
<h1>JADE</h1>

<div class="device"><canvas id="oled" width="512" height="256" role="img" aria-label="Live-Ansicht des Displays"></canvas></div>
<div class="caption"><span class="live off" id="live">Live</span><span id="net"></span></div>

<h2>Seiten</h2>
<div class="group" id="pages"></div>
<p class="foot">Das Display zeigt die eingeschalteten Seiten nacheinander.</p>

<h2>Wechsel</h2>
<div class="group">
  <div class="row">
    <label class="t" for="sec">Anzeigedauer pro Seite</label>
    <input class="num" id="sec" type="number" inputmode="numeric" min="2" max="60" aria-label="Sekunden pro Seite"><span class="unit">s</span>
    <div class="step"><button id="dec" aria-label="Kürzer">−</button><button id="inc" aria-label="Länger">+</button></div>
  </div>
</div>
<p class="foot">2 bis 60 Sekunden.</p>

<h2>Helligkeit</h2>
<div class="group">
  <div class="row slider">
    <svg width="15" height="15" viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="4" fill="currentColor"/><g stroke="currentColor" stroke-width="2" stroke-linecap="round"><path d="M12 3v1M12 20v1M3 12h1M20 12h1M5.6 5.6l.7.7M17.7 17.7l.7.7M5.6 18.4l.7-.7M17.7 6.3l.7-.7"/></g></svg>
    <input id="br" type="range" min="0" max="255" aria-label="Helligkeit">
    <svg width="22" height="22" viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="5" fill="currentColor"/><g stroke="currentColor" stroke-width="2" stroke-linecap="round"><path d="M12 1.5v2.5M12 20v2.5M1.5 12H4M20 12h2.5M4.6 4.6l1.8 1.8M17.6 17.6l1.8 1.8M4.6 19.4l1.8-1.8M17.6 6.4l1.8-1.8"/></g></svg>
  </div>
</div>

<h2>Wetter-Standort</h2>
<div class="group">
  <label class="row"><span class="t">Name</span><input class="f" id="place" maxlength="14" autocomplete="off"></label>
  <label class="row"><span class="t">Breitengrad</span><input class="f" id="lat" inputmode="decimal" autocomplete="off"></label>
  <label class="row"><span class="t">Längengrad</span><input class="f" id="lon" inputmode="decimal" autocomplete="off"></label>
</div>
<p class="foot">Koordinaten zeigt Apple Karten an, wenn du einen Ort antippst und nach unten scrollst.</p>

<h2>Netzwerk</h2>
<div class="group">
  <label class="row"><span class="t">FRITZ!Box</span><input class="f" id="router" placeholder="Automatisch" autocomplete="off"></label>
  <div class="row"><span class="t">WLAN</span><span class="v" id="ssid"></span></div>
  <div class="row"><span class="t">Signal</span><span class="v" id="rssi"></span></div>
  <div class="row"><span class="t">IP-Adresse</span><span class="v" id="ip"></span></div>
  <div class="row"><span class="t">Läuft seit</span><span class="v" id="up"></span></div>
  <div class="row"><span class="t">Freier Speicher</span><span class="v" id="heap"></span></div>
</div>

<h2></h2>
<div class="group"><button class="row btn" id="wifi">WLAN neu einrichten</button></div>
<p class="foot">Löscht den WLAN-Zugang. Danach öffnet das Display den Hotspot „JADE-Setup“.</p>
</main>
<div id="toast" role="status" aria-live="polite"></div>

<script>
const $=s=>document.querySelector(s);
let st,built=false,secTimer,toastTimer;

function toast(t){const e=$('#toast');e.textContent=t;e.classList.add('show');clearTimeout(toastTimer);toastTimer=setTimeout(()=>e.classList.remove('show'),1400)}
function setVal(id,v){const e=$(id);if(document.activeElement!==e)e.value=v}
function paintRange(){const r=$('#br');r.style.setProperty('--p',(r.value/255*100)+'%')}
function signal(r){return (r>-60?'Ausgezeichnet':r>-70?'Gut':r>-80?'Mittel':'Schwach')+' ('+r+' dBm)'}
function uptime(s){const d=Math.floor(s/86400),h=Math.floor(s%86400/3600),m=Math.floor(s%3600/60);
  return d?d+(d==1?' Tag ':' Tagen ')+h+' Std.':h?h+' Std. '+m+' Min.':m+' Min.'}

function build(){
  const g=$('#pages');
  st.pages.forEach((p,i)=>{
    const l=document.createElement('label');l.className='row';
    l.innerHTML='<span class="t"><span></span><small></small></span><input type="checkbox" class="sw">';
    l.querySelector('.t>span').textContent=p.n;
    const sw=l.querySelector('.sw');sw.setAttribute('aria-label',p.n+' anzeigen');
    sw.onchange=()=>save({['p_'+p.k]:sw.checked?1:0},sw.checked?p.n+' eingeschaltet':p.n+' ausgeschaltet');
    g.appendChild(l);
  });
  built=true;
}

function render(){
  if(!built)build();
  const rows=$('#pages').children;
  st.pages.forEach((p,i)=>{
    const sm=rows[i].querySelector('small'),sw=rows[i].querySelector('.sw');
    sm.textContent=p.e?p.s:(p.v||p.s);sm.className=p.e?'err':'';sm.title=p.s;
    if(document.activeElement!==sw)sw.checked=p.on;
  });
  setVal('#sec',st.cfg.sec);setVal('#place',st.cfg.place);setVal('#router',st.cfg.router);
  setVal('#lat',st.cfg.lat.replace('.',','));setVal('#lon',st.cfg.lon.replace('.',','));
  if(document.activeElement!==$('#br')){$('#br').value=st.cfg.br;paintRange()}
  $('#ssid').textContent=st.sys.ssid;$('#rssi').textContent=signal(st.sys.rssi);$('#ip').textContent=st.sys.ip;
  $('#up').textContent=uptime(st.sys.up);$('#heap').textContent=(st.sys.heap/1024).toFixed(1).replace('.',',')+' KB';
  $('#net').textContent=st.sys.ip;
}

async function load(){try{const r=await fetch('/api/state',{cache:'no-store'});st=await r.json();render()}catch(e){}}

async function save(o,msg){
  try{
    const r=await fetch('/api/config',{method:'POST',body:new URLSearchParams(o)});
    if(!r.ok)throw 0;st=await r.json();render();toast(msg||'Gespeichert');
  }catch(e){toast('Nicht gespeichert – Display nicht erreichbar')}
}

function setSec(v){v=Math.max(2,Math.min(60,v|0||5));$('#sec').value=v;clearTimeout(secTimer);
  secTimer=setTimeout(()=>save({sec:v},v+' Sekunden pro Seite'),450)}
$('#dec').onclick=()=>setSec(+$('#sec').value-1);
$('#inc').onclick=()=>setSec(+$('#sec').value+1);
$('#sec').onchange=()=>setSec(+$('#sec').value);
$('#br').oninput=paintRange;
$('#br').onchange=()=>save({br:$('#br').value},'Helligkeit gespeichert');
['place','lat','lon','router'].forEach(k=>{const e=$('#'+k);
  e.onchange=()=>save({[k]:e.value.trim()});
  e.onkeydown=ev=>{if(ev.key==='Enter')e.blur()}});
$('#wifi').onclick=async()=>{
  if(!confirm('WLAN-Zugang löschen? Das Display ist danach nicht mehr erreichbar, bis du es über den Hotspot „JADE-Setup“ neu verbindest.'))return;
  try{await fetch('/wifi',{method:'POST'})}catch(e){}
  toast('Display startet neu');
};

// live preview: 128x64 frame buffer, 8 pages of 128 column bytes, LSB = top pixel
const cv=$('#oled'),cx=cv.getContext('2d');
async function screen(){
  if(document.hidden)return;
  try{
    const b=new Uint8Array(await (await fetch('/screen',{cache:'no-store'})).arrayBuffer());
    if(b.length!==1024)throw 0;
    cx.clearRect(0,0,512,256);cx.fillStyle='#eef7ff';
    for(let p=0;p<8;p++)for(let x=0;x<128;x++){const v=b[p*128+x];if(!v)continue;
      for(let k=0;k<8;k++)if(v>>k&1)cx.fillRect(x*4,(p*8+k)*4,3.4,3.4)}
    $('#live').classList.remove('off');
  }catch(e){$('#live').classList.add('off')}
}
load();screen();
setInterval(screen,1000);setInterval(load,10000);
document.addEventListener('visibilitychange',()=>{if(!document.hidden){load();screen()}});
</script>
</body>
</html>)HTML";
