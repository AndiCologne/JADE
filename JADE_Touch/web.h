// Web settings page for JADE Touch, styled after the iOS Settings app (Apple Human Interface Guidelines).
#pragma once
#include <pgmspace.h>

const char INDEX_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="de">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="color-scheme" content="light dark">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-title" content="JADE Touch">
<meta name="theme-color" content="#f2f2f7" media="(prefers-color-scheme: light)">
<meta name="theme-color" content="#000000" media="(prefers-color-scheme: dark)">
<title>JADE Touch</title>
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
.device{padding:12px}.device img{display:block;width:100%;height:auto;aspect-ratio:4/3;border-radius:4px;background:#000}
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
.secs{flex:none;-webkit-appearance:none;appearance:none;border:0;border-radius:8px;background:var(--fill2);color:var(--label);
font:inherit;font-size:15px;letter-spacing:-.24px;padding:5px 24px 5px 10px;cursor:pointer;outline:none;
background-image:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='8' height='12' viewBox='0 0 8 12'%3E%3Cpath d='M1 4.5 4 1.5 7 4.5M1 7.5 4 10.5 7 7.5' fill='none' stroke='%238e8e93' stroke-width='1.5' stroke-linecap='round' stroke-linejoin='round'/%3E%3C/svg%3E");
background-repeat:no-repeat;background-position:right 9px center}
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
.link{color:var(--blue);cursor:pointer}
.link:active,.pick:active{background:var(--fill2)}
.pick{cursor:pointer}
.badge{flex:none;min-width:30px;height:22px;padding:0 6px;border-radius:5px;background:var(--label);color:var(--cell);
font-size:14px;font-weight:600;line-height:22px;text-align:center}
.del{flex:none;width:22px;height:22px;border:0;border-radius:50%;background:var(--red);color:#fff;font-size:20px;line-height:20px;padding:0;cursor:pointer}
select.f{-webkit-appearance:none;appearance:none;border:0;background:none;color:var(--sec);font:inherit;letter-spacing:inherit;
outline:none;padding:0;text-align:right;text-align-last:right;flex:none;width:auto;cursor:pointer}
select.f option{color:initial}
.grip{flex:none;width:30px;height:36px;margin:-4px -8px -4px -4px;display:flex;align-items:center;justify-content:center;
color:var(--ter);cursor:grab;touch-action:none;-webkit-user-select:none;user-select:none}
#pages .row{transition:transform .22s cubic-bezier(.25,.8,.35,1);background:var(--cell)}
#pages .row.lift{transition:none;z-index:2;box-shadow:0 10px 28px rgba(0,0,0,.2);border-radius:10px}
#pages .row.lift::before,#pages .row.lift+.row::before{border-color:transparent}
#pages.drag{-webkit-user-select:none;user-select:none}
#pages .t>span{display:block;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
@media (prefers-color-scheme:dark){#pages .row.lift{background:#2c2c2e}}
#pages.drag .grip{cursor:grabbing}
.hide{display:none}
.meter{position:relative;flex:none;width:42%;height:6px;border-radius:3px;background:var(--fill);overflow:visible}
.meter i{position:absolute;left:0;top:0;bottom:0;width:0;border-radius:3px;background:var(--green);transition:width .15s}
.meter i.hot{background:var(--blue)}
.meter b{position:absolute;top:-5px;width:2px;height:16px;margin-left:-1px;border-radius:1px;background:var(--label)}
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
<h1>JADE Touch</h1>

<div class="device"><img id="oled" alt="Live-Ansicht des Displays" width="320" height="240"></div>
<div class="caption"><span class="live off" id="live">Live</span><span id="net"></span></div>

<h2>Seiten</h2>
<div class="group" id="pages"></div>
<p class="foot">Das Display zeigt die eingeschalteten Seiten in dieser Reihenfolge. Wischen auf dem Display blättert vor und zurück. Daneben wählst du, wie lange die Seite stehen bleibt (2 bis 10 Sekunden). Tippen auf eine Nachricht zeigt mehr dazu; diese Seite bleibt so lange stehen, wie man im Schnitt zum Lesen braucht. Zum Umsortieren eine Seite am Griff ≡ ziehen.</p>

<h2>Helligkeit</h2>
<div class="group">
  <div class="row slider">
    <svg width="15" height="15" viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="4" fill="currentColor"/><g stroke="currentColor" stroke-width="2" stroke-linecap="round"><path d="M12 3v1M12 20v1M3 12h1M20 12h1M5.6 5.6l.7.7M17.7 17.7l.7.7M5.6 18.4l.7-.7M17.7 6.3l.7-.7"/></g></svg>
    <input id="br" type="range" min="0" max="255" aria-label="Helligkeit">
    <svg width="22" height="22" viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="5" fill="currentColor"/><g stroke="currentColor" stroke-width="2" stroke-linecap="round"><path d="M12 1.5v2.5M12 20v2.5M1.5 12H4M20 12h2.5M4.6 4.6l1.8 1.8M17.6 17.6l1.8 1.8M4.6 19.4l1.8-1.8M17.6 6.4l1.8-1.8"/></g></svg>
  </div>
</div>

<h2>Standby</h2>
<div class="group">
  <label class="row"><span class="t">Standby<small id="sbyNow"></small></span><input type="checkbox" class="sw" id="sby"></label>
  <label class="row"><span class="t">Durchläufe bis Standby</span><select class="f" id="cyc"></select></label>
  <div class="row slider">
    <svg width="15" height="15" viewBox="0 0 24 24" aria-hidden="true"><rect x="9" y="3" width="6" height="11" rx="3" fill="currentColor"/><path d="M6 11a6 6 0 0 0 12 0M12 17v4" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"/></svg>
    <input id="sens" type="range" min="0" max="10" step="1" aria-label="Mikrofon-Empfindlichkeit">
    <svg width="22" height="22" viewBox="0 0 24 24" aria-hidden="true"><rect x="9" y="3" width="6" height="11" rx="3" fill="currentColor"/><path d="M6 11a6 6 0 0 0 12 0M12 17v4M3 8v6M21 8v6" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"/></svg>
  </div>
  <div class="row"><span class="t">Mikrofon<small id="micTxt"></small></span><span class="meter" aria-hidden="true"><i id="micBar"></i><b id="micThr"></b></span></div>
</div>
<p class="foot">Nach den eingestellten Durchläufen durch alle Seiten geht das Display aus, und die LED auf der Rückseite atmet ruhig. Ein Geräusch oder eine Berührung weckt es wieder, dann beginnt es mit der ersten Seite. Der Strich im Pegel zeigt die Weckschwelle: Was ihn überschreitet, weckt das Display. Empfindlichkeit ganz links schaltet das Mikrofon ab, dann weckt nur eine Berührung. Das Mikrofon wertet nur die Lautstärke aus, es wird nichts aufgenommen oder übertragen.</p>

<h2>Vorlesen</h2>
<div class="group">
  <label class="row"><span class="t">Seiten automatisch vorlesen<small>Jede neue Seite wird vorgelesen, außer im Nachtmodus</small></span><input type="checkbox" class="sw" id="auto"></label>
  <label class="row"><span class="t">Stimme</span><select class="f" id="voice"></select></label>
  <div class="row slider">
    <svg width="15" height="15" viewBox="0 0 24 24" aria-hidden="true"><path d="M4 9h4l5-4v14l-5-4H4z" fill="currentColor"/></svg>
    <input id="vol" type="range" min="0" max="100" aria-label="Lautstärke">
    <svg width="22" height="22" viewBox="0 0 24 24" aria-hidden="true"><path d="M3 9h4l5-4v14l-5-4H3z" fill="currentColor"/><path d="M15.5 8.5a5 5 0 0 1 0 7M18.5 5.5a9 9 0 0 1 0 13" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"/></svg>
  </div>
  <label class="row"><span class="t">Sprachdienst</span><input class="f" id="tts" placeholder="http://raspberrypi:8765" autocomplete="off"></label>
  <button class="row link" id="try">Probehören</button>
  <button class="row link" id="readNow">Aktuelle Seite vorlesen</button>
</div>
<p class="foot">Die Taste „Vorlesen“ unten rechts auf dem Display liest die gezeigte Seite vor. Während die Stimme spricht, heißt sie „Stumm“ und beendet die Ansage (und das automatische Vorlesen). Lange drücken schaltet das automatische Vorlesen ein oder aus. Die Sprache erzeugt der JADE-Sprachdienst im Heimnetz mit einer Microsoft-Neural-Stimme.</p>

<h2>Eilmeldungen</h2>
<div class="group">
  <label class="row"><span class="t">Warnton<small>Anschwellender Doppelton, nachts still</small></span><input type="checkbox" class="sw" id="alarm"></label>
  <button class="row link" id="brkTest">Eilmeldung testen</button>
</div>
<p class="foot">Die Seite „Eilmeldung“ erscheint nur, wenn die tagesschau eine Eilmeldung herausgibt (geprüft alle 2 Minuten). Dann unterbricht JADE Touch die Anzeige, weckt das Display aus dem Standby, spielt den Warnton und zeigt die Meldung mindestens eine Minute lang. Danach bleibt sie in der Seitenfolge, bis die tagesschau sie zurücknimmt. Ist „Seiten automatisch vorlesen“ an, wird sie nach dem Ton vorgelesen. Der Test zeigt eine Probemeldung für drei Minuten.</p>

<h2>Nachtmodus</h2>
<div class="group">
  <label class="row"><span class="t">Nachts dimmen<small id="nightNow"></small></span><input type="checkbox" class="sw" id="nt"></label>
  <label class="row"><span class="t">Von</span><select class="f" id="nf"></select></label>
  <label class="row"><span class="t">Bis</span><select class="f" id="ne"></select></label>
  <label class="row"><span class="t">Display ganz ausschalten</span><input type="checkbox" class="sw" id="noff"></label>
  <div class="row slider" id="nbRow">
    <svg width="15" height="15" viewBox="0 0 24 24" aria-hidden="true"><path d="M20 14.5A8 8 0 0 1 9.5 4a8 8 0 1 0 10.5 10.5z" fill="currentColor"/></svg>
    <input id="nb" type="range" min="0" max="255" aria-label="Helligkeit nachts">
    <svg width="22" height="22" viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="5" fill="currentColor"/><g stroke="currentColor" stroke-width="2" stroke-linecap="round"><path d="M12 1.5v2.5M12 20v2.5M1.5 12H4M20 12h2.5M4.6 4.6l1.8 1.8M17.6 17.6l1.8 1.8M4.6 19.4l1.8-1.8M17.6 6.4l1.8-1.8"/></g></svg>
  </div>
</div>
<p class="foot">In dieser Zeit leuchtet das Display mit der Nachthelligkeit oder bleibt aus. Eine Berührung macht es für 30 Sekunden hell. Mit Standby leuchtet das Display nach dem Wecken nachts mit der Nachthelligkeit, bei „Display ganz ausschalten“ normal hell. Die Live-Ansicht läuft weiter.</p>

<h2>Abfahrten</h2>
<div class="group" id="stops"></div>
<div class="group hide" id="finder" style="margin-top:12px">
  <label class="row"><span class="t">Haltestelle</span><input class="f" id="q" placeholder="Name suchen" autocomplete="off" enterkeyhint="search"></label>
  <div id="hits"></div>
</div>
<div class="group" style="margin-top:12px">
  <label class="row"><span class="t">Logo<small>Ersetzt „Abfahrten“, z. B. KVB</small></span><input class="f" id="dt" maxlength="8" placeholder="Keins" autocomplete="off"></label>
</div>
<p class="foot" id="stopsFoot">Bis zu drei Linien, jeweils an einer Haltestelle in einer Richtung. Angezeigt werden die nächste und die übernächste Abfahrt, mit Echtzeitdaten von Transitous.</p>

<h2>Müllabfuhr (Köln)</h2>
<div class="group">
  <label class="row"><span class="t">Straße</span><input class="f" id="wst" placeholder="z. B. Neumarkt" autocomplete="off"></label>
  <label class="row"><span class="t">Hausnummer</span><input class="f" id="wno" placeholder="1" autocomplete="off" style="flex:none;width:6ch"></label>
  <div class="row"><span class="t" style="flex:none">Abfuhrkalender für</span><span class="v" id="wl" style="flex:1;min-width:0"></span></div>
</div>
<p class="foot">Termine für Restmüll, Gelbe Tonne und Altpapier aus dem Abfallkalender der AWB Köln. Am Vortag und am Abholtag hebt das Display den Termin hervor.</p>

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
  <div class="row"><span class="t">Firmware</span><span class="v" id="ver"></span></div>
</div>

<h2></h2>
<div class="group"><button class="row btn" id="wifi">WLAN neu einrichten</button></div>
<p class="foot">Löscht den WLAN-Zugang. Danach öffnet das Display den Hotspot „JADE-Touch-Setup“.</p>
</main>
<div id="toast" role="status" aria-live="polite"></div>

<script>
const $=s=>document.querySelector(s);
let st,built=false,secTimer,toastTimer;

function toast(t){const e=$('#toast');e.textContent=t;e.classList.add('show');clearTimeout(toastTimer);toastTimer=setTimeout(()=>e.classList.remove('show'),1400)}
function setVal(id,v){const e=$(id);if(document.activeElement!==e)e.value=v}
function paintRange(){['#br','#nb','#vol','#sens'].forEach(k=>{const r=$(k);r.style.setProperty('--p',(r.value/r.max*100)+'%')})}
const esc=t=>String(t).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'})[c]);
for(let h=0;h<24;h++)['#nf','#ne'].forEach(k=>$(k).add(new Option(String(h).padStart(2,'0')+':00 Uhr',h)));
function signal(r){return (r>-60?'Ausgezeichnet':r>-70?'Gut':r>-80?'Mittel':'Schwach')+' ('+r+' dBm)'}
function uptime(s){const d=Math.floor(s/86400),h=Math.floor(s%86400/3600),m=Math.floor(s%3600/60);
  return d?d+(d==1?' Tag ':' Tagen ')+h+' Std.':h?h+' Std. '+m+' Min.':m+' Min.'}

const GRIP='<span class="grip" role="button" tabindex="0"><svg width="18" height="12" viewBox="0 0 18 12" aria-hidden="true"><path d="M1 1h16M1 6h16M1 11h16" stroke="currentColor" stroke-width="2" stroke-linecap="round"/></svg></span>';
function build(){
  const g=$('#pages');
  st.pages.forEach((p,i)=>{
    const l=document.createElement('div');l.className='row';l.dataset.k=p.k;
    l.innerHTML='<span class="t"><span></span><small></small></span><select class="secs"></select><input type="checkbox" class="sw">'+GRIP;
    const gr=l.querySelector('.grip');gr.setAttribute('aria-label',p.n+' verschieben');
    gr.onkeydown=ev=>{const d=ev.key==='ArrowUp'?-1:ev.key==='ArrowDown'?1:0;if(!d)return;ev.preventDefault();
      const s=d<0?l.previousElementSibling:l.nextElementSibling;if(!s)return;g.insertBefore(l,d<0?s:s.nextSibling);gr.focus();saveOrder()};
    l.querySelector('.t>span').textContent=p.n;
    const sw=l.querySelector('.sw');sw.setAttribute('aria-label',p.n+' anzeigen');
    sw.onchange=()=>save({['p_'+p.k]:sw.checked?1:0},sw.checked?p.n+' eingeschaltet':p.n+' ausgeschaltet');
    const tn=l.querySelector('.secs');tn.setAttribute('aria-label','Anzeigedauer für '+p.n);
    for(let v=2;v<=10;v++)tn.add(new Option(v+' s',v));
    tn.onchange=()=>save({['t_'+p.k]:tn.value},p.n+': '+tn.value+' Sekunden');
    g.appendChild(l);
  });
  built=true;
}

// ---- reorder pages by dragging the grip (iOS edit mode): the row follows the finger, the others make room
let drag=null;
function saveOrder(){save({order:[...$('#pages').children].map(r=>r.dataset.k).join(',')},'Reihenfolge gespeichert')}
function dragTo(){
  const d=drag,dy=d.lastY+scrollY-d.y0,c=d.tops[d.idx]+dy+d.h/2;  // centre of the dragged row
  let to=d.idx;
  d.rows.forEach((r,i)=>{const m=d.tops[i]+r.offsetHeight/2;if(i>d.idx&&c>m)to=i;if(i<d.idx&&c<m&&i<to)to=i});
  d.row.style.transform='translateY('+dy+'px) scale(1.02)';
  d.rows.forEach((r,i)=>{if(r===d.row)return;
    const s=d.idx<to&&i>d.idx&&i<=to?-d.h:to<d.idx&&i>=to&&i<d.idx?d.h:0;r.style.transform=s?'translateY('+s+'px)':''});
  d.to=to;
}
$('#pages').addEventListener('pointerdown',ev=>{
  const gr=ev.target.closest('.grip');if(!gr||drag)return;
  ev.preventDefault();try{gr.setPointerCapture(ev.pointerId)}catch(e){}
  const g=$('#pages'),row=gr.closest('.row'),rows=[...g.children];
  drag={row,rows,idx:rows.indexOf(row),to:rows.indexOf(row),h:row.offsetHeight,tops:rows.map(r=>r.offsetTop),y0:ev.clientY+scrollY,lastY:ev.clientY,
    timer:setInterval(()=>{const e=drag.lastY,m=70;const v=e<m?-8:e>innerHeight-m?8:0;if(v){scrollBy(0,v);dragTo()}},16)};
  g.classList.add('drag');row.classList.add('lift');
  if(navigator.vibrate)navigator.vibrate(8);
});
$('#pages').addEventListener('pointermove',ev=>{if(!drag)return;drag.lastY=ev.clientY;dragTo()});
function drop(){
  if(!drag)return;
  const d=drag,g=$('#pages');drag=null;clearInterval(d.timer);
  const was=d.row.getBoundingClientRect().top;  // where the finger left the row
  d.rows.forEach(r=>{r.style.transition='none';r.style.transform=''});  // the others already sit in their new slots
  if(d.to!==d.idx)g.insertBefore(d.row,d.to>d.idx?d.rows[d.to].nextSibling:d.rows[d.to]);
  d.row.style.transform='translateY('+(was-d.row.getBoundingClientRect().top)+'px) scale(1.02)';
  d.row.offsetHeight;  // apply before animating
  d.rows.forEach(r=>r.style.transition='');
  d.row.style.transform='';  // glide into the slot
  setTimeout(()=>{d.row.classList.remove('lift');g.classList.remove('drag')},220);
  if(d.to!==d.idx)saveOrder();
}
$('#pages').addEventListener('pointerup',drop);
$('#pages').addEventListener('pointercancel',drop);

function render(){
  if(!built)build();
  const g=$('#pages');
  st.pages.forEach((p,i)=>{
    const row=g.querySelector('[data-k="'+p.k+'"]');
    if(!row)return;
    if(!drag&&g.children[i]!==row)g.insertBefore(row,g.children[i]);  // order changed elsewhere
    const sm=row.querySelector('small'),sw=row.querySelector('.sw');
    sm.textContent=p.e?p.s:(p.v||p.s);sm.className=p.e?'err':'';sm.title=p.s;
    if(document.activeElement!==sw)sw.checked=p.on;
    const tn=row.querySelector('.secs');
    if(document.activeElement!==tn){if(![...tn.options].some(o=>o.value==p.t))tn.add(new Option(p.t+' s',p.t));tn.value=p.t}
  });
  setVal('#place',st.cfg.place);setVal('#router',st.cfg.router);
  setVal('#lat',st.cfg.lat.replace('.',','));setVal('#lon',st.cfg.lon.replace('.',','));
  if(document.activeElement!==$('#br')){$('#br').value=st.cfg.br;paintRange()}
  $('#ssid').textContent=st.sys.ssid;$('#rssi').textContent=signal(st.sys.rssi);$('#ip').textContent=st.sys.ip;
  $('#up').textContent=uptime(st.sys.up);$('#heap').textContent=(st.sys.heap/1024).toFixed(1).replace('.',',')+' KB';
  $('#net').textContent=st.sys.ip;
  $('#ver').textContent=st.sys.ver+(st.sys.ota?' · Update per WLAN':'');
  const c=st.cfg;
  if(document.activeElement!==$('#nt'))$('#nt').checked=c.nt;
  if(document.activeElement!==$('#noff'))$('#noff').checked=c.noff;
  setVal('#nf',c.nf);setVal('#ne',c.ne);
  if(document.activeElement!==$('#nb')){$('#nb').value=c.nb;paintRange()}
  $('#nbRow').classList.toggle('hide',c.noff);
  $('#nightNow').textContent=c.nt?(st.sys.night?'Jetzt aktiv':'Aus bis '+String(c.nf).padStart(2,'0')+':00 Uhr'):'';
  renderStops();
  const vs=$('#voice');if(!vs.options.length)(c.voices||[]).forEach(v=>vs.add(new Option(v.n,v.id)));
  setVal('#voice',c.voice);setVal('#tts',c.tts);if(document.activeElement!==$('#auto'))$('#auto').checked=c.auto;
  if(document.activeElement!==$('#vol')){$('#vol').value=c.vol;paintRange()}
  if(document.activeElement!==$('#sby'))$('#sby').checked=c.sby;
  if(document.activeElement!==$('#alarm'))$('#alarm').checked=c.alarm;
  const cy=$('#cyc');if(!cy.options.length)for(let i=1;i<=10;i++)cy.add(new Option(i+(i>1?' Durchläufe':' Durchlauf'),i));
  setVal('#cyc',c.cyc);
  if(document.activeElement!==$('#sens')){$('#sens').value=c.sens;paintRange()}
  const run=st.pages.reduce((a,p)=>a+(p.on?p.t:0),0)*c.cyc;
  $('#sbyNow').textContent=!c.sby?'Display bleibt immer an':st.sys.asleep?'Display schläft gerade':'Aus nach etwa '+(run<120?run+' Sekunden':Math.round(run/60)+' Minuten');
  micThr=c.thr;sensTxt();
  $('#readNow').textContent=st.sys.speaking?'Vorlesen stoppen':'Aktuelle Seite vorlesen';
  setVal('#dt',c.dt);
  $('#wl').textContent=c.wl||'Keine Adresse';
  if(!wEdit&&c.ws&&document.activeElement!==$('#wst')&&document.activeElement!==$('#wno')){
    const m=(c.wl||'').match(/^(.*?)\s+(\S+),/);if(m){$('#wst').value=m[1];$('#wno').value=c.wn+(c.wa||'')}}
}

// ---- waste collection: the address is resolved to the AWB street code in the browser (the AWB API allows it)
let wEdit=false;
async function wasteLookup(){
  const st0=$('#wst').value.trim(),no=$('#wno').value.trim();
  if(!st0||!no){wEdit=true;return}
  const m=no.match(/^(\d+)\s*([a-zA-Z]?)$/);
  if(!m){toast('Hausnummer ungültig');return}
  try{
    const u='https://www.awbkoeln.de/api/streets?form=json&street_name='+encodeURIComponent(st0)+'&building_number='+m[1]+'&building_number_addition='+encodeURIComponent(m[2]);
    const r=(await (await fetch(u)).json()).data||[];
    if(!r.length){toast('Adresse nicht gefunden');return}
    const a=r[0];wEdit=false;
    save({ws:a.street_code,wn:a.building_number_plain||m[1],wa:a.building_number_addition||m[2],
      wl:a.street_name+' '+a.building_number+', '+a.zipcode+' '+a.district},'Adresse gespeichert');
  }catch(e){toast('AWB nicht erreichbar')}
}

// ---- departures: stops are chosen from Transitous (open public transport data, allows browser requests)
const API='https://api.transitous.org/api/v1/';
let stopsKey='';
function renderStops(){
  const list=st.cfg.stops,key=JSON.stringify(list);
  if(key===stopsKey)return;stopsKey=key;
  const g=$('#stops');g.innerHTML='';
  list.forEach((s,i)=>{
    const r=document.createElement('div');r.className='row';
    r.innerHTML='<span class="badge"></span><span class="t"><input class="f" style="text-align:left;color:var(--label);width:100%" maxlength="32" aria-label="Name der Haltestelle"><small></small></span><button class="del" aria-label="Entfernen">−</button>';
    r.querySelector('.badge').textContent=s.line||'?';
    const inp=r.querySelector('input');inp.value=s.name;
    inp.onchange=()=>{const l=st.cfg.stops.slice();l[i]=Object.assign({},l[i],{name:inp.value.trim()||s.name});saveStops(l,'Name gespeichert')};
    inp.onkeydown=ev=>{if(ev.key==='Enter')inp.blur()};
    r.querySelector('small').textContent=s.to?'Richtung '+s.to:'';
    r.querySelector('.del').onclick=()=>{const l=st.cfg.stops.slice();l.splice(i,1);saveStops(l,'Linie '+(s.line||'')+' entfernt')};
    g.appendChild(r);
  });
  if(list.length<3){
    const a=document.createElement('button');a.className='row link';a.textContent='Linie hinzufügen';
    a.onclick=()=>{$('#finder').classList.remove('hide');$('#q').focus()};g.appendChild(a);
  }
}
function saveStops(l,msg){stopsKey='';save({stops:JSON.stringify(l)},msg)}
function shortName(n){return n.replace(/^(Köln|Bonn|Düsseldorf|Berlin|Hamburg|München|Frankfurt|Stuttgart)\s+/,'')}
function hitRow(html,fn){const b=document.createElement('button');b.className='row pick';b.innerHTML=html;b.onclick=fn;$('#hits').appendChild(b);return b}
function note(t){$('#hits').innerHTML='';hitRow('<span class="t" style="color:var(--sec)">'+esc(t)+'</span>',()=>{})}
let qTimer;
$('#q').oninput=()=>{clearTimeout(qTimer);qTimer=setTimeout(search,400)};
$('#q').onkeydown=ev=>{if(ev.key==='Enter'){clearTimeout(qTimer);search()}};
async function search(){
  const q=$('#q').value.trim();if(q.length<3){$('#hits').innerHTML='';return}
  note('Suche …');
  try{
    const u=API+'geocode?type=STOP&text='+encodeURIComponent(q)+'&place='+st.cfg.lat+','+st.cfg.lon;
    const r=await (await fetch(u)).json(),seen=new Set();$('#hits').innerHTML='';
    r.filter(s=>!seen.has(s.name)&&seen.add(s.name)).slice(0,6).forEach(s=>hitRow('<span class="t">'+esc(s.name)+'</span><span class="v">›</span>',()=>lines(s)));
    if(!$('#hits').children.length)note('Keine Haltestelle gefunden');
  }catch(e){note('Suche nicht möglich – keine Internetverbindung?')}
}
async function lines(s){
  note('Linien werden geladen …');
  try{
    const r=await (await fetch(API+'stoptimes?n=60&radius=120&stopId='+encodeURIComponent(s.id))).json(),m=new Map();
    (r.stopTimes||[]).forEach(t=>{const line=t.routeShortName||t.displayName||'';if(!line)return;
      const k=t.place.stopId+'|'+line;if(!m.has(k))m.set(k,{id:t.place.stopId,line,name:shortName(t.place.name),to:new Set(),mode:t.mode});
      m.get(k).to.add(shortName(t.headsign||''))});
    $('#hits').innerHTML='';
    hitRow('<span class="t" style="color:var(--sec)">'+esc(s.name)+' – Linie und Richtung wählen</span>',()=>search());
    [...m.values()].sort((a,b)=>a.line.localeCompare(b.line,'de',{numeric:true})).forEach(o=>{
      const to=[...o.to].filter(Boolean).join(', ');
      hitRow('<span class="badge">'+esc(o.line)+'</span><span class="t">'+esc(o.name)+'<small>Richtung '+esc(to)+'</small></span><span class="v">+</span>',()=>{
        saveStops(st.cfg.stops.concat([{id:o.id,line:o.line,name:o.name,to}]),'Linie '+o.line+' hinzugefügt');
        $('#finder').classList.add('hide');$('#q').value='';$('#hits').innerHTML='';
      });
    });
    if(m.size===0)note('Keine Abfahrten an dieser Haltestelle gefunden');
  }catch(e){note('Laden nicht möglich – keine Internetverbindung?')}
}

async function load(){try{const r=await fetch('/api/state',{cache:'no-store'});st=await r.json();render()}catch(e){}}

async function save(o,msg){
  try{
    const r=await fetch('/api/config',{method:'POST',body:new URLSearchParams(o)});
    if(!r.ok)throw 0;st=await r.json();render();toast(msg||'Gespeichert');
  }catch(e){toast('Nicht gespeichert – Display nicht erreichbar')}
}

$('#br').oninput=paintRange;
$('#vol').oninput=paintRange;
$('#alarm').onchange=()=>save({alarm:$('#alarm').checked?1:0},$('#alarm').checked?'Warnton ein':'Warnton aus');
$('#brkTest').onclick=async()=>{try{const r=await fetch('/api/breaking',{method:'POST'});toast(r.status==409?'Seite „Eilmeldung“ ist ausgeschaltet':r.ok?'Probe-Eilmeldung gesendet':'Fehler');setTimeout(load,800)}catch(e){toast('Display nicht erreichbar')}};
$('#sby').onchange=()=>save({sby:$('#sby').checked?1:0},$('#sby').checked?'Standby ein':'Standby aus');
$('#cyc').onchange=()=>save({cyc:$('#cyc').value},'Durchläufe gespeichert');
$('#sens').oninput=()=>{paintRange();micThr=-16-5*$('#sens').value;sensTxt()};
$('#sens').onchange=()=>save({sens:$('#sens').value},$('#sens').value>0?'Empfindlichkeit '+$('#sens').value+' von 10':'Mikrofon aus, nur Berührung weckt');
// ---- microphone level meter: -80 dB .. -10 dB
let micThr=-51,micLvl=-96;
const micPos=d=>Math.max(0,Math.min(100,(d+80)/70*100));
function sensTxt(){const on=$('#sens').value>0;$('#micThr').classList.toggle('hide',!on);$('#micThr').style.left=micPos(micThr)+'%';
  $('#micTxt').textContent=on?'Pegel '+micLvl+' dB · Schwelle '+micThr+' dB':'Aus, nur Berührung weckt'}
async function mic(){if(document.hidden||!st)return;try{const m=await (await fetch('/api/mic',{cache:'no-store'})).json();micLvl=m.l;
  const b=$('#micBar');b.style.width=micPos(m.l)+'%';b.classList.toggle('hot',$('#sens').value>0&&m.l>micThr);sensTxt()}catch(e){}}
setInterval(mic,400);
$('#vol').onchange=()=>save({vol:$('#vol').value},'Lautstärke gespeichert');
$('#auto').onchange=()=>save({auto:$('#auto').checked?1:0},$('#auto').checked?'Automatisches Vorlesen ein':'Automatisches Vorlesen aus');
$('#voice').onchange=()=>save({voice:$('#voice').value},'Stimme gespeichert');
$('#tts').onchange=()=>save({tts:$('#tts').value.trim()},'Sprachdienst gespeichert');
$('#tts').onkeydown=ev=>{if(ev.key==='Enter')$('#tts').blur()};
async function speakReq(o,msg){try{const r=await fetch('/api/speak',{method:'POST',body:new URLSearchParams(o)});if(!r.ok)throw 0;toast(msg);setTimeout(load,600)}catch(e){toast('Display nicht erreichbar')}}
$('#try').onclick=()=>speakReq({text:'Hallo, ich bin JADE. So klinge ich, wenn ich dir eine Seite vorlese.'},'Probe wird abgespielt');
$('#readNow').onclick=()=>speakReq({},'Vorlesen');
$('#br').onchange=()=>save({br:$('#br').value},'Helligkeit gespeichert');
$('#nb').oninput=paintRange;
$('#dt').onchange=()=>save({dt:$('#dt').value.trim()},'Logo gespeichert');
['#wst','#wno'].forEach(k=>{$(k).oninput=()=>wEdit=true;$(k).onchange=wasteLookup;$(k).onkeydown=ev=>{if(ev.key==='Enter')$(k).blur()}});
$('#nb').onchange=()=>save({nb:$('#nb').value},'Nachthelligkeit gespeichert');
$('#nt').onchange=()=>save({nt:$('#nt').checked?1:0},$('#nt').checked?'Nachtmodus ein':'Nachtmodus aus');
$('#noff').onchange=()=>save({noff:$('#noff').checked?1:0});
$('#nf').onchange=()=>save({nf:$('#nf').value});
$('#ne').onchange=()=>save({ne:$('#ne').value});
['place','lat','lon','router'].forEach(k=>{const e=$('#'+k);
  e.onchange=()=>save({[k]:e.value.trim()});
  e.onkeydown=ev=>{if(ev.key==='Enter')e.blur()}});
$('#wifi').onclick=async()=>{
  if(!confirm('WLAN-Zugang löschen? Das Display ist danach nicht mehr erreichbar, bis du es über den Hotspot „JADE-Touch-Setup“ neu verbindest.'))return;
  try{await fetch('/wifi',{method:'POST'})}catch(e){}
  toast('Display startet neu');
};

// live preview: PNG of the page currently shown
let lastUrl='';
async function screen(){
  if(document.hidden)return;
  try{
    const r=await fetch('/screen',{cache:'no-store'});if(!r.ok)throw 0;
    const u=URL.createObjectURL(await r.blob());$('#oled').src=u;if(lastUrl)URL.revokeObjectURL(lastUrl);lastUrl=u;
    $('#live').classList.remove('off');
  }catch(e){$('#live').classList.add('off')}
}
load();screen();
setInterval(screen,1500);setInterval(load,10000);
document.addEventListener('visibilitychange',()=>{if(!document.hidden){load();screen()}});
</script>
</body>
</html>)HTML";
