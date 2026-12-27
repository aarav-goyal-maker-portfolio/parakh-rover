#pragma once
// The control page served at http://192.168.4.1 (or http://parakh-rover.local).
// Works on a phone (touch joystick) and a laptop (WASD / arrow keys).
// No internet needed: everything is inline.

const char INDEX_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<title>Parakh Rover</title>
<style>
:root{--bg:#f2f5f1;--card:#fff;--ink:#13201a;--mut:#5a6a61;--line:#dbe3dc;--acc:#1d7a4c;--accink:#fff;
--bad:#c62828;--warn:#a85f00;--chip:#e8eee9;--shadow:0 1px 2px rgba(0,0,0,.06)}
@media (prefers-color-scheme:dark){:root{--bg:#0e1411;--card:#17201b;--ink:#e6efe8;--mut:#93a59a;--line:#26332b;
--acc:#46c08a;--accink:#062113;--bad:#ff6b6b;--warn:#ffb545;--chip:#1f2a24;--shadow:none}}
*{box-sizing:border-box}
html,body{margin:0;background:var(--bg);color:var(--ink);font:15px/1.4 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif}
header{position:sticky;top:0;z-index:5;display:flex;gap:10px;align-items:center;padding:10px 16px;
background:var(--card);border-bottom:1px solid var(--line)}
.brand{font-weight:700;display:flex;align-items:center;gap:8px;white-space:nowrap}
.dot{width:10px;height:10px;border-radius:50%;background:var(--bad)}.dot.on{background:var(--acc)}
.chips{display:flex;gap:6px;flex:1;overflow:hidden}
.chip{background:var(--chip);border-radius:999px;padding:3px 10px;font-size:13px;white-space:nowrap}
.chip.warn{color:var(--warn)}.chip.bad{background:var(--bad);color:#fff}
@media (max-width:440px){#net{display:none}}
.estop{background:var(--bad);color:#fff;border:0;border-radius:10px;padding:10px 18px;font-weight:800;font-size:16px;letter-spacing:.04em}
.banner{margin:12px 16px 0;padding:10px 14px;border-radius:10px;background:var(--warn);color:#fff;font-weight:600}
main{max-width:1120px;margin:0 auto;padding:12px 16px 40px;display:grid;gap:14px}
@media (min-width:900px){main{grid-template-columns:1.25fr 1fr}.wide{grid-column:1/-1}}
.card{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:14px;box-shadow:var(--shadow);min-width:0}
h2{font-size:16px;margin:0 0 10px;display:flex;align-items:center;gap:8px}
h3{font-size:14px;margin:18px 0 8px;color:var(--mut)}
.pill{font-size:12px;font-weight:600;background:var(--chip);border-radius:999px;padding:2px 9px}
.pill.warn{background:var(--warn);color:#fff}.pill.ok{background:var(--acc);color:var(--accink)}
.row{display:flex;flex-wrap:wrap;gap:8px;margin-top:10px}
button,.btn{font:inherit;font-weight:600;border:1px solid var(--line);background:var(--chip);color:var(--ink);
border-radius:10px;padding:9px 14px;cursor:pointer;text-decoration:none;display:inline-block}
button:active{transform:scale(.98)}button:disabled{opacity:.45}
.primary{background:var(--acc);color:var(--accink);border-color:var(--acc)}
.camwrap{position:relative;aspect-ratio:4/3;background:#000;border-radius:10px;overflow:hidden}
.camwrap img{width:100%;height:100%;object-fit:contain;display:block}
.camoff{position:absolute;inset:0;display:flex;flex-direction:column;align-items:center;justify-content:center;
text-align:center;color:#cfd8d2;padding:20px;gap:6px}.camoff small{color:#8fa198}
.diag{margin-top:10px;border:1px solid var(--line);border-radius:10px;padding:10px;display:flex;gap:12px;align-items:flex-start}
.diag img{width:96px;border-radius:8px}.diag ol{margin:4px 0 0;padding-left:18px}.diag .lbl{font-weight:700;font-size:16px}
.joywrap{display:flex;justify-content:center;padding:6px 0}
.joy{position:relative;width:min(240px,70vw);aspect-ratio:1;border-radius:50%;background:var(--chip);
border:2px solid var(--line);touch-action:none;user-select:none;-webkit-user-select:none}
.joy:before,.joy:after{content:"";position:absolute;background:var(--line)}
.joy:before{left:50%;top:12%;bottom:12%;width:2px}.joy:after{top:50%;left:12%;right:12%;height:2px}
.knob{position:absolute;left:50%;top:50%;width:34%;aspect-ratio:1;border-radius:50%;background:var(--acc);
transform:translate(-50%,-50%);box-shadow:0 2px 8px rgba(0,0,0,.25);z-index:1}
.slider{display:flex;align-items:center;gap:10px;margin-top:8px}.slider input{flex:1}
.hint{color:var(--mut);font-size:13px;margin:8px 0 0}
.big{font-size:44px;font-weight:800;line-height:1}.big small{font-size:14px;font-weight:600;color:var(--mut);margin-left:6px}
.sub{color:var(--mut);font-size:13px;margin-top:4px}
table{width:100%;border-collapse:collapse;margin-top:12px;font-size:13px}
th,td{text-align:left;padding:5px 4px;border-bottom:1px solid var(--line)}th{color:var(--mut);font-weight:600}
.tiles{display:grid;grid-template-columns:repeat(auto-fill,minmax(140px,1fr));gap:8px}
.tile{background:var(--chip);border-radius:10px;padding:10px}.tile span{display:block;color:var(--mut);font-size:12px}
.tile b{display:block;font-size:20px;margin:2px 0}.tile small{color:var(--mut);font-size:12px}
.meta{color:var(--mut);font-size:12px;margin:10px 0 0}.meta .warn{color:var(--warn);font-weight:600}
details summary{cursor:pointer;font-weight:700;font-size:16px}
label{display:flex;flex-wrap:wrap;align-items:center;gap:8px;margin:6px 0}
input[type=text],input[type=url]{flex:1;min-width:180px;font:inherit;padding:8px 10px;border-radius:8px;border:1px solid var(--line);
background:var(--bg);color:var(--ink)}
input[type=range]{accent-color:var(--acc)}input[type=checkbox]{width:18px;height:18px;accent-color:var(--acc)}
.grid2{display:grid;grid-template-columns:repeat(auto-fill,minmax(230px,1fr));gap:4px 16px}
.toast{position:fixed;left:50%;bottom:20px;transform:translateX(-50%);background:var(--ink);color:var(--bg);
padding:10px 16px;border-radius:10px;font-weight:600;max-width:90vw;z-index:9}
[hidden]{display:none!important}
</style></head><body>
<header>
  <div class="brand"><span id="dot" class="dot"></span>Parakh Rover</div>
  <div class="chips"><span id="bat" class="chip">—</span><span id="net" class="chip">connecting…</span></div>
  <button id="estop" class="estop">STOP</button>
</header>
<div id="banner" class="banner" hidden></div>
<main>
  <section class="card">
    <h2>Camera</h2>
    <div class="camwrap"><img id="cam" alt="" hidden>
      <div id="camoff" class="camoff"><b>Camera offline</b><small>Power the ESP32 camera — it finds the rover by itself.</small></div></div>
    <div class="row">
      <button id="diag" class="primary">Diagnose crop</button>
      <a id="snap" class="btn" target="_blank" rel="noopener">Snapshot</a>
    </div>
    <div id="diagout" class="diag" hidden></div>
  </section>

  <section class="card">
    <h2>Drive <span id="lock" class="pill warn" hidden></span></h2>
    <div class="joywrap"><div id="joy" class="joy"><div id="knob" class="knob"></div></div></div>
    <label class="slider">Speed <input id="maxp" type="range" min="10" max="100" step="5"><b id="maxpv">—</b></label>
    <p class="hint">Laptop: W A S D or arrow keys · Shift = slow · Space = stop · <span id="mot">L 0 · R 0</span></p>
  </section>

  <section class="card">
    <h2>Soil probe <span id="pstate" class="pill">—</span></h2>
    <div class="big"><span id="soil">—</span><small>% moisture</small></div>
    <div class="sub" id="soilsub">No samples yet</div>
    <div class="row">
      <button id="psample" class="primary" data-cmd="probe sample">Take soil sample</button>
      <button data-cmd="probe lower">Lower</button>
      <button data-cmd="probe raise">Raise</button>
      <button data-cmd="probe read">Read now</button>
    </div>
    <table><thead><tr><th>#</th><th>When</th><th>Moisture</th><th>Raw</th><th>Air °C</th></tr></thead><tbody id="hist"></tbody></table>
  </section>

  <section class="card">
    <h2>Sensors</h2>
    <div class="tiles">
      <div class="tile"><span>Air (MQ-135)</span><b id="air">—</b><small id="airsub">—</small></div>
      <div class="tile"><span>Temperature</span><b id="temp">—</b><small>BMP280</small></div>
      <div class="tile"><span>Pressure</span><b id="press">—</b><small>hPa</small></div>
      <div class="tile"><span>Tilt</span><b id="tilt">—</b><small id="tiltsub">—</small></div>
      <div class="tile"><span>Obstacle</span><b id="dist">—</b><small id="distsub">HC-SR04</small></div>
      <div class="tile"><span>Battery</span><b id="batv">—</b><small id="batsub">—</small></div>
    </div>
    <p class="meta" id="meta"></p>
  </section>

  <section class="card wide">
    <details id="settings"><summary>Settings &amp; calibration</summary>
      <h3>Connections (saved in this browser)</h3>
      <label>AI base station <input id="aiurl" type="url" placeholder="http://192.168.4.2:8000"><button id="aitest">Test</button></label>
      <label>Camera address <input id="camurl" type="text" placeholder="automatic"></label>

      <h3>Motors</h3>
      <div class="grid2">
        <label><input type="checkbox" id="invl"> Invert left side</label>
        <label><input type="checkbox" id="invr"> Invert right side</label>
        <label><input type="checkbox" id="swap"> Swap left / right</label>
        <label><input type="checkbox" id="obst"> Stop for obstacles (HC-SR04)</label>
      </div>
      <div class="row"><button data-cmd="test left">Test left 1 s</button><button data-cmd="test right">Test right 1 s</button><button data-cmd="test both">Both forward 1 s</button></div>
      <p class="hint">Rover lifted off the ground. "Both forward" should spin every wheel toward the camera end. If one side runs backwards, tick its Invert box.</p>

      <h3>Probe position</h3>
      <div id="pcal">
        <label class="slider">Angle <input id="pjog" type="range" min="0" max="180" step="1"><b id="pjogv">—</b>°</label>
        <div class="row"><button data-cmd="probe setup">Save as UP</button><button data-cmd="probe setdown">Save as DOWN</button>
          <button id="trimm">Trim B −</button><button id="trimp">Trim B +</button><button data-cmd="probe halt">Freeze</button></div>
        <p class="hint" id="pcalinfo"></p>
        <p class="hint">Drag slowly until the rods are fully up, Save as UP. Then drag until they are as low as you want in soil, Save as DOWN. If a servo buzzes at rest, nudge Trim B until it goes quiet.</p>
      </div>
      <div id="pcalcr" hidden>
        <div class="row"><button data-cmd="probe nudge -200">Nudge up</button><button data-cmd="probe nudge 200">Nudge down</button><button data-cmd="probe setup">This is the top</button></div>
        <p class="hint">Continuous-rotation servos: the probe moves on timers (PROBE_CR_* in config.h).</p>
      </div>

      <h3>Soil sensor</h3>
      <div class="row"><button data-cmd="cal soildry">Probe in dry air → save dry</button><button data-cmd="cal soilwet">Probe in water → save wet</button></div>
      <p class="hint" id="soilcal"></p>

      <h3>Air sensor &amp; tilt</h3>
      <div class="row"><button data-cmd="cal air">Calibrate in clean outdoor air</button><button data-cmd="cal level">Rover is level → set tilt zero</button></div>
      <p class="hint" id="aircal"></p>
    </details>
  </section>
</main>
<div id="toast" class="toast" hidden></div>
<script>
const $=id=>document.getElementById(id);
const store={get:(k,d='')=>{try{return localStorage.getItem(k)??d}catch(e){return d}},set:(k,v)=>{try{localStorage.setItem(k,v)}catch(e){}}};
const f=(v,d=1)=>v==null||Number.isNaN(+v)?'—':Number(v).toFixed(d);
const ago=s=>s<60?`${s|0}s ago`:s<3600?`${s/60|0} min ago`:`${s/3600|0} h ago`;
let ws=null,live=false,S=null,camBase='',lastMsg=null,lastSample=null,toastT=0;

function toast(t){const e=$('toast');e.textContent=t;e.hidden=false;clearTimeout(toastT);toastT=setTimeout(()=>e.hidden=true,3500)}
function connect(){
  ws=new WebSocket(`ws://${location.host}/ws`);
  ws.onopen=()=>{live=true;$('dot').className='dot on'};
  ws.onclose=()=>{live=false;$('dot').className='dot';$('net').textContent='reconnecting…';setTimeout(connect,1000)};
  ws.onerror=()=>ws.close();
  ws.onmessage=e=>{let d;try{d=JSON.parse(e.data)}catch(_){return}render(d)};
}
const send=c=>{if(live&&ws.readyState===1){ws.send(c);return true}return false};
function cmd(c){if(!send(c))fetch('/api/cmd?c='+encodeURIComponent(c)).catch(()=>{})}
function estop(){cmd('stop');send('stop');joyEnd()}
$('estop').onclick=estop;
document.querySelectorAll('[data-cmd]').forEach(b=>b.onclick=()=>cmd(b.dataset.cmd));

// ——— joystick ———
const joy=$('joy'),knob=$('knob');let jx=0,jy=0,joyOn=false;
const shape=v=>Math.sign(v)*(0.35*Math.abs(v)+0.65*v*v);
function joyMove(e){const r=joy.getBoundingClientRect(),R=r.width/2;let dx=(e.clientX-r.left-R)/R,dy=(e.clientY-r.top-R)/R;
  const m=Math.hypot(dx,dy);if(m>1){dx/=m;dy/=m}
  knob.style.transform=`translate(calc(-50% + ${dx*R*.7}px),calc(-50% + ${dy*R*.7}px))`;
  jx=Math.abs(dx)<.08?0:Math.round(shape(dx)*100);jy=Math.abs(dy)<.08?0:Math.round(-shape(dy)*100)}
joy.addEventListener('pointerdown',e=>{joyOn=true;joy.setPointerCapture(e.pointerId);joyMove(e)});
joy.addEventListener('pointermove',e=>{if(joyOn)joyMove(e)});
function joyEnd(){if(!joyOn)return;joyOn=false;jx=jy=0;knob.style.transform='translate(-50%,-50%)';send('j 0 0')}
['pointerup','pointercancel','lostpointercapture'].forEach(t=>joy.addEventListener(t,joyEnd));

// ——— keyboard ———
const keys=new Set();let slow=false;const DRIVE=['w','a','s','d','arrowup','arrowdown','arrowleft','arrowright'];
addEventListener('keydown',e=>{if(e.target.tagName==='INPUT')return;const k=e.key.toLowerCase();slow=e.shiftKey;
  if(k===' '){e.preventDefault();estop();return}if(DRIVE.includes(k)){e.preventDefault();keys.add(k)}});
addEventListener('keyup',e=>{slow=e.shiftKey;keys.delete(e.key.toLowerCase());if(!keys.size&&!joyOn)send('j 0 0')});
addEventListener('blur',()=>{if(keys.size){keys.clear();send('j 0 0')}});
function keyVec(){if(!keys.size)return null;let x=0,y=0;const h=k=>keys.has(k);
  if(h('w')||h('arrowup'))y+=100;if(h('s')||h('arrowdown'))y-=100;if(h('a')||h('arrowleft'))x-=70;if(h('d')||h('arrowright'))x+=70;
  const s=slow?.5:1;return{x:Math.round(x*s),y:Math.round(y*s)}}
setInterval(()=>{if(joyOn)send(`j ${jx} ${jy}`);else{const k=keyVec();if(k)send(`j ${k.x} ${k.y}`)}},80);

// ——— speed slider ———
$('maxp').oninput=e=>$('maxpv').textContent=e.target.value+'%';
$('maxp').onchange=e=>cmd('set max '+e.target.value);

// ——— settings ———
['invl','invr','swap','obst'].forEach(id=>$(id).onchange=e=>cmd(`set ${id} ${e.target.checked?1:0}`));
let jogT=0;$('pjog').oninput=e=>{$('pjogv').textContent=e.target.value;clearTimeout(jogT);jogT=setTimeout(()=>cmd('probe jog '+e.target.value),60)};
$('trimm').onclick=()=>S&&cmd('probe trim '+(S.prb.trim-1));$('trimp').onclick=()=>S&&cmd('probe trim '+(S.prb.trim+1));
$('aiurl').value=store.get('aiurl');$('camurl').value=store.get('camurl');
$('aiurl').onchange=e=>store.set('aiurl',e.target.value.trim());
$('camurl').onchange=e=>{store.set('camurl',e.target.value.trim());camBase=null};
const aiBase=()=>store.get('aiurl').trim().replace(/\/+$/,'');
$('aitest').onclick=async()=>{const a=aiBase();if(!a)return toast('Enter the address printed by basestation/app.py');
  try{const r=await fetch(a+'/api/health');const d=await r.json();toast(`Base station OK — model: ${d.model}`)}catch(e){toast("Can't reach "+a)}};

// ——— camera ———
const cam=$('cam');let camStream='';
function camUrls(){const o=store.get('camurl').trim();let host='';
  if(o)host=o.replace(/^https?:\/\//,'').replace(/\/.*$/,'');else if(S&&S.cam&&S.cam.ip&&S.cam.age<60)host=S.cam.ip;
  return host?{base:`http://${host}`,stream:`http://${host.split(':')[0]}:81/stream`}:null}
function updateCam(){const u=camUrls(),b=u?u.base:'';if(b===camBase)return;camBase=b;
  cam.hidden=!u;
  if(!u){cam.removeAttribute('src');$('snap').removeAttribute('href');return}
  camStream=u.stream;cam.src=camStream;$('snap').href=u.base+'/capture'}
cam.onerror=()=>{setTimeout(()=>{if(camStream)cam.src=camStream+'?t='+Date.now()},3000)};
setInterval(()=>{$('camoff').hidden=!!(camBase&&cam.naturalWidth)},1000);

// ——— crop diagnosis (runs on the laptop base station) ———
$('diag').onclick=async()=>{const a=aiBase(),out=$('diagout');out.hidden=false;
  if(!a){out.textContent='Set the AI base station address in Settings (run basestation/app.py on your laptop).';$('settings').open=true;return}
  if(!camBase){out.textContent='Camera is offline.';return}
  out.textContent='Capturing and analysing…';$('diag').disabled=true;
  try{const r=await fetch(`${a}/api/diagnose?cam=${encodeURIComponent(camBase)}`,{method:'POST'});const d=await r.json();
    if(!r.ok)throw new Error(d.error||('HTTP '+r.status));renderDiag(d,a)}
  catch(e){out.textContent='Diagnosis failed: '+e.message}
  finally{$('diag').disabled=false}};
function esc(s){return String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]))}
function renderDiag(d,a){const out=$('diagout');const top=d.top||[];
  let h=`<img src="${esc(a+d.image)}" alt=""><div><div class="lbl">${esc(d.summary)}</div>`;
  h+=`<div class="sub">${esc(d.note||'')}</div><ol>`+top.map(t=>`<li>${esc(t.label)} — ${(t.score*100).toFixed(0)}%</li>`).join('')+'</ol>';
  if(d.second_opinion)h+=`<div class="sub"><b>Second opinion:</b> ${esc(d.second_opinion.summary)}</div>`;
  out.innerHTML=h+'</div>'}

// ——— soil history ———
async function loadSamples(){try{const r=await fetch('/api/samples');const a=await r.json();
  $('hist').innerHTML=a.slice(0,8).map(s=>`<tr><td>${s.id}</td><td>${ago(S.up-s.up)}</td><td>${f(s.pct,0)}%</td><td>${s.raw}</td><td>${f(s.temp,1)}</td></tr>`).join('')}catch(e){}}

// ——— telemetry ———
const LOCKS={probe:'Probe down — driving locked',battery:'Battery critical',update:'Updating firmware'};
function render(d){S=d;
  const b=d.bat,bc=$('bat');
  if(b.v==null){bc.textContent='no battery sensor';bc.className='chip'}
  else{bc.textContent=`${f(b.v)} V · ${b.pct}%`;bc.className='chip '+(['','warn','bad'][b.lvl]||'')}
  $('net').textContent=d.net.mode==='AP'?`Hotspot · ${d.net.clients}`:`WiFi ${d.net.rssi} dBm`;
  let ban='';
  if(b.lvl===2)ban='Battery critical — motors and probe are off. Charge the pack.';
  else if(!d.prb.cal&&!d.prb.cr)ban='Probe not calibrated — open Settings → Probe position before taking samples.';
  else if(d.imu&&d.imu.tilt>25)ban=`Steep tilt: ${f(d.imu.tilt,0)}°`;
  $('banner').textContent=ban;$('banner').hidden=!ban;

  updateCam();
  const lk=d.drv.lock?LOCKS[d.drv.lock]:(d.drv.blocked?'Obstacle ahead':'');$('lock').textContent=lk;$('lock').hidden=!lk;
  if(document.activeElement!==$('maxp')){$('maxp').value=d.drv.max;$('maxpv').textContent=d.drv.max+'%'}
  $('mot').textContent=`L ${d.drv.l} · R ${d.drv.r}`;
  ['invl','invr','swap','obst'].forEach(id=>{if(document.activeElement!==$(id))$(id).checked=d.drv[id]});

  const p=d.prb;$('pstate').textContent=p.st;$('pstate').className='pill '+(p.st==='up'?'ok':'warn');
  ['probe sample','probe lower'].forEach(c=>document.querySelector(`[data-cmd="${c}"]`).disabled=b.lvl===2);
  $('pcal').hidden=p.cr;$('pcalcr').hidden=!p.cr;
  if(!p.cr&&document.activeElement!==$('pjog')){$('pjog').value=Math.round(p.pos);$('pjogv').textContent=Math.round(p.pos)}
  $('pcalinfo').textContent=`Saved: UP ${p.up}° · DOWN ${p.down}° · Trim B ${p.trim>0?'+':''}${p.trim}°`;

  const s=d.soil;
  if(s.id>0){$('soil').textContent=f(s.pct,0);$('soilsub').textContent=`Sample #${s.id} · ${ago(s.age)} · raw ${s.raw}`}
  if(s.id!==lastSample){lastSample=s.id;loadSamples()}
  $('soilcal').textContent=`Saved: dry ${s.dry} · wet ${s.wet} (raw ADC)`;

  const a=d.air;
  if(a.v==null){$('air').textContent='—';$('airsub').textContent='not connected'}
  else if(!a.warm){$('air').textContent=f(a.v,2)+' V';$('airsub').textContent='warming up…'}
  else if(a.ppm!=null){$('air').textContent=f(a.ppm,0);$('airsub').textContent='ppm CO₂-eq (rough)'}
  else{$('air').textContent=f(a.v,2)+' V';$('airsub').textContent='calibrate in Settings'}
  $('aircal').textContent=a.calib?'Calibrating air sensor…':(a.cal?'Air sensor calibrated.':'Air sensor not calibrated yet (needs 2 min warm-up first).');
  $('temp').textContent=d.env?f(d.env.t,1)+' °C':'—';$('press').textContent=d.env?f(d.env.p,0):'—';
  if(d.imu){$('tilt').textContent=f(d.imu.tilt,0)+'°';$('tiltsub').textContent=`roll ${f(d.imu.roll,0)} · pitch ${f(d.imu.pitch,0)}`}
  else{$('tilt').textContent='—';$('tiltsub').textContent='no IMU'}
  $('dist').textContent=d.dist==null?'—':f(d.dist,0)+' cm';$('distsub').textContent=d.drv.obst?'auto-stop on':'auto-stop off';
  $('batv').textContent=b.v==null?'—':f(b.v,2)+' V';$('batsub').textContent=b.v==null?'add the divider':['OK','low','critical'][b.lvl];
  const bo=d.rst==='brownout'?'<span class="warn">brownout</span>':esc(d.rst);
  $('meta').innerHTML=`fw ${esc(d.v)} · up ${ago(d.up).replace(' ago','')} · last restart: ${bo} · brownouts so far: ${d.bo}`;
  if(lastMsg!==null&&d.msg.id!==lastMsg&&d.msg.t)toast(d.msg.t);lastMsg=d.msg.id;
}
connect();
</script></body></html>)HTML";
