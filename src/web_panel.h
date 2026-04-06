#ifndef WEB_PANEL_H
#define WEB_PANEL_H

#include <Arduino.h>

const char WEB_PANEL_HTML[] PROGMEM = R"rawhtml(<!DOCTYPE html>
<html lang="pl">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>Stepper Controller</title>
<style>
*{margin:0;padding:0;box-sizing:border-box}
body{background:#1a1a2e;color:#e0e0e0;font-family:'Segoe UI',system-ui,sans-serif;font-size:14px;padding:12px;max-width:720px;margin:0 auto}
h1{font-size:1.3em;color:#0ff;margin-bottom:12px;text-align:center;text-transform:uppercase;letter-spacing:2px}
h2{font-size:1em;color:#8af;margin:0 0 8px 0;padding-bottom:4px;border-bottom:1px solid #333}
.card{background:#16213e;border:1px solid #0f3460;border-radius:6px;padding:12px;margin-bottom:10px}
.status-bar{display:flex;justify-content:space-between;align-items:center;flex-wrap:wrap;gap:8px}
.pos{font-family:'Courier New',monospace;font-size:2.2em;font-weight:bold;color:#0f0}
.status-badge{padding:4px 12px;border-radius:12px;font-weight:bold;font-size:0.85em;text-transform:uppercase}
.status-IDLE{background:#0a3;color:#fff}
.status-MOVING{background:#e80;color:#fff}
.ip-info{font-size:0.8em;color:#888;font-family:monospace}
.row{display:flex;gap:6px;margin-bottom:6px;flex-wrap:wrap;align-items:center}
.row label{min-width:100px;font-size:0.85em;color:#aaa}
input[type="number"],input[type="text"]{background:#0d1b3e;border:1px solid #0f3460;color:#fff;padding:6px 8px;border-radius:4px;font-family:monospace;font-size:0.9em;width:120px}
input[type="checkbox"]{accent-color:#0af}
select{background:#0d1b3e;border:1px solid #0f3460;color:#fff;padding:6px;border-radius:4px}
button{padding:8px 16px;border:none;border-radius:4px;cursor:pointer;font-weight:bold;font-size:0.85em;transition:opacity 0.2s}
button:hover{opacity:0.85}
button:active{opacity:0.7}
.btn-go{background:#0a0;color:#fff}
.btn-stop{background:#c00;color:#fff}
.btn-home{background:#08a;color:#fff}
.btn-zero{background:#660;color:#fff}
.btn-save{background:#06a;color:#fff}
.btn-group{display:flex;gap:6px;flex-wrap:wrap;margin-top:6px}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:6px}
.msg{padding:6px;border-radius:4px;margin-top:6px;font-size:0.85em;display:none}
.msg-ok{background:#0a3;color:#fff;display:block}
.msg-err{background:#a00;color:#fff;display:block}
@media(max-width:480px){.pos{font-size:1.6em}input[type="number"],input[type="text"]{width:90px}.grid2{grid-template-columns:1fr}}
</style>
</head>
<body>
<h1>Stepper Controller</h1>

<div class="card">
<h2>Status</h2>
<div class="status-bar">
<span class="pos" id="pos">0.0000</span>
<span class="status-badge status-IDLE" id="statusBadge">IDLE</span>
</div>
<div class="ip-info" id="ipInfo"></div>
</div>

<div class="card">
<h2>Manual Control</h2>
<div class="row">
<input type="number" id="relVal" value="10" step="0.1" placeholder="mm">
<button class="btn-go" onclick="moveRel()">Relative</button>
<input type="number" id="absVal" value="0" step="0.1" placeholder="mm">
<button class="btn-go" onclick="moveAbs()">Absolute</button>
</div>
<div class="btn-group">
<button class="btn-stop" onclick="doStop()">STOP</button>
<button class="btn-zero" onclick="doZero()">Set Zero</button>
<button class="btn-home" onclick="doHome()">Home</button>
</div>
<div class="msg" id="ctrlMsg"></div>
</div>

<div class="card">
<h2>Motion Settings</h2>
<div class="grid2">
<div class="row"><label>Steps/mm</label><input type="number" id="stepsPerMm" step="0.1"></div>
<div class="row"><label>Max speed mm/s</label><input type="number" id="maxSpeedMmS" step="0.1"></div>
<div class="row"><label>Accel mm/s2</label><input type="number" id="accelerationMmS2" step="1"></div>
<div class="row"><label>Homing mm/s</label><input type="number" id="homingSpeedMmS" step="0.1"></div>
</div>
<div class="row" style="margin-top:6px">
<label>Invert direction</label><input type="checkbox" id="invertDir">
</div>
</div>

<div class="card">
<h2>Pin Configuration</h2>
<div class="grid2">
<div class="row"><label>STEP pin</label><input type="number" id="stepPin" min="-1" max="41"></div>
<div class="row"><label>DIR pin</label><input type="number" id="dirPin" min="-1" max="41"></div>
<div class="row"><label>ENABLE pin</label><input type="number" id="enablePin" min="-1" max="41"></div>
<div class="row"><label>Limit pin</label><input type="number" id="limitSwitchPin" min="-1" max="41"></div>
</div>
<div class="row" style="margin-top:6px">
<label>Limit NC</label><input type="checkbox" id="limitSwitchNC">
</div>
</div>

<div class="card">
<h2>Network</h2>
<div class="grid2">
<div class="row"><label>IP</label><input type="text" id="ip" placeholder="192.168.1.100"></div>
<div class="row"><label>Gateway</label><input type="text" id="gateway" placeholder="192.168.1.1"></div>
<div class="row"><label>Subnet</label><input type="text" id="subnet" placeholder="255.255.255.0"></div>
<div class="row"><label>MAC</label><input type="text" id="mac" placeholder="DE:AD:BE:EF:FE:ED"></div>
</div>
</div>

<div style="text-align:center;margin-top:8px">
<button class="btn-save" onclick="saveSettings()">Save Settings</button>
</div>
<div class="msg" id="saveMsg"></div>

<script>
var statusTimer;
function $(id){return document.getElementById(id)}

function updateStatus(){
 fetch('/api/status').then(r=>r.json()).then(d=>{
  $('pos').textContent=d.pos.toFixed(4);
  var b=$('statusBadge');
  b.textContent=d.status;
  b.className='status-badge status-'+d.status;
 }).catch(()=>{});
}

function loadSettings(){
 fetch('/api/settings').then(r=>r.json()).then(d=>{
  $('stepsPerMm').value=d.stepsPerMm;
  $('maxSpeedMmS').value=d.maxSpeedMmS;
  $('accelerationMmS2').value=d.accelerationMmS2;
  $('homingSpeedMmS').value=d.homingSpeedMmS;
  $('invertDir').checked=d.invertDir;
  $('stepPin').value=d.stepPin;
  $('dirPin').value=d.dirPin;
  $('enablePin').value=d.enablePin;
  $('limitSwitchPin').value=d.limitSwitchPin;
  $('limitSwitchNC').checked=d.limitSwitchNC;
  $('ip').value=d.ip;
  $('gateway').value=d.gateway;
  $('subnet').value=d.subnet;
  $('mac').value=d.mac;
  $('ipInfo').textContent='IP: '+d.ip;
 }).catch(()=>{});
}

function showMsg(el,ok,txt){
 var m=$(el);m.textContent=txt;
 m.className='msg '+(ok?'msg-ok':'msg-err');
 setTimeout(()=>{m.className='msg';},3000);
}

function postApi(url,body,msgEl){
 return fetch(url,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)})
  .then(r=>r.json()).then(d=>{
   if(msgEl){showMsg(msgEl,d.ok!==false,d.error||'OK');}
   return d;
  }).catch(e=>{if(msgEl)showMsg(msgEl,false,'Connection error');});
}

function moveRel(){postApi('/api/move',{relative:parseFloat($('relVal').value)},'ctrlMsg')}
function moveAbs(){postApi('/api/move',{absolute:parseFloat($('absVal').value)},'ctrlMsg')}
function doStop(){postApi('/api/stop',{},'ctrlMsg')}
function doZero(){postApi('/api/zero',{},'ctrlMsg')}
function doHome(){postApi('/api/home',{},'ctrlMsg')}

function saveSettings(){
 var s={
  stepsPerMm:parseFloat($('stepsPerMm').value),
  maxSpeedMmS:parseFloat($('maxSpeedMmS').value),
  accelerationMmS2:parseFloat($('accelerationMmS2').value),
  homingSpeedMmS:parseFloat($('homingSpeedMmS').value),
  invertDir:$('invertDir').checked,
  stepPin:parseInt($('stepPin').value),
  dirPin:parseInt($('dirPin').value),
  enablePin:parseInt($('enablePin').value),
  limitSwitchPin:parseInt($('limitSwitchPin').value),
  limitSwitchNC:$('limitSwitchNC').checked,
  ip:$('ip').value,
  gateway:$('gateway').value,
  subnet:$('subnet').value,
  mac:$('mac').value
 };
 postApi('/api/settings',s,'saveMsg').then(d=>{
  if(d&&d.needsRestart)showMsg('saveMsg',true,'Saved! Restart needed for IP change.');
 });
}

loadSettings();
statusTimer=setInterval(updateStatus,500);
updateStatus();
</script>
</body>
</html>)rawhtml";

#endif
