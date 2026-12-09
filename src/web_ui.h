#pragma once
#include <Arduino.h>

// Main web UI (single page, tabbed). Served at "/".
static const char INDEX_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Logix Multi IO</title>
<style>
:root{--bg:#0f1419;--panel:#171e26;--panel2:#1e2731;--line:#2a3542;--text:#d8e0e8;--muted:#8a99a8;--accent:#2fa4e7;--ok:#3fb950;--warn:#d29922;--bad:#f85149}
*{box-sizing:border-box}
body{margin:0;font:14px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--text)}
header{display:flex;align-items:center;gap:12px;padding:12px 20px;background:var(--panel);border-bottom:1px solid var(--line)}
header h1{font-size:17px;margin:0;font-weight:600;letter-spacing:.3px}
header h1 b{color:var(--accent)}
header .meta{margin-left:auto;color:var(--muted);font-size:12px;text-align:right}
nav{display:flex;gap:2px;padding:0 12px;background:var(--panel);border-bottom:1px solid var(--line);overflow-x:auto}
nav a{padding:10px 14px;color:var(--muted);text-decoration:none;border-bottom:2px solid transparent;white-space:nowrap}
nav a:hover{color:var(--text)}
nav a.active{color:var(--text);border-bottom-color:var(--accent)}
main{max-width:1100px;margin:0 auto;padding:20px}
section{display:none}
section.active{display:block}
h2{font-size:18px;margin:0 0 14px;font-weight:600}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(280px,1fr));gap:14px}
.card{background:var(--panel);border:1px solid var(--line);border-radius:8px;padding:16px;margin-bottom:14px}
.card h3{margin:0 0 10px;font-size:13px;text-transform:uppercase;letter-spacing:.6px;color:var(--muted);font-weight:600}
.big{font-size:22px;font-weight:600}
table{width:100%;border-collapse:collapse}
td,th{padding:6px 8px;border-bottom:1px solid var(--line);text-align:left;vertical-align:top}
th{color:var(--muted);font-weight:500;font-size:12px;text-transform:uppercase;letter-spacing:.4px}
table.kv td:first-child{color:var(--muted);width:42%}
tr:last-child td{border-bottom:none}
.mono{font-family:ui-monospace,SFMono-Regular,Consolas,monospace}
.pill{display:inline-block;padding:1px 8px;border-radius:10px;font-size:12px;background:var(--panel2);border:1px solid var(--line)}
.pill.ok{color:var(--ok);border-color:#2a5a35}.pill.warn{color:var(--warn);border-color:#5a4a1f}.pill.bad{color:var(--bad);border-color:#5a2a2a}.pill.info{color:var(--accent);border-color:#1f4a66}
.placeholder{border:1px dashed var(--line);border-radius:8px;padding:28px;text-align:center;color:var(--muted)}
button,.btn{background:var(--accent);color:#fff;border:0;border-radius:6px;padding:8px 14px;font:inherit;cursor:pointer}
button.sec{background:var(--panel2);color:var(--text);border:1px solid var(--line)}
button.danger{background:#a4302a}
button:disabled{opacity:.5;cursor:default}
input,select{background:var(--bg);color:var(--text);border:1px solid var(--line);border-radius:6px;padding:7px 9px;font:inherit;width:100%}
label{display:block;color:var(--muted);font-size:12px;margin:10px 0 4px}
.row{display:flex;gap:10px;align-items:end;flex-wrap:wrap}
.row>*{flex:1;min-width:120px}
.row>button{flex:0 0 auto}
.actions{display:flex;gap:8px;margin-top:14px;flex-wrap:wrap}
.msg{margin-top:10px;font-size:13px;min-height:1em}
.msg.ok{color:var(--ok)}.msg.bad{color:var(--bad)}
.banner{background:#3a2f12;border:1px solid #5a4a1f;color:#f0d78c;padding:10px 14px;border-radius:8px;margin-bottom:14px;display:none}
.netlist{max-height:220px;overflow:auto;margin-top:8px}
.netlist div{padding:6px 8px;border-bottom:1px solid var(--line);cursor:pointer;display:flex;justify-content:space-between}
.netlist div:hover{background:var(--panel2)}
progress{width:100%;height:10px;margin-top:10px}
.muted{color:var(--muted)}
</style>
</head>
<body>
<header>
  <h1><b>LoGiX</b> Multi IO</h1>
  <div class="meta"><div id="hdrHost">-</div><div id="hdrIp">-</div></div>
</header>
<nav id="tabs">
  <a href="#main">Main</a>
  <a href="#gpio">GPIO Config</a>
  <a href="#expander">Expander Config</a>
  <a href="#i2c">I2C</a>
  <a href="#display">Display Config</a>
  <a href="#connections">Connections</a>
  <a href="#info">Device Info</a>
</nav>
<main>
<div class="banner" id="apBanner">Setup mode: the device is running its own access point. Open <b>Connections</b> to enter WiFi credentials, or plug in an Ethernet cable.</div>

<!-- ============================== MAIN ============================== -->
<section id="main">
  <h2>Overview</h2>
  <div class="grid">
    <div class="card"><h3>Network</h3><div class="big" id="mIface">-</div><div class="mono" id="mIp">-</div><div class="muted" id="mHost"></div></div>
    <div class="card"><h3>System</h3><div class="big" id="mChip">-</div><div>Uptime <span id="mUp">-</span></div><div class="muted">Free heap <span id="mHeap">-</span></div></div>
    <div class="card"><h3>I2C Bus</h3><div class="big"><span id="mI2c">-</span> device(s)</div><div>MCP23017: <span id="mMcp">-</span></div><div>OLED: <span id="mOled">-</span></div></div>
  </div>
  <div class="card"><h3>I/O Status</h3><div class="placeholder">Input / output status will be shown here.</div></div>
</section>

<!-- ============================== GPIO ============================== -->
<section id="gpio">
  <h2>GPIO Config</h2>
  <div class="card">
    <h3>I2C bus pins</h3>
    <div class="row">
      <div><label>SDA pin</label><select id="i2cSda"></select></div>
      <div><label>SCL pin</label><select id="i2cScl"></select></div>
      <div><label>Speed</label><select id="i2cFreq"><option value="50000">50 kHz</option><option value="100000">100 kHz</option><option value="400000">400 kHz</option></select></div>
      <button id="btnI2cSave">Apply &amp; scan</button>
    </div>
    <div id="i2cMsg" class="msg"></div>
  </div>
  <div class="card"><h3>Native ESP32 pins</h3><div class="placeholder">GPIO configuration coming soon.</div></div>
  <div class="card"><h3>WT32-ETH01 pin reference</h3>
    <table><thead><tr><th>GPIO</th><th>Label</th><th>Notes</th></tr></thead><tbody>
      <tr><td class="mono">2</td><td>IO2</td><td>Strapping pin (must be low/floating at boot)</td></tr>
      <tr><td class="mono">4</td><td>IO4</td><td>Free</td></tr>
      <tr><td class="mono">5</td><td>RXD</td><td>UART2 RX, free</td></tr>
      <tr><td class="mono">12</td><td>IO12</td><td>Strapping pin - no pull-ups (flash voltage)</td></tr>
      <tr><td class="mono">14</td><td>IO14</td><td>Free (PWM at boot)</td></tr>
      <tr><td class="mono">15</td><td>IO15</td><td>Strapping pin (boot log)</td></tr>
      <tr><td class="mono">17</td><td>TXD</td><td>UART2 TX, free</td></tr>
      <tr><td class="mono">32</td><td>CFG</td><td>Free - default I2C SCL</td></tr>
      <tr><td class="mono">33</td><td>485_EN</td><td>Free - default I2C SDA</td></tr>
      <tr><td class="mono">35, 36, 39</td><td>IO35/36/39</td><td>Input only, no pull-ups</td></tr>
      <tr><td class="mono">0,16,18,19,21-23,25-27</td><td>-</td><td>Used by Ethernet (LAN8720)</td></tr>
    </tbody></table>
  </div>
</section>

<!-- ============================ EXPANDER ============================ -->
<section id="expander">
  <h2>Expander Config</h2>
  <div class="card"><h3>Detected MCP23017 expanders</h3><div id="expList" class="muted">-</div></div>
  <div class="card"><h3>Expander pin configuration</h3><div class="placeholder">MCP23017 pin configuration coming soon.</div></div>
</section>

<!-- =============================== I2C ============================== -->
<section id="i2c">
  <h2>I2C</h2>
  <div class="card">
    <h3>Detected devices</h3>
    <div id="i2cErr" class="msg bad"></div>
    <table><thead><tr><th>Address</th><th>Device</th><th>Description</th></tr></thead><tbody id="i2cTable"><tr><td colspan="3" class="muted">Loading...</td></tr></tbody></table>
    <div class="actions"><button id="btnScan">Rescan bus</button><span class="muted" id="i2cMeta" style="align-self:center"></span></div>
  </div>
  <div class="card muted">I2C pin and bus speed settings are on the <a href="#gpio">GPIO Config</a> page.</div>
</section>

<!-- ============================= DISPLAY ============================ -->
<section id="display">
  <h2>Display Config</h2>
  <div class="card"><h3>Detected display</h3><div id="dispDet" class="muted">-</div></div>
  <div class="card">
    <h3>Display settings</h3>
    <div class="row">
      <div><label>Status screen</label><select id="dispEn"><option value="1">Enabled</option><option value="0">Off</option></select></div>
      <div><label>Controller</label><select id="dispDrv"><option value="0">SSD1306 (0.96&quot;)</option><option value="1">SH1106 (1.3&quot;)</option></select></div>
      <div><label>Orientation</label><select id="dispFlip"><option value="0">Normal</option><option value="1">Rotated 180&deg;</option></select></div>
      <button id="btnDispSave">Apply</button>
    </div>
    <div id="dispMsg" class="msg"></div>
    <div class="muted" style="margin-top:8px">If the picture is shifted or has a stripe of noise on one side, switch the controller type.</div>
  </div>
</section>

<!-- =========================== CONNECTIONS ========================== -->
<section id="connections">
  <h2>Connections</h2>
  <div class="grid">
    <div class="card"><h3>Ethernet</h3><table class="kv" id="netEth"></table></div>
    <div class="card"><h3>WiFi</h3><table class="kv" id="netWifi"></table></div>
    <div class="card"><h3>Access Point</h3><table class="kv" id="netAp"></table></div>
  </div>
  <div class="card">
    <h3>WiFi setup</h3>
    <p class="muted" style="margin:0">Used when no Ethernet cable is connected. Saving restarts the device.</p>
    <div class="row">
      <div><label>Network (SSID)</label><input id="wSsid" maxlength="32" autocomplete="off"></div>
      <div><label>Password</label><input id="wPass" type="password" maxlength="63" autocomplete="new-password"></div>
    </div>
    <div class="actions">
      <button id="btnWScan" class="sec">Scan networks</button>
      <button id="btnWSave">Save &amp; connect</button>
      <button id="btnWForget" class="danger">Forget WiFi</button>
    </div>
    <div class="netlist" id="wList"></div>
    <div id="wMsg" class="msg"></div>
  </div>
</section>

<!-- =========================== DEVICE INFO ========================== -->
<section id="info">
  <h2>Device Info</h2>
  <div class="grid">
    <div class="card"><h3>Chip</h3><table class="kv" id="infChip"></table></div>
    <div class="card"><h3>Memory</h3><table class="kv" id="infMem"></table></div>
    <div class="card"><h3>Firmware</h3><table class="kv" id="infFw"></table></div>
    <div class="card"><h3>MAC addresses</h3><table class="kv" id="infMac"></table></div>
  </div>
  <div class="card">
    <h3>Firmware update</h3>
    <div class="row"><div><input type="file" id="fwFile" accept=".bin"></div><button id="btnFw">Upload</button></div>
    <progress id="fwProg" value="0" max="100" style="display:none"></progress>
    <div id="fwMsg" class="msg"></div>
  </div>
  <div class="card">
    <h3>Maintenance</h3>
    <div class="actions" style="margin-top:0"><button id="btnRestart" class="sec">Restart</button><button id="btnFactory" class="danger">Factory reset</button></div>
    <div id="mtMsg" class="msg"></div>
  </div>
</section>
</main>

<script>
const $=id=>document.getElementById(id);
const esc=s=>String(s??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
const kb=n=>n>=1048576?(n/1048576).toFixed(2)+' MB':(n/1024).toFixed(1)+' KB';
const pill=(t,c)=>`<span class="pill ${c}">${esc(t)}</span>`;
const kv=(el,rows)=>{$(el).innerHTML=rows.map(([k,v])=>`<tr><td>${esc(k)}</td><td>${v}</td></tr>`).join('')};
async function api(url,opt){const r=await fetch(url,opt);const j=await r.json();if(!r.ok||j.ok===false)throw new Error(j.error||r.statusText);return j}
const post=(url,data)=>api(url,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(data||{})});
function msg(el,text,ok){const e=$(el);e.textContent=text;e.className='msg '+(ok?'ok':'bad')}

/* ---------- tabs ---------- */
const loaders={main:loadSummary,gpio:loadI2cAll,expander:loadI2c,i2c:loadI2c,display:loadDisplay,connections:loadNet,info:loadInfo};
function showTab(){
  const id=(location.hash||'#main').slice(1);
  const name=$(id)?id:'main';
  document.querySelectorAll('section').forEach(s=>s.classList.toggle('active',s.id===name));
  document.querySelectorAll('#tabs a').forEach(a=>a.classList.toggle('active',a.getAttribute('href')==='#'+name));
  if(loaders[name])loaders[name]();
}
window.addEventListener('hashchange',showTab);

/* ---------- main ---------- */
async function loadSummary(){
  try{
    const s=await api('/api/summary');
    $('hdrHost').textContent=s.hostname+'.local';
    $('hdrIp').textContent=s.interface+' - '+s.ip;
    $('apBanner').style.display=s.apActive&&s.interface==='Access Point'?'block':'none';
    $('mIface').textContent=s.interface;$('mIp').textContent=s.ip;$('mHost').textContent=s.hostname+'.local';
    $('mChip').textContent=s.chipModel;$('mUp').textContent=s.uptime;$('mHeap').textContent=kb(s.heapFree)+' / '+kb(s.heapSize);
    $('mI2c').textContent=s.i2cCount;$('mMcp').textContent=s.mcp23017;$('mOled').textContent=s.oled?'detected':'not found';
  }catch(e){$('hdrIp').textContent='offline'}
}

/* ---------- i2c ---------- */
function renderI2c(d){
  $('i2cErr').textContent=d.error||'';
  $('i2cTable').innerHTML=d.devices.length?d.devices.map(x=>`<tr><td class="mono">${x.hex}</td><td>${x.kind==='mcp23017'?pill(x.name,'info'):x.kind==='oled'?pill(x.name,'ok'):esc(x.name)}</td><td class="muted">${esc(x.desc)}</td></tr>`).join('')
    :'<tr><td colspan="3" class="muted">No devices found</td></tr>';
  $('i2cMeta').textContent=`SDA ${d.sda} / SCL ${d.scl} @ ${d.freq/1000} kHz - ${d.count} device(s), scan ${d.scanMs} ms`;
  const mcp=d.devices.filter(x=>x.kind==='mcp23017');
  $('expList').innerHTML=mcp.length?'<table><thead><tr><th>Address</th><th>Expander</th><th>A2 A1 A0</th></tr></thead><tbody>'+mcp.map((x,i)=>{const a=x.addr-0x20;return `<tr><td class="mono">${x.hex}</td><td>Expander ${i+1}</td><td class="mono">${a>>2&1} ${a>>1&1} ${a&1}</td></tr>`}).join('')+'</tbody></table>':'No MCP23017 detected on the I2C bus.';
  const oled=d.devices.filter(x=>x.kind==='oled');
  $('dispDet').innerHTML=oled.length?oled.map(x=>`${pill('OLED','ok')} at <span class="mono">${x.hex}</span> <span class="muted">(${esc(x.desc)})</span>`).join('<br>'):'No OLED display detected (expected at 0x3C or 0x3D).';
}
async function loadI2c(){try{renderI2c(await api('/api/i2c'))}catch(e){}}
async function loadI2cAll(){
  loadI2c();
  try{
    const c=await api('/api/i2c/config');
    const opts=c.pins.map(p=>`<option value="${p}">GPIO ${p}</option>`).join('');
    $('i2cSda').innerHTML=opts;$('i2cScl').innerHTML=opts;
    $('i2cSda').value=c.sda;$('i2cScl').value=c.scl;$('i2cFreq').value=c.freq;
  }catch(e){}
}
$('btnScan').onclick=async()=>{const b=$('btnScan');b.disabled=true;try{renderI2c(await post('/api/i2c/scan'))}catch(e){$('i2cErr').textContent=e.message}b.disabled=false};
$('btnI2cSave').onclick=async()=>{
  try{const d=await post('/api/i2c/config',{sda:$('i2cSda').value,scl:$('i2cScl').value,freq:$('i2cFreq').value});renderI2c(d);msg('i2cMsg',d.error?'Saved - '+d.error:`Saved - ${d.count} device(s) found on SDA ${d.sda} / SCL ${d.scl}`,!d.error)}
  catch(e){msg('i2cMsg',e.message,false)}
};

/* ---------- display ---------- */
async function loadDisplay(){
  loadI2c();
  try{const d=await api('/api/display');$('dispEn').value=d.enabled?1:0;$('dispDrv').value=d.driver;$('dispFlip').value=d.flip?1:0}catch(e){}
}
$('btnDispSave').onclick=async()=>{
  try{const d=await post('/api/display',{enabled:$('dispEn').value,driver:$('dispDrv').value,flip:$('dispFlip').value});
    msg('dispMsg',d.active?`Saved - driving OLED at ${d.addr}`:d.detected?'Saved - display off':'Saved - no OLED detected on the I2C bus',true)}
  catch(e){msg('dispMsg',e.message,false)}
};

/* ---------- connections ---------- */
async function loadNet(){
  try{
    const n=await api('/api/net');
    const e=n.eth,w=n.wifi,a=n.ap;
    kv('netEth',[['Link',e.link?pill('up','ok'):pill('down','bad')],['IP',e.ip||'-'],['Netmask',e.mask||'-'],['Gateway',e.gateway||'-'],['DNS',e.dns||'-'],['Speed',e.link?`${e.speed} Mbps ${e.fullDuplex?'full':'half'} duplex`:'-'],['MAC',`<span class="mono">${e.mac}</span>`]]);
    kv('netWifi',[['Status',w.connected?pill('connected','ok'):(n.state==='eth_up'?pill('off (ethernet active)','info'):pill('not connected','warn'))],['Saved network',esc(w.savedSsid)||'<span class="muted">none</span>'],['IP',w.ip||'-'],['Gateway',w.gateway||'-'],['Signal',w.connected?`${w.rssi} dBm (ch ${w.channel})`:'-'],['MAC',`<span class="mono">${w.mac}</span>`]]);
    kv('netAp',[['Status',a.active?pill('active','warn'):pill('off','info')],['SSID',esc(a.ssid)],['Security',a.secured?'WPA2 (see config.h)':'open'],['IP',a.ip||'-'],['Clients',a.active?a.clients:'-']]);
    if(!$('wSsid').value&&w.savedSsid)$('wSsid').value=w.savedSsid;
  }catch(e){}
}
$('btnWScan').onclick=async()=>{
  const b=$('btnWScan');b.disabled=true;b.textContent='Scanning...';
  try{
    const l=await api('/api/wifi/scan');
    $('wList').innerHTML=l.length?l.map(n=>`<div data-ssid="${esc(n.ssid)}"><span>${n.secure?'&#128274; ':''}${esc(n.ssid)}</span><span class="muted">${n.rssi} dBm</span></div>`).join(''):'<div class="muted">No networks found</div>';
    $('wList').querySelectorAll('div[data-ssid]').forEach(d=>d.onclick=()=>{$('wSsid').value=d.dataset.ssid;$('wPass').focus()});
  }catch(e){msg('wMsg',e.message,false)}
  b.disabled=false;b.textContent='Scan networks';
};
$('btnWSave').onclick=async()=>{try{const r=await post('/api/wifi',{ssid:$('wSsid').value,pass:$('wPass').value});msg('wMsg',r.message,true)}catch(e){msg('wMsg',e.message,false)}};
$('btnWForget').onclick=async()=>{if(!confirm('Forget saved WiFi credentials and restart?'))return;try{const r=await post('/api/wifi/forget');msg('wMsg',r.message,true)}catch(e){msg('wMsg',e.message,false)}};

/* ---------- device info ---------- */
async function loadInfo(){
  try{
    const i=await api('/api/info');
    kv('infChip',[['Model',esc(i.chipModel)],['Revision',i.chipRevision],['Cores',i.cores],['CPU frequency',i.cpuMHz+' MHz'],['Features',esc(i.features)],['Chip ID',`<span class="mono">${i.chipId}</span>`],['Temperature',i.tempC==null?'-':i.tempC+' &deg;C <span class="muted">(approx.)</span>']]);
    kv('infMem',[['Flash size',kb(i.flashSize)],['Flash speed',(i.flashSpeed/1e6)+' MHz'],['Flash mode',i.flashMode],['Heap free / total',kb(i.heapFree)+' / '+kb(i.heapSize)],['Heap min free',kb(i.heapMin)],['Largest block',kb(i.heapMaxAlloc)],['PSRAM',i.psramSize?kb(i.psramFree)+' / '+kb(i.psramSize):'none']]);
    kv('infFw',[['Firmware',esc(i.fwName)+' v'+esc(i.fwVersion)],['Git revision','<span class="mono">'+esc(i.gitRev)+'</span>'],['Built',esc(i.buildDate)],['Sketch size',kb(i.sketchSize)],['OTA space',kb(i.sketchFree)],['Arduino core',esc(i.arduinoVersion)],['ESP-IDF',esc(i.idfVersion)],['Uptime',i.uptime],['Last reset',esc(i.resetReason)]]);
    kv('infMac',[['WiFi STA',`<span class="mono">${i.macWifiSta}</span>`],['WiFi AP',`<span class="mono">${i.macWifiAp}</span>`],['Ethernet',`<span class="mono">${i.macEth}</span>`],['Bluetooth',`<span class="mono">${i.macBt}</span>`]]);
  }catch(e){}
}
$('btnFw').onclick=()=>{
  const f=$('fwFile').files[0];if(!f){msg('fwMsg','Choose a firmware .bin file first',false);return}
  const fd=new FormData();fd.append('firmware',f,f.name);
  const x=new XMLHttpRequest();const p=$('fwProg');p.style.display='block';p.value=0;$('btnFw').disabled=true;
  x.upload.onprogress=e=>{if(e.lengthComputable)p.value=e.loaded/e.total*100};
  x.onload=()=>{let j={};try{j=JSON.parse(x.responseText)}catch(e){}msg('fwMsg',j.message||j.error||x.statusText,x.status===200);$('btnFw').disabled=false;if(x.status===200)setTimeout(()=>location.reload(),8000)};
  x.onerror=()=>{msg('fwMsg','Upload failed',false);$('btnFw').disabled=false};
  x.open('POST','/update');x.send(fd);
};
$('btnRestart').onclick=async()=>{if(!confirm('Restart the device?'))return;try{const r=await post('/api/restart');msg('mtMsg',r.message,true)}catch(e){msg('mtMsg',e.message,false)}};
$('btnFactory').onclick=async()=>{if(!confirm('Erase ALL settings (WiFi, I2C, ...) and restart?'))return;try{const r=await post('/api/factory-reset');msg('mtMsg',r.message,true)}catch(e){msg('mtMsg',e.message,false)}};

/* ---------- start ---------- */
showTab();loadSummary();
setInterval(()=>{const t=(location.hash||'#main').slice(1);loadSummary();if(t==='connections')loadNet()},5000);
</script>
</body>
</html>
)rawliteral";
