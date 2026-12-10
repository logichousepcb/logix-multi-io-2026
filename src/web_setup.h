#pragma once
#include <Arduino.h>

// Lightweight captive-portal page (served at "/setup"). Kept minimal so it
// works in phone captive-portal mini browsers.
static const char SETUP_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Logix Multi IO - WiFi setup</title>
<style>
body{margin:0;font:15px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:#0f1419;color:#d8e0e8}
.box{max-width:420px;margin:24px auto;padding:20px;background:#171e26;border:1px solid #2a3542;border-radius:10px}
h1{font-size:19px;margin:0 0 4px}h1 b{color:#2fa4e7}
p{color:#8a99a8;margin:4px 0 14px;font-size:13px}
label{display:block;color:#8a99a8;font-size:12px;margin:12px 0 4px}
input{width:100%;box-sizing:border-box;background:#0f1419;color:#d8e0e8;border:1px solid #2a3542;border-radius:6px;padding:10px;font:inherit}
button{width:100%;margin-top:14px;background:#2fa4e7;color:#fff;border:0;border-radius:6px;padding:11px;font:inherit;cursor:pointer}
button.sec{background:#1e2731;border:1px solid #2a3542;color:#d8e0e8}
#list div{padding:9px 8px;border-bottom:1px solid #2a3542;cursor:pointer;display:flex;justify-content:space-between}
#list div span:last-child{color:#8a99a8}
#msg{margin-top:12px;font-size:14px}
a{color:#2fa4e7}
</style>
</head>
<body>
<div class="box">
  <h1><b>LoGiX</b> Multi IO</h1>
  <p>No Ethernet connection found. Choose a WiFi network for this device.</p>
  <button class="sec" id="scan" type="button">Scan for networks</button>
  <div id="list"></div>
  <form id="f">
    <label>Network (SSID)</label><input id="ssid" name="ssid" maxlength="32" required autocomplete="off">
    <label>Password</label><input id="pass" name="pass" type="password" maxlength="63" autocomplete="new-password">
    <button type="submit">Save &amp; connect</button>
  </form>
  <div id="msg"></div>
  <p style="margin-top:16px"><a href="/">Open full web interface</a></p>
</div>
<script>
var $=function(i){return document.getElementById(i)};
function esc(s){return String(s).replace(/[&<>"']/g,function(c){return{'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]})}
$('scan').onclick=function(){
  var b=this;b.disabled=true;b.textContent='Scanning...';
  fetch('/api/v1/network/wifi/scan').then(function(r){return r.json()}).then(function(l){
    $('list').innerHTML=l.length?l.map(function(n){return '<div data-s="'+esc(n.ssid)+'"><span>'+(n.secure?'&#128274; ':'')+esc(n.ssid)+'</span><span>'+n.rssi+' dBm</span></div>'}).join(''):'<p>No networks found</p>';
    Array.prototype.forEach.call($('list').querySelectorAll('div'),function(d){d.onclick=function(){$('ssid').value=d.getAttribute('data-s');$('pass').focus()}});
  }).catch(function(){$('list').innerHTML='<p>Scan failed</p>'}).then(function(){b.disabled=false;b.textContent='Scan for networks'});
};
$('f').onsubmit=function(e){
  e.preventDefault();
  var body=JSON.stringify({ssid:$('ssid').value,password:$('pass').value});
  fetch('/api/v1/network/wifi',{method:'PUT',headers:{'Content-Type':'application/json'},body:body})
    .then(function(r){return r.json().then(function(j){j.ok=r.ok;return j})}).then(function(j){
      $('msg').style.color=j.ok?'#3fb950':'#f85149';
      $('msg').textContent=j.ok?'Saved. The device is restarting and will join "'+$('ssid').value+'". Reconnect your phone/PC to that network and browse to the device.':j.error;
    }).catch(function(){$('msg').textContent='Request failed'});
};
</script>
</body>
</html>
)rawliteral";
