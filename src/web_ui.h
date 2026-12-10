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
.subtabs{display:flex;gap:6px;flex-wrap:wrap;margin-bottom:14px}
.subtabs button{background:var(--panel2);color:var(--text);border:1px solid var(--line);font-family:ui-monospace,Consolas,monospace;font-weight:600}
.subtabs button.present{color:var(--ok);border-color:#2a5a35}
.subtabs button.missing{color:var(--bad);border-color:#5a2a2a}
.subtabs button.sel{box-shadow:inset 0 -3px 0 currentColor;background:var(--bg)}
.dot{display:inline-block;width:10px;height:10px;border-radius:50%;background:var(--line);vertical-align:middle}
.dot.on{background:var(--ok)}
table.pins select{width:auto;min-width:110px;padding:4px 6px}
table.pins td{vertical-align:middle}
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
  <a href="#mqtt">MQTT</a>
  <a href="#connections">Connections</a>
  <a href="#info">Device Info</a>
  <a href="/api/docs" target="_blank" title="REST API documentation">API</a>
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
  <div class="card">
    <h3>Backup &amp; restore</h3>
    <div class="actions" style="margin-top:0">
      <button id="btnExpBackup">Save expander config</button>
      <button class="sec" id="btnExpRestore">Load expander config</button>
      <input type="file" id="expFile" accept=".json,application/json" style="display:none">
      <span class="muted" style="align-self:center">Downloads / restores the pin types and names of every expander as a JSON file.</span>
    </div>
    <div id="expBkMsg" class="msg"></div>
  </div>
  <div class="card">
    <div class="subtabs" id="expTabs"></div>
    <div id="expBody" class="muted">Loading...</div>
    <div class="actions"><button class="sec" id="btnExpScan">Rescan I2C bus</button><span class="muted" style="align-self:center">New MCP23017s get a tab automatically and are remembered.</span></div>
  </div>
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
  <div class="card"><h3>Display status</h3><div id="dispDet" class="muted">-</div></div>
  <div class="card">
    <h3>Display settings</h3>
    <div class="row">
      <div><label>Status screen</label><select id="dispEn"><option value="1">Enabled</option><option value="0">Off</option></select></div>
      <div style="flex:2"><label>Display type</label><select id="dispType"></select></div>
      <div><label>Rotation</label><select id="dispRot"></select></div>
      <div id="dispInvBox"><label>Colours</label><select id="dispInv"><option value="0">Normal</option><option value="1">Inverted</option></select></div>
    </div>
    <div id="dispSpi" style="margin-top:10px">
      <h3 style="margin-top:6px">SPI pins</h3>
      <div class="row">
        <div><label>CS</label><select id="spiCs"></select></div>
        <div><label>DC (A0 / RS)</label><select id="spiDc"></select></div>
        <div><label>RST</label><select id="spiRst"></select></div>
        <div><label>MOSI (SDA / DIN)</label><select id="spiMosi"></select></div>
        <div><label>SCLK (SCL / CLK)</label><select id="spiSclk"></select></div>
      </div>
      <div class="muted" id="dispI2cNote" style="margin-top:6px"></div>
    </div>
    <div class="actions"><button id="btnDispSave">Apply</button><button class="sec" id="btnDispDefaults">Board default pins</button></div>
    <div id="dispMsg" class="msg"></div>
    <div class="muted" id="dispHint" style="margin-top:8px"></div>
  </div>
</section>

<!-- =============================== MQTT ============================= -->
<section id="mqtt">
  <h2>MQTT</h2>
  <div class="card"><h3>Status</h3><table class="kv" id="mqStat"></table></div>
  <div class="card">
    <h3>Broker</h3>
    <div class="row">
      <div><label>MQTT</label><select id="mqEn"><option value="1">Enabled</option><option value="0">Off</option></select></div>
      <div style="flex:2"><label>Broker host / IP</label><input id="mqHost" maxlength="64" placeholder="192.168.1.10 or broker.local" autocomplete="off"></div>
      <div style="max-width:110px"><label>Port</label><input id="mqPort" type="number" min="1" max="65535" value="1883"></div>
    </div>
    <div class="row">
      <div><label>User name</label><input id="mqUser" maxlength="64" autocomplete="off"></div>
      <div><label>Password</label><input id="mqPass" type="password" maxlength="64" autocomplete="new-password"></div>
      <div style="flex:0"><button class="sec" id="btnMqClearPass" title="Remove the saved password">Clear password</button></div>
    </div>
    <div class="row">
      <div><label>Client id</label><input id="mqCid" maxlength="64" autocomplete="off"></div>
      <div style="flex:2"><label>Base topic</label><input id="mqBase" maxlength="64" autocomplete="off"></div>
    </div>
    <h3 style="margin-top:16px">Home Assistant</h3>
    <div class="row">
      <div><label>MQTT discovery</label><select id="mqDisc"><option value="1">On - pins appear in Home Assistant</option><option value="0">Off</option></select></div>
      <div><label>Discovery prefix</label><input id="mqPfx" maxlength="64" value="homeassistant"></div>
    </div>
    <div class="actions"><button id="btnMqSave">Save &amp; connect</button><button class="sec" id="btnMqRepub">Re-publish discovery &amp; states</button></div>
    <div id="mqMsg" class="msg"></div>
  </div>
  <div class="card">
    <h3>Topics</h3>
    <div class="muted" style="margin-bottom:8px">States are retained <span class="mono">ON</span> / <span class="mono">OFF</span>. Outputs and relays accept <span class="mono">ON</span>, <span class="mono">OFF</span> or <span class="mono">TOGGLE</span> on their <span class="mono">/set</span> topic. Pins set to Inactive are not published.</div>
    <div id="mqTopics" class="muted">-</div>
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
// REST API v1 (see /api/docs). Errors come back as {"error": "..."} with a non-2xx status.
async function api(url,opt){const r=await fetch('/api/v1'+url,opt);let j={};try{j=await r.json()}catch(e){}if(!r.ok)throw new Error(j.error||r.statusText);return j}
const send=(method,url,data)=>api(url,data===undefined?{method}:{method,headers:{'Content-Type':'application/json'},body:JSON.stringify(data)});
const post=(url,data)=>send('POST',url,data);
function msg(el,text,ok){const e=$(el);e.textContent=text;e.className='msg '+(ok?'ok':'bad')}

/* ---------- tabs ---------- */
const loaders={main:loadSummary,gpio:loadI2cAll,expander:loadExp,i2c:loadI2c,display:loadDisplay,mqtt:loadMqtt,connections:loadNet,info:loadInfo};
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
    const s=await api('/status');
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
  $('i2cErr').textContent=d.busError||'';
  $('i2cTable').innerHTML=d.devices.length?d.devices.map(x=>`<tr><td class="mono">${x.hex}</td><td>${x.kind==='mcp23017'?pill(x.name,'info'):x.kind==='oled'?pill(x.name,'ok'):esc(x.name)}</td><td class="muted">${esc(x.desc)}</td></tr>`).join('')
    :'<tr><td colspan="3" class="muted">No devices found</td></tr>';
  $('i2cMeta').textContent=`SDA ${d.sda} / SCL ${d.scl} @ ${d.frequency/1000} kHz - ${d.count} device(s), scan ${d.scanMs} ms`;
}
async function loadI2c(){try{renderI2c(await api('/i2c'))}catch(e){}}
async function loadI2cAll(){
  loadI2c();
  try{
    const c=await api('/i2c/config');
    const opts=c.pins.map(p=>`<option value="${p}">GPIO ${p}</option>`).join('');
    $('i2cSda').innerHTML=opts;$('i2cScl').innerHTML=opts;
    $('i2cSda').value=c.sda;$('i2cScl').value=c.scl;$('i2cFreq').value=c.frequency;
  }catch(e){}
}
$('btnScan').onclick=async()=>{const b=$('btnScan');b.disabled=true;try{renderI2c(await post('/i2c/scan'))}catch(e){$('i2cErr').textContent=e.message}b.disabled=false};
$('btnI2cSave').onclick=async()=>{
  try{const d=await send('PUT','/i2c/config',{sda:+$('i2cSda').value,scl:+$('i2cScl').value,frequency:+$('i2cFreq').value});renderI2c(d);msg('i2cMsg',d.busError?'Saved - '+d.busError:`Saved - ${d.count} device(s) found on SDA ${d.sda} / SCL ${d.scl}`,!d.busError)}
  catch(e){msg('i2cMsg',e.message,false)}
};

/* ---------- expanders ---------- */
let expData=null,expSel=null,expTimer=null,expDirty=false;
const TYPE_ORDER=['ibinary','binary','output','door','window','switch','relay','inactive'];
const pinName=p=>(p<8?'GPA':'GPB')+(p%8);
function renderExpTabs(){
  const xs=expData.expanders;
  if(!xs.length){$('expTabs').innerHTML='';$('expBody').innerHTML='No MCP23017 expanders found yet. Connect one (address 0x20-0x27) and rescan the I2C bus.';return}
  if(!xs.some(x=>x.address===expSel))expSel=(xs.find(x=>x.present)||xs[0]).address;
  $('expTabs').innerHTML=xs.map(x=>`<button class="${x.present?'present':'missing'}${x.address===expSel?' sel':''}" data-a="${x.address}" title="${x.present?'Detected':'Not detected'}">${x.hex}</button>`).join('');
  $('expTabs').querySelectorAll('button').forEach(b=>b.onclick=()=>{
    if(expDirty&&!confirm('Discard unsaved changes on this expander?'))return;
    expDirty=false;expSel=+b.dataset.a;renderExpTabs()});
  renderExpBody();
}
function renderExpBody(){
  const x=expData.expanders.find(e=>e.address===expSel);if(!x)return;
  const types=TYPE_ORDER.map(k=>expData.pinTypes.find(t=>t.key===k));
  const a=x.address-0x20;
  let h=`<div style="margin-bottom:10px">${x.present?pill('Detected','ok'):pill('Not detected','bad')} <span class="mono">${x.hex}</span>
    <span class="muted">- A2 A1 A0 = <span class="mono">${a>>2&1} ${a>>1&1} ${a&1}</span>${x.present?'':' - settings are kept until it is reconnected'}</span></div>`;
  h+='<table class="pins"><thead><tr><th>Pin</th><th>Name</th><th>Type</th><th>Direction</th><th>State</th></tr></thead><tbody>';
  for(const p of x.pins){
    let st='<span class="muted">-</span>';
    if(p.direction==='output'&&x.present)st=`<button class="sec" data-p="${p.pin}" data-on="${p.state?0:1}" style="padding:3px 10px">${p.state?'ON':'OFF'}</button>`;
    else if(p.state!==null)st=`<span class="dot${p.state?' on':''}"></span> ${p.state?'ON':'OFF'}`;
    h+=`<tr><td class="mono">${p.pin} <span class="muted">(${pinName(p.pin)})</span><br><span class="muted" style="font-size:11px">${p.id}</span></td>
      <td><input data-n="${p.pin}" maxlength="32" value="${esc(p.name)}" style="min-width:140px;padding:4px 6px"${p.defaultName?' class="muted"':''}></td>
      <td><select data-p="${p.pin}">${types.map(o=>`<option value="${o.key}"${o.key===p.type?' selected':''}>${o.name}</option>`).join('')}</select></td>
      <td>${p.direction==='unused'?'<span class="muted">unused</span>':p.direction==='output'?pill('Output','info'):'Input'}</td><td>${st}</td></tr>`;
  }
  h+='</tbody></table><div class="muted" style="margin-top:6px;font-size:12px">Clear a name to go back to the default name. The id under each pin is fixed (used for MQTT).</div>'
    +'<div class="actions"><button id="btnExpSave">Save</button>'+(x.present?'':'<button class="danger" id="btnExpForget">Forget this expander</button>')+'</div><div id="expMsg" class="msg"></div>';
  $('expBody').innerHTML=h;
  const dirty=el=>{expDirty=true;el.closest('tr').children[3].innerHTML='<span class="muted">unsaved</span>'};
  $('expBody').querySelectorAll('select').forEach(s=>s.onchange=()=>dirty(s));
  $('expBody').querySelectorAll('input[data-n]').forEach(i=>i.oninput=()=>{expDirty=true;i.classList.remove('muted')});
  $('expBody').querySelectorAll('button[data-p]').forEach(b=>b.onclick=async()=>{
    try{await send('PATCH',`/expanders/${x.hex}/pins/${b.dataset.p}`,{state:b.dataset.on==='1'});await refreshExp()}catch(e){msg('expMsg',e.message,false)}});
  $('btnExpSave').onclick=async()=>{
    const pins=x.pins.map(p=>({pin:p.pin,type:$('expBody').querySelector(`select[data-p="${p.pin}"]`).value,name:$('expBody').querySelector(`input[data-n="${p.pin}"]`).value}));
    try{await send('PATCH',`/expanders/${x.hex}`,{pins});expDirty=false;await refreshExp();msg('expMsg','Saved'+(x.present?' and applied':''),true)}catch(e){msg('expMsg',e.message,false)}
  };
  if($('btnExpForget'))$('btnExpForget').onclick=async()=>{
    if(!confirm(`Forget expander ${x.hex} and its pin settings?`))return;
    try{await send('DELETE',`/expanders/${x.hex}`);expSel=null;expDirty=false;await refreshExp()}catch(e){msg('expMsg',e.message,false)}
  };
}
async function refreshExp(){expData=await api('/expanders');renderExpTabs()}
async function loadExp(){
  try{await refreshExp()}catch(e){$('expBody').textContent=e.message}
  clearInterval(expTimer);
  // Refresh live states while the tab is open; paused while there are unsaved edits.
  expTimer=setInterval(async()=>{
    if(location.hash!=='#expander'){clearInterval(expTimer);return}
    if(expDirty||(document.activeElement&&['SELECT','INPUT'].includes(document.activeElement.tagName)))return;
    try{await refreshExp()}catch(e){}
  },2000);
}
$('btnExpBackup').onclick=async()=>{
  try{
    const cfg=await api('/expanders/config');
    const d=new Date(),pad=n=>String(n).padStart(2,'0');
    const stamp=`${d.getFullYear()}${pad(d.getMonth()+1)}${pad(d.getDate())}-${pad(d.getHours())}${pad(d.getMinutes())}`;
    const a=document.createElement('a');
    a.href=URL.createObjectURL(new Blob([JSON.stringify(cfg,null,2)],{type:'application/json'}));
    a.download=`${cfg.device||'logix'}-expanders-${stamp}.json`;
    document.body.appendChild(a);a.click();a.remove();setTimeout(()=>URL.revokeObjectURL(a.href),1000);
    msg('expBkMsg',`Saved ${cfg.expanders.length} expander(s) to ${a.download}`,true);
  }catch(e){msg('expBkMsg',e.message,false)}
};
$('btnExpRestore').onclick=()=>{
  if(expDirty&&!confirm('Discard unsaved changes on this expander?'))return;
  $('expFile').value='';$('expFile').click();
};
$('expFile').onchange=async()=>{
  const f=$('expFile').files[0];if(!f)return;
  let cfg;
  try{cfg=JSON.parse(await f.text())}catch(e){msg('expBkMsg','Not a valid JSON file: '+e.message,false);return}
  if(!cfg||cfg.format!=='logix-multi-io/expanders'||!Array.isArray(cfg.expanders)){msg('expBkMsg','This is not an expander config backup',false);return}
  const list=cfg.expanders.map(x=>x.address).join(', ')||'none';
  if(!confirm(`Restore expander config from "${f.name}"?\n\nExpanders: ${list}`+(cfg.device?`\nSaved from: ${cfg.device}`:'')+`\n\nPin types and names of these expanders will be overwritten.`))return;
  try{const r=await send('PUT','/expanders/config',cfg);expDirty=false;await refreshExp();msg('expBkMsg',r.message,true)}
  catch(e){msg('expBkMsg',e.message,false)}
};
$('btnExpScan').onclick=async()=>{const b=$('btnExpScan');b.disabled=true;try{await post('/i2c/scan');await loadExp()}catch(e){}b.disabled=false};

/* ---------- display ---------- */
let dispTypes=[];
const SPI_DEFAULTS={cs:5,dc:4,rst:2,mosi:17,sclk:33};  // PINOUT.md
function dispTypeChanged(){
  const t=dispTypes[$('dispType').value]||{};
  $('dispSpi').style.display=t.spi?'block':'none';
  $('dispInvBox').style.display=t.spi?'block':'none';
  const rot=$('dispRot').value;
  $('dispRot').innerHTML=(t.spi?[0,1,2,3]:[0,2]).map(r=>`<option value="${r}">${r*90}&deg;${t.spi?(r%2?' (landscape)':' (portrait)'):''}</option>`).join('');
  $('dispRot').value=[...$('dispRot').options].some(o=>o.value===rot)?rot:0;
  $('dispHint').textContent=t.spi?'Colours wrong (blue shows orange) or a black-on-white picture: toggle Colours. Image offset or noise along an edge on a 1.8" ST7735: try the other tab variant.'
    :'OLED is auto-detected on the I2C bus at 0x3C/0x3D. Picture shifted or noise on one side: switch between SSD1306 and SH1106.';
}
function fillDisp(d){
  dispTypes=d.types;
  $('dispType').innerHTML='<optgroup label="I2C OLED">'+d.types.filter(t=>!t.spi).map(t=>`<option value="${t.id}">${esc(t.name)}</option>`).join('')+'</optgroup>'
    +'<optgroup label="SPI colour TFT">'+d.types.filter(t=>t.spi).map(t=>`<option value="${t.id}">${esc(t.name)}</option>`).join('')+'</optgroup>';
  const opts=d.pins.map(p=>`<option value="${p}">GPIO ${p}${p===d.i2cSda?' (I2C SDA)':p===d.i2cScl?' (I2C SCL)':''}</option>`).join('');
  ['spiCs','spiDc','spiMosi','spiSclk'].forEach(id=>$(id).innerHTML=opts);
  $('spiRst').innerHTML='<option value="-1">Not connected</option>'+opts;
  $('dispEn').value=d.enabled?1:0;$('dispType').value=d.type;dispTypeChanged();
  $('dispRot').value=d.rotation;$('dispInv').value=d.invert?1:0;
  $('spiCs').value=d.cs;$('spiDc').value=d.dc;$('spiRst').value=d.rst;$('spiMosi').value=d.mosi;$('spiSclk').value=d.sclk;
  $('dispI2cNote').textContent=`I2C is on SDA GPIO${d.i2cSda} / SCL GPIO${d.i2cScl}; SPI pins must not overlap it.`;
  $('dispDet').innerHTML=d.active?`${pill('Active','ok')} ${esc(d.activeName)}${d.addr?` at <span class="mono">${d.addr}</span>`:''}`
    :`${pill('Not running','warn')} ${esc(d.inactiveReason||'')}`+(d.oledDetected?' <span class="muted">(an OLED is detected on the I2C bus)</span>':'');
}
async function loadDisplay(){
  try{fillDisp(await api('/display'))}catch(e){}
}
$('dispType').onchange=dispTypeChanged;
$('btnDispDefaults').onclick=()=>{$('spiCs').value=SPI_DEFAULTS.cs;$('spiDc').value=SPI_DEFAULTS.dc;$('spiRst').value=SPI_DEFAULTS.rst;$('spiMosi').value=SPI_DEFAULTS.mosi;$('spiSclk').value=SPI_DEFAULTS.sclk};
$('btnDispSave').onclick=async()=>{
  try{const d=await send('PUT','/display',{enabled:$('dispEn').value==='1',type:+$('dispType').value,rotation:+$('dispRot').value,invert:$('dispInv').value==='1',
      cs:+$('spiCs').value,dc:+$('spiDc').value,rst:+$('spiRst').value,mosi:+$('spiMosi').value,sclk:+$('spiSclk').value});
    fillDisp(d);msg('dispMsg',d.active?'Saved - display running':'Saved - '+(d.inactiveReason||'display not running'),d.active)}
  catch(e){msg('dispMsg',e.message,false)}
};

/* ---------- mqtt ---------- */
let mqTimer=null,mqHasPass=false;
const dur=s=>{const d=Math.floor(s/86400),h=Math.floor(s/3600)%24,m=Math.floor(s/60)%60;return (d?d+'d ':'')+(d||h?h+'h ':'')+m+'m '+(s%60)+'s'};
function renderMqStatus(m){
  const st=m.status,S={connected:['Connected','ok'],connecting:['Connecting...','warn'],error:['Not connected','bad'],no_network:['Waiting for network','warn'],disabled:['Off','info'],not_configured:['No broker set','info']}[st.state]||[st.state,'info'];
  const rows=[['State',pill(S[0],S[1])],['Broker',m.host?'<span class="mono">'+esc(m.host)+':'+m.port+'</span>':'-'],['Client id','<span class="mono">'+esc(m.effectiveClientId)+'</span>'],['Base topic','<span class="mono">'+esc(m.effectiveBaseTopic)+'</span>']];
  if(st.connected)rows.push(['Connected for',dur(st.connectedSeconds)]);
  if(st.lastError)rows.push(['Last error','<span style="color:var(--bad)">'+esc(st.lastError)+'</span>'+(st.retryInSeconds!==undefined?' <span class="muted">(retry in '+st.retryInSeconds+' s)</span>':'')]);
  rows.push(['Messages','sent '+st.published+', received '+st.received],['Connects',st.connects]);
  kv('mqStat',rows);
  $('btnMqRepub').disabled=!st.connected;
}
function fillMq(m){
  $('mqEn').value=m.enabled?'1':'0';$('mqHost').value=m.host;$('mqPort').value=m.port;$('mqUser').value=m.user;
  $('mqPass').value='';mqHasPass=m.hasPassword;$('mqPass').placeholder=m.hasPassword?'(saved - leave empty to keep)':'';
  $('mqCid').value=m.clientId;$('mqCid').placeholder=m.clientId?'':m.effectiveClientId;
  $('mqBase').value=m.baseTopic;$('mqBase').placeholder=m.baseTopic?'':m.effectiveBaseTopic;
  $('mqDisc').value=m.discovery?'1':'0';$('mqPfx').value=m.discoveryPrefix;
  $('btnMqClearPass').disabled=!m.hasPassword;
  renderMqStatus(m);
}
async function renderMqTopics(base){
  try{
    const io=await api('/io');
    let h=`<table class="pins"><thead><tr><th>Pin</th><th>Name</th><th>Type</th><th>State topic</th><th>Command topic</th></tr></thead><tbody>
      <tr><td class="muted">-</td><td>Availability</td><td class="muted">-</td><td class="mono">${esc(base)}/status</td><td class="muted">online / offline</td></tr>`;
    for(const p of io)h+=`<tr><td class="mono">${p.hex} ${p.pin}</td><td>${esc(p.name)}</td><td>${esc(p.type)}</td><td class="mono">${esc(base)}/${p.id}/state</td><td class="mono">${p.direction==='output'?esc(base)+'/'+p.id+'/set':'<span class="muted">-</span>'}</td></tr>`;
    $('mqTopics').innerHTML=h+'</tbody></table>'+(io.length?'':'<div class="muted" style="margin-top:6px">No active pins yet - set pin types on the Expander Config page.</div>');
  }catch(e){$('mqTopics').textContent=e.message}
}
async function loadMqtt(){
  try{const m=await api('/mqtt');fillMq(m);renderMqTopics(m.effectiveBaseTopic)}catch(e){msg('mqMsg',e.message,false)}
  clearInterval(mqTimer);
  mqTimer=setInterval(async()=>{
    if(location.hash!=='#mqtt'){clearInterval(mqTimer);return}
    try{renderMqStatus(await api('/mqtt'))}catch(e){}
  },3000);
}
$('btnMqSave').onclick=async()=>{
  const body={enabled:$('mqEn').value==='1',host:$('mqHost').value.trim(),port:+$('mqPort').value,user:$('mqUser').value,
    clientId:$('mqCid').value.trim(),baseTopic:$('mqBase').value.trim(),discovery:$('mqDisc').value==='1',discoveryPrefix:$('mqPfx').value.trim()};
  if($('mqPass').value)body.password=$('mqPass').value;
  try{const m=await send('PUT','/mqtt',body);fillMq(m);renderMqTopics(m.effectiveBaseTopic);msg('mqMsg',m.enabled?'Saved - connecting...':'Saved - MQTT is off',true)}
  catch(e){msg('mqMsg',e.message,false)}
};
$('btnMqClearPass').onclick=async()=>{
  if(!confirm('Remove the saved MQTT password?'))return;
  try{const m=await send('PUT','/mqtt',{password:''});fillMq(m);msg('mqMsg','Password removed',true)}catch(e){msg('mqMsg',e.message,false)}
};
$('btnMqRepub').onclick=async()=>{try{const r=await post('/mqtt/republish');msg('mqMsg',r.message,true)}catch(e){msg('mqMsg',e.message,false)}};

/* ---------- connections ---------- */
async function loadNet(){
  try{
    const n=await api('/network');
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
    const l=await api('/network/wifi/scan');
    $('wList').innerHTML=l.length?l.map(n=>`<div data-ssid="${esc(n.ssid)}"><span>${n.secure?'&#128274; ':''}${esc(n.ssid)}</span><span class="muted">${n.rssi} dBm</span></div>`).join(''):'<div class="muted">No networks found</div>';
    $('wList').querySelectorAll('div[data-ssid]').forEach(d=>d.onclick=()=>{$('wSsid').value=d.dataset.ssid;$('wPass').focus()});
  }catch(e){msg('wMsg',e.message,false)}
  b.disabled=false;b.textContent='Scan networks';
};
$('btnWSave').onclick=async()=>{try{const r=await send('PUT','/network/wifi',{ssid:$('wSsid').value,password:$('wPass').value});msg('wMsg',r.message,true)}catch(e){msg('wMsg',e.message,false)}};
$('btnWForget').onclick=async()=>{if(!confirm('Forget saved WiFi credentials and restart?'))return;try{const r=await send('DELETE','/network/wifi');msg('wMsg',r.message,true)}catch(e){msg('wMsg',e.message,false)}};

/* ---------- device info ---------- */
async function loadInfo(){
  try{
    const i=await api('/system');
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
  x.open('POST','/api/v1/system/firmware');x.send(fd);
};
$('btnRestart').onclick=async()=>{if(!confirm('Restart the device?'))return;try{const r=await post('/system/restart');msg('mtMsg',r.message,true)}catch(e){msg('mtMsg',e.message,false)}};
$('btnFactory').onclick=async()=>{if(!confirm('Erase ALL settings (WiFi, I2C, ...) and restart?'))return;try{const r=await post('/system/factory-reset');msg('mtMsg',r.message,true)}catch(e){msg('mtMsg',e.message,false)}};

/* ---------- start ---------- */
showTab();loadSummary();
setInterval(()=>{const t=(location.hash||'#main').slice(1);loadSummary();if(t==='connections')loadNet()},5000);
</script>
</body>
</html>
)rawliteral";
