#include "net_web.h"
#include "web_icon.h"
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <ArduinoOTA.h>
#include <time.h>

#ifndef LOFTED_OTA_PASSWORD
#define LOFTED_OTA_PASSWORD ""
#endif
#ifndef LOFTED_AP_PASSWORD
#define LOFTED_AP_PASSWORD ""
#endif
#ifndef LOFTED_GIT_HASH
#define LOFTED_GIT_HASH "unknown"
#endif

static WebServer g_server(80);

// Returns true if the request may proceed. When LOFTED_OTA_PASSWORD is set, sensitive
// endpoints (firmware upload, Wi-Fi credentials) require HTTP Basic auth (user "lofted").
static bool requireAdminAuth() {
    static const char *kPass = LOFTED_OTA_PASSWORD;
    if (kPass[0] == '\0') return true;
    if (g_server.authenticate("lofted", kPass)) return true;
    g_server.requestAuthentication(BASIC_AUTH, "Lofted");
    return false;
}

static const char kFaviconSvg[] PROGMEM =
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 128 128'>"
    "<defs><radialGradient id='g' cx='50%' cy='76%' r='60%'>"
    "<stop offset='0%' stop-color='#f5a642' stop-opacity='.38'/>"
    "<stop offset='100%' stop-color='#0e1014' stop-opacity='0'/>"
    "</radialGradient></defs>"
    "<rect width='128' height='128' rx='28' fill='#0e1014'/>"
    "<rect width='128' height='128' rx='28' fill='url(#g)'/>"
    "<circle cx='30' cy='30' r='2.2' fill='#9fb2d8'/>"
    "<circle cx='96' cy='28' r='2.4' fill='#9fb2d8'/>"
    "<circle cx='80' cy='42' r='1.6' fill='#9fb2d8' opacity='.7'/>"
    "<line x1='20' y1='88' x2='108' y2='88' stroke='#30384c' stroke-width='3' stroke-linecap='round'/>"
    "<path d='M26 88A38 38 0 0 1 102 88' fill='none' stroke='#f5a642' stroke-width='5' stroke-linecap='round'/>"
    "<circle cx='44' cy='55' r='11' fill='#f5a642' opacity='.25'/>"
    "<circle cx='44' cy='55' r='7.5' fill='#f5a642'/>"
    "</svg>";

static const char kIndexHtml[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8"/>
<meta name="viewport" content="width=device-width,initial-scale=1"/>
<meta name="theme-color" content="#0e1014"/>
<meta name="apple-mobile-web-app-capable" content="yes"/>
<meta name="apple-mobile-web-app-status-bar-style" content="black-translucent"/>
<meta name="apple-mobile-web-app-title" content="Lofted"/>
<link rel="icon" type="image/svg+xml" href="/favicon.svg"/>
<link rel="apple-touch-icon" sizes="180x180" href="/apple-touch-icon.png"/>
<title>Lofted</title>
<style>
  :root{--bg:#0e1014;--card:#171a21;--b:#262b36;--fg:#f2efe9;--mut:#8e96a8;--acc:#f5a642;--red:#e5483c;}
  *{box-sizing:border-box;font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif;}
  body{margin:0;background:var(--bg);color:var(--fg);padding:16px;max-width:520px;margin:auto;}
  h1{font-size:20px;margin:4px 0 2px;letter-spacing:.3px;display:flex;align-items:center;justify-content:space-between;gap:8px;}
  a.ver{font-family:ui-monospace,monospace;font-size:12px;font-weight:500;color:var(--mut);background:var(--card);border:1px solid var(--b);border-radius:7px;padding:3px 8px;text-decoration:none;}
  a.ver:hover{color:var(--acc);border-color:var(--acc);}
  .sub{color:var(--mut);font-size:13px;margin-bottom:16px;}
  .card{background:var(--card);border:1px solid var(--b);border-radius:14px;padding:14px 16px;margin-bottom:12px;}
  .row{display:flex;justify-content:space-between;align-items:center;gap:10px;margin:8px 0;}
  label{font-size:14px;color:var(--fg);}
  .val{font-family:ui-monospace,monospace;font-size:13px;color:var(--acc);}
  input[type=range]{width:100%;accent-color:var(--acc);height:6px;}
  .pills{display:flex;flex-wrap:wrap;gap:6px;margin-top:8px;}
  button,.pill{background:#222733;color:var(--fg);border:1px solid var(--b);border-radius:8px;padding:7px 11px;font-size:13px;cursor:pointer;}
  button.on,.pill.on{background:var(--acc);color:#111;border-color:var(--acc);font-weight:600;}
  button.red.on{background:var(--red);color:#fff;border-color:var(--red);}
  input[type=text],input[type=password],select{background:#101319;color:var(--fg);border:1px solid var(--b);border-radius:8px;padding:7px 10px;font-size:14px;}
  input[type=time]{-webkit-appearance:none;appearance:none;background:#101319;color:var(--fg);border:1px solid var(--b);border-radius:10px;padding:7px 12px;font-size:17px;font-weight:600;width:auto;min-width:118px;max-width:150px;text-align:center;}
  .alm{display:flex;align-items:center;justify-content:space-between;gap:10px;padding:9px 0;border-bottom:1px solid var(--b);}
  .alm:last-child{border-bottom:none;}
  .alm-r{display:flex;align-items:center;gap:10px;flex-shrink:0;}
  .sw{position:relative;display:inline-block;width:44px;height:26px;flex-shrink:0;}
  .sw input{opacity:0;width:0;height:0;position:absolute;}
  .sw span{position:absolute;inset:0;background:#262b36;border-radius:13px;transition:.18s;cursor:pointer;}
  .sw span:before{content:"";position:absolute;width:20px;height:20px;left:3px;top:3px;background:#f2efe9;border-radius:50%;transition:.18s;}
  .sw input:checked+span{background:var(--acc);}
  .sw input:checked+span:before{transform:translateX(18px);background:#111;}
  button.del{background:#2a191b;color:#f87171;border-color:#4c2328;padding:6px 10px;font-weight:700;border-radius:9px;}
  button.add{background:var(--acc);color:#111;border-color:var(--acc);font-weight:600;padding:7px 14px;border-radius:9px;}
  details.card>summary{cursor:pointer;list-style:none;display:flex;justify-content:space-between;align-items:center;font-size:14px;color:var(--fg);}
  details.card>summary::-webkit-details-marker{display:none;}
  details.card>summary:after{content:"▸";color:var(--mut);font-size:13px;}
  details.card[open]>summary:after{content:"▾";}
  .ok{color:#4ade80;font-size:13px;}
  .err{color:#f87171;font-size:13px;margin-top:4px;}
</style>
</head>
<body>
  <h1><span>Lofted</span><a class="ver" id="ver" href="https://github.com/dspani/Lofted" target="_blank" rel="noopener">Build --</a></h1>
  <div class="sub" id="status">Loading...</div>

  <div class="card">
    <div class="row"><label>Screen Brightness</label><span class="val" id="scrVal">--</span></div>
    <input id="scr" type="range" min="0" max="100" step="5" value="75"/>
    <div class="pills">
      <button onclick="setScr(0)">0%</button>
      <button onclick="setScr(1)">1%</button>
      <button onclick="setScr(10)">10%</button>
      <button onclick="setScr(50)">50%</button>
      <button onclick="setScr(100)">100%</button>
    </div>
  </div>

  <div class="card">
    <div class="row"><label>Warm Nightlight</label><span class="val" id="nlVal">--</span></div>
    <input id="nl" type="range" min="0" max="100" step="5" value="0"/>
    <div class="pills">
      <button onclick="setNl(0)">0%</button>
      <button onclick="setNl(3)">3%</button>
      <button onclick="setNl(25)">25%</button>
      <button onclick="setNl(60)">60%</button>
      <button onclick="setNl(100)">100%</button>
    </div>
  </div>

  <div class="card">
    <div class="row"><label>Clock Face</label></div>
    <div class="pills" id="faces">
      <button data-f="0" onclick="setFace(0)">Minimal Modern</button>
      <button data-f="1" onclick="setFace(1)">Editorial Serif</button>
      <button data-f="2" onclick="setFace(2)">Retro Nixie</button>
      <button data-f="3" onclick="setFace(3)">Ultra-Dark Night</button>
      <button data-f="4" onclick="setFace(4)">Orbital Horizon</button>
      <button data-f="5" onclick="setFace(5)">Live Weather</button>
      <button data-f="6" onclick="setFace(6)">Analog Chrono</button>
    </div>
    <div class="row" style="margin-top:12px;">
      <button id="btnRed" class="red" onclick="toggle('redMode')">Deep Red</button>
      <button id="btn24" onclick="toggle('use24h')">24H</button>
      <button id="btnUnit" onclick="toggle('useCelsius')">°F</button>
      <button id="btnRot" onclick="cycleRot()">Rot: 1</button>
    </div>
  </div>

  <div class="card">
    <form onsubmit="setLocation();return false;">
      <div class="row"><label>Weather Location</label><span class="val" id="wxLoc">--</span></div>
      <div class="row">
        <input id="wxQuery" type="text" placeholder="City or ZIP (e.g. Seattle or 94107)" style="width:100%"/>
        <button type="submit">Set</button>
      </div>
      <div id="wxMsg" class="ok"></div>
    </form>
  </div>

  <div class="card">
    <form onsubmit="saveAlarms(-1,true);return false;">
      <div class="row"><label>Alarms</label><span class="val" id="almCount"></span></div>
      <div id="alarms"></div>
      <div id="almMsg" class="err"></div>
    </form>
    <div class="row" style="margin-top:12px;"><label>Alarm Volume</label><span class="val" id="volVal">--</span></div>
    <input id="vol" type="range" min="0" max="100" step="5" value="65"/>
    <div class="row" style="margin-top:10px;"><label>Snooze Duration</label><span class="val" id="snzVal">9 min</span></div>
    <input id="snz" type="range" min="1" max="30" step="1" value="9"/>
    <div class="row" style="margin-top:10px;">
      <button id="btnSun" onclick="toggle('sunriseFade')">Wake-Up Nightlight Fade</button>
      <span class="val" id="sunVal">30s</span>
    </div>
    <input id="sunSec" type="range" min="5" max="60" step="5" value="30"/>
    <div class="pills" id="tones" style="margin-top:10px;">
      <button data-t="0" onclick="setTone(0)">Morning Bell</button>
      <button data-t="1" onclick="setTone(1)">Gentle Chord</button>
      <button data-t="2" onclick="setTone(2)">Classic Chime</button>
    </div>
    <div class="pills" style="margin-top:10px;">
      <button onclick="testSound()">Test Sound</button>
      <button id="btnSnz" onclick="snoozeAlarm()">Snooze (9m)</button>
      <button id="btnStop" class="red" onclick="stopSound()">Stop / Cancel Snooze</button>
    </div>
  </div>

  <div class="card" id="wifiCard" style="display:none">
    <form onsubmit="saveWifi();return false;">
      <div class="row"><label>Wi-Fi & Timezone</label></div>
      <div class="row"><input id="ssid" type="text" placeholder="Wi-Fi SSID" style="width:100%"/></div>
      <div class="row"><input id="pass" type="password" placeholder="Wi-Fi Password" style="width:100%"/></div>
      <div class="row"><input id="tz" type="text" placeholder="POSIX TZ (e.g. PST8PDT,M3.2.0,M11.1.0)" style="width:100%"/></div>
      <div class="row"><button type="submit">Save & Connect</button><span id="wifiMsg" class="ok"></span></div>
    </form>
  </div>

  <details class="card">
    <summary>Wireless OTA Update (.bin)</summary>
    <form id="otaForm" method="POST" action="/ota" enctype="multipart/form-data" style="margin-top:10px;">
      <div class="row">
        <input type="file" name="update" accept=".bin" style="font-size:13px;max-width:70%"/>
        <button type="submit">Flash</button>
      </div>
    </form>
    <div id="otaMsg" class="sub" style="margin:4px 0 0;"></div>
  </details>

<script>
let S = {};
async function api(url, opts){ const r = await fetch(url, opts); return r.json(); }
function render(){
  let st = `${S.time || '--:--'}  ·  ${S.ip || ''}  ·  ${S.mode || ''}`;
  if(S.snoozed){
    const m = Math.floor(S.snoozeRemSec/60), s = String(S.snoozeRemSec%60).padStart(2,'0');
    st += `  ·  ZZZ Snoozed (${m}:${s})`;
  }
  document.getElementById('status').textContent = st;
  if(S.gitHash){
    const v = document.getElementById('ver');
    const clean = S.gitHash.replace(/-dirty$/, '');
    v.textContent = 'Build ' + S.gitHash + ' ↗';
    v.href = clean !== 'unknown'
      ? 'https://github.com/dspani/Lofted/commit/' + encodeURIComponent(clean)
      : 'https://github.com/dspani/Lofted';
  }
  document.getElementById('wifiCard').style.display = (S.mode === 'Wi-Fi') ? 'none' : '';
  document.getElementById('btnStop').classList.toggle('on', !!(S.snoozed || S.alarmActive));
  document.getElementById('scr').value = S.screenPct;
  document.getElementById('scrVal').textContent = S.screenPct + '%';
  document.getElementById('nl').value = S.nightlightPct;
  document.getElementById('nlVal').textContent = S.nightlightPct + '%';
  if(S.alarmVolume !== undefined){
    document.getElementById('vol').value = S.alarmVolume;
    document.getElementById('volVal').textContent = S.alarmVolume + '%';
  }
  if(S.snoozeMin !== undefined){
    document.getElementById('snz').value = S.snoozeMin;
    document.getElementById('snzVal').textContent = S.snoozeMin + ' min';
    document.getElementById('btnSnz').textContent = `Snooze (${S.snoozeMin}m)`;
  }
  document.getElementById('btnSun').classList.toggle('on', !!S.sunriseFade);
  if(S.sunriseSec !== undefined){
    const sv = Math.min(60, Math.max(5, S.sunriseSec));
    document.getElementById('sunSec').value = sv;
    document.getElementById('sunSec').disabled = !S.sunriseFade;
    document.getElementById('sunVal').textContent = S.sunriseFade ? (sv >= 60 ? '1m' : `${sv}s`) : 'Off';
  }
  document.querySelectorAll('#tones button').forEach(b=>b.classList.toggle('on', Number(b.dataset.t)===S.alarmTone));
  document.querySelectorAll('#faces button').forEach(b=>b.classList.toggle('on', Number(b.dataset.f)===S.faceIndex));
  document.getElementById('btnRed').classList.toggle('on', !!S.redMode);
  document.getElementById('btn24').classList.toggle('on', !!S.use24h);
  document.getElementById('btnUnit').textContent = S.useCelsius ? '°C' : '°F';
  document.getElementById('btnRot').textContent = 'Rot: ' + S.rotation;
  document.getElementById('wxLoc').textContent = S.wxCity || 'Auto (IP)';
  if(!document.getElementById('ssid').value) document.getElementById('ssid').value = S.wifiSsid || '';
  if(!document.getElementById('tz').value) document.getElementById('tz').value = S.tzString || '';
  const box = document.getElementById('alarms');
  const editingAlarms = document.activeElement && document.activeElement.closest('#alarms') !== null;
  if(S.alarms && (!box.dataset.built || !editingAlarms)){
    box.dataset.built = '1';
    const active = S.alarms.filter(a => a.active)
      .sort((a, b) => (a.hour * 60 + a.minute) - (b.hour * 60 + b.minute));
    const cnt = active.filter(a => a.enabled).length;
    document.getElementById('almCount').textContent = active.length ? `${cnt} active` : 'None';
    let html = active.map((a, idx) => {
      const hh = String(a.hour).padStart(2,'0'), mm = String(a.minute).padStart(2,'0');
      const v = `${hh}:${mm}`;
      return `<div class="alm" data-idx="${idx}">
        <input type="time" class="at" value="${v}" data-orig="${v}" onblur="if(this.value&&this.value!==this.dataset.orig)saveAlarms()"/>
        <div class="alm-r">
          <label class="sw"><input type="checkbox" class="ae" ${a.enabled?'checked':''} onchange="saveAlarms()"/><span></span></label>
          <button type="button" class="del" title="Remove" onclick="delAlarm(${idx})">✕</button>
        </div>
      </div>`;
    }).join('');
    if(active.length < 4){
      html += `<div class="alm" data-new="1">
        <input type="time" id="newAt" value=""/>
        <button type="submit" class="add">+ Add</button>
      </div>`;
    }
    box.innerHTML = html;
  }
}
async function push(params){
  const q = new URLSearchParams(params).toString();
  S = await api('/api/set?' + q);
  render();
}
function setScr(v){ push({screenPct:v}); }
function setNl(v){ push({nightlightPct:v}); }
function setVol(v){ push({alarmVolume:v}); }
function setTone(t){ push({alarmTone:t}); }
async function testSound(){ await api('/api/audio?cmd=test'); }
async function snoozeAlarm(){ await api('/api/audio?cmd=snooze'); load(); }
async function stopSound(){ await api('/api/audio?cmd=stop'); load(); }
function setFace(f){ push({faceIndex:f}); }
function toggle(k){ push({[k]: S[k]?0:1}); }
function cycleRot(){ push({rotation: (S.rotation+1)&3}); }
document.getElementById('scr').addEventListener('input', e=>setScr(e.target.value));
document.getElementById('nl').addEventListener('input', e=>setNl(e.target.value));
document.getElementById('vol').addEventListener('input', e=>{ document.getElementById('volVal').textContent = e.target.value + '%'; });
document.getElementById('vol').addEventListener('change', e=>setVol(e.target.value));
document.getElementById('snz').addEventListener('input', e=>{ document.getElementById('snzVal').textContent = e.target.value + ' min'; });
document.getElementById('snz').addEventListener('change', e=>push({snoozeMin:e.target.value}));
document.getElementById('sunSec').addEventListener('input', e=>{ const v=Number(e.target.value); document.getElementById('sunVal').textContent = v>=60?'1m':`${v}s`; });
document.getElementById('sunSec').addEventListener('change', e=>push({sunriseSec:e.target.value}));
async function saveAlarms(removeIdx = -1, addNew = false){
  const msg = document.getElementById('almMsg');
  if(msg) msg.textContent = '';
  const list = [];
  const seen = new Set();
  let dup = false;
  document.querySelectorAll('#alarms .alm[data-idx]').forEach((row, i)=>{
    if(i === removeIdx) return;
    const en = row.querySelector('.ae').checked ? 1 : 0;
    const [h,m] = (row.querySelector('.at').value || '07:00').split(':');
    const key = Number(h)*60 + Number(m);
    if(seen.has(key)){ dup = true; return; }
    seen.add(key);
    list.push({active:1, en, h:Number(h), m:Number(m), lbl:'Alarm'});
  });
  const newAt = document.getElementById('newAt');
  if(addNew && removeIdx < 0){
    if(!newAt || !newAt.value){
      if(msg) msg.textContent = 'Select a time first';
      if(newAt) newAt.focus();
      return;
    }
    if(list.length < 4){
      const [h,m] = newAt.value.split(':');
      const key = Number(h)*60 + Number(m);
      if(seen.has(key)){
        if(msg) msg.textContent = 'An alarm already exists for that time';
        return;
      }
      seen.add(key);
      list.push({active:1, en:1, h:Number(h), m:Number(m), lbl:'Alarm'});
    }
  }
  if(dup){
    if(msg) msg.textContent = 'An alarm already exists for that time';
    document.getElementById('alarms').dataset.built = '';
    render();
    return;
  }
  list.sort((a, b) => (a.h * 60 + a.m) - (b.h * 60 + b.m));
  const p = {};
  for(let i=0;i<4;i++){
    const a = list[i];
    if(a){
      p['aa'+i]=1; p['ae'+i]=a.en; p['ah'+i]=a.h; p['am'+i]=a.m; p['al'+i]=a.lbl;
    } else {
      p['aa'+i]=0; p['ae'+i]=0; p['ah'+i]=7; p['am'+i]=0; p['al'+i]='';
    }
  }
  document.getElementById('alarms').dataset.built = '';
  S = await api('/api/alarms?' + new URLSearchParams(p).toString());
  render();
}
function delAlarm(idx){ saveAlarms(idx); }
async function saveWifi(){
  const q = new URLSearchParams({
    ssid: document.getElementById('ssid').value,
    pass: document.getElementById('pass').value,
    tz: document.getElementById('tz').value
  });
  const r = await fetch('/api/wifi', {method:'POST', body:q});
  document.getElementById('wifiMsg').textContent = r.ok ? 'Saved! Connecting...' : 'Not authorized';
}
async function setLocation(){
  const q = document.getElementById('wxQuery').value.trim();
  if(!q) return;
  document.getElementById('wxMsg').textContent = 'Looking up ' + q + '...';
  const r = await api('/api/location?q=' + encodeURIComponent(q));
  if(r.ok){
    document.getElementById('wxMsg').textContent = 'Set to ' + r.city + '!';
    load();
  } else {
    document.getElementById('wxMsg').textContent = 'Location not found';
  }
}
document.getElementById('otaForm').addEventListener('submit', async e=>{
  e.preventDefault();
  document.getElementById('otaMsg').textContent = 'Uploading firmware...';
  const fd = new FormData(e.target);
  const r = await fetch('/ota', {method:'POST', body:fd});
  document.getElementById('otaMsg').textContent = await r.text();
});
async function load(){ S = await api('/api/state'); render(); }
load(); setInterval(load, 5000);
</script>
</body></html>)HTML";

static String escapeJson(const char *s) {
    String out;
    while (*s) {
        if (*s == '"' || *s == '\\') out += '\\';
        out += *s++;
    }
    return out;
}

void LoftieNetWeb::begin(LoftieSettings *cfg, SettingsManager *store, WeatherService *weather,
                         LoftieAudio *audio, ChangeCallback onSettingsChanged,
                         std::function<void()> onSnoozeAlarm,
                         std::function<void()> onDismissAlarm,
                         std::function<bool(uint16_t &remSec)> getSnoozeStatus,
                         std::function<bool()> getAlarmActive) {
    _cfg = cfg;
    _store = store;
    _weather = weather;
    _audio = audio;
    _onChange = onSettingsChanged;
    _onSnooze = onSnoozeAlarm;
    _onDismiss = onDismissAlarm;
    _getSnooze = getSnoozeStatus;
    _getAlarmActive = getAlarmActive;

    WiFi.setHostname("lofted");
    if (_cfg->wifiSsid[0] != '\0') {
        connectWifi(_cfg->wifiSsid, _cfg->wifiPass);
    } else {
        startApFallback();
    }

    setupRoutes();
    g_server.begin();
    Serial.println("[WEB] HTTP server started on port 80");
}

void LoftieNetWeb::connectWifi(const char *ssid, const char *pass) {
    _apMode = false;
    _connecting = true;
    _connectStart = millis();
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid, pass);
    Serial.printf("[WIFI] Connecting to '%s'...\n", ssid);
}

void LoftieNetWeb::startApFallback() {
    _connecting = false;
    _apMode = true;
    _apRetryAt = millis() + 300000UL; // Retry saved Wi-Fi after 5 min if no AP clients are connected
    WiFi.mode(WIFI_AP);
    static const char *kApPass = LOFTED_AP_PASSWORD;
    if (strlen(kApPass) >= 8) {
        WiFi.softAP("Lofted-Clock", kApPass);
    } else {
        WiFi.softAP("Lofted-Clock");
    }
    Serial.printf("[WIFI] AP Mode active: SSID='Lofted-Clock' IP=%s\n",
                  WiFi.softAPIP().toString().c_str());
    startMdnsAndOta();
}

void LoftieNetWeb::startMdnsAndOta() {
    if (_otaReady) return;
    if (MDNS.begin("lofted")) {
        MDNS.addService("http", "tcp", 80);
        Serial.println("[MDNS] http://lofted.local ready");
    }
    ArduinoOTA.setHostname("lofted");
    if (LOFTED_OTA_PASSWORD[0] != '\0') {
        ArduinoOTA.setPassword(LOFTED_OTA_PASSWORD);
    }
    ArduinoOTA.onStart([this]() {
        Serial.println("[OTA] ArduinoOTA upload starting...");
        if (_onOtaStart) _onOtaStart();
    });
    ArduinoOTA.begin();
    _otaReady = true;
    Serial.println("[OTA] ArduinoOTA ready (lofted.local)");
}

bool LoftieNetWeb::isWifiConnected() const {
    return !_apMode && WiFi.status() == WL_CONNECTED;
}

void LoftieNetWeb::getIpString(char *out, size_t n) const {
    if (_apMode) {
        strlcpy(out, WiFi.softAPIP().toString().c_str(), n);
    } else if (WiFi.status() == WL_CONNECTED) {
        strlcpy(out, WiFi.localIP().toString().c_str(), n);
    } else {
        strlcpy(out, "connecting...", n);
    }
}

void LoftieNetWeb::loop() {
    if (_connecting) {
        if (WiFi.status() == WL_CONNECTED) {
            _connecting = false;
            Serial.printf("[WIFI] Connected! IP=%s\n", WiFi.localIP().toString().c_str());
            configTzTime(_cfg->tzString, "pool.ntp.org", "time.nist.gov");
            startMdnsAndOta();
            if (_onChange) _onChange("Wi-Fi Connected");
        } else if (millis() - _connectStart > 20000) {
            Serial.println("[WIFI] Connect timed out -> starting AP fallback");
            startApFallback();
        }
    } else if (_apMode && _cfg && _cfg->wifiSsid[0] != '\0' &&
               static_cast<int32_t>(millis() - _apRetryAt) >= 0) {
        if (WiFi.softAPgetStationNum() == 0) {
            Serial.println("[WIFI] Retrying saved Wi-Fi from AP fallback...");
            connectWifi(_cfg->wifiSsid, _cfg->wifiPass);
        } else {
            _apRetryAt = millis() + 300000UL;
        }
    }

    if (_otaReady) {
        ArduinoOTA.handle();
    }
    g_server.handleClient();
}

void LoftieNetWeb::setupRoutes() {
    auto buildStateJson = [this]() -> String {
        struct tm t{};
        char tbuf[16] = "--:--";
        if (getLocalTime(&t, 0)) {
            snprintf(tbuf, sizeof(tbuf), "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
        }
        char ipBuf[24];
        getIpString(ipBuf, sizeof(ipBuf));

        String j = "{";
        j += "\"time\":\"" + String(tbuf) + "\",";
        j += "\"ip\":\"" + String(ipBuf) + "\",";
        j += "\"mode\":\"" + String(_apMode ? "AP: Lofted-Clock" : (isWifiConnected() ? "Wi-Fi" : "Offline")) + "\",";
        j += "\"faceIndex\":" + String(_cfg->faceIndex) + ",";
        j += "\"screenPct\":" + String(_cfg->screenPct) + ",";
        j += "\"nightlightPct\":" + String(_cfg->nightlightPct) + ",";
        j += "\"alarmVolume\":" + String(_cfg->alarmVolume) + ",";
        j += "\"alarmTone\":" + String(_cfg->alarmTone) + ",";
        j += "\"snoozeMin\":" + String(_cfg->snoozeMin) + ",";
        j += "\"sunriseFade\":" + String(_cfg->sunriseFade ? "true" : "false") + ",";
        j += "\"sunriseSec\":" + String(_cfg->sunriseSec) + ",";
        j += "\"redMode\":" + String(_cfg->redMode ? "true" : "false") + ",";
        j += "\"use24h\":" + String(_cfg->use24h ? "true" : "false") + ",";
        j += "\"useCelsius\":" + String(_cfg->useCelsius ? "true" : "false") + ",";
        j += "\"rotation\":" + String(_cfg->rotation) + ",";
        j += "\"autoDim\":" + String(_cfg->autoDim ? "true" : "false") + ",";
        uint16_t snzRem = 0;
        bool snzOn = (_getSnooze && _getSnooze(snzRem));
        bool almOn = (_getAlarmActive && _getAlarmActive());
        j += "\"alarmActive\":" + String(almOn ? "true" : "false") + ",";
        j += "\"uptimeSec\":" + String(millis() / 1000UL) + ",";
        j += "\"gitHash\":\"" LOFTED_GIT_HASH "\",";
        j += "\"snoozed\":" + String(snzOn ? "true" : "false") + ",";
        j += "\"snoozeRemSec\":" + String(snzRem) + ",";
        j += "\"wifiSsid\":\"" + escapeJson(_cfg->wifiSsid) + "\",";
        j += "\"tzString\":\"" + escapeJson(_cfg->tzString) + "\",";
        const char *cityDisp = (_weather && _weather->data().city[0]) ? _weather->data().city : _cfg->wxCity;
        j += "\"wxCity\":\"" + escapeJson(cityDisp) + "\",";
        j += "\"alarms\":[";
        for (uint8_t i = 0; i < MAX_ALARMS; ++i) {
            if (i) j += ",";
            j += "{\"active\":" + String((_cfg->alarms[i].daysMask & 0x80) ? "true" : "false") +
                 ",\"enabled\":" + String(_cfg->alarms[i].enabled ? "true" : "false") +
                 ",\"hour\":" + String(_cfg->alarms[i].hour) +
                 ",\"minute\":" + String(_cfg->alarms[i].minute) +
                 ",\"label\":\"" + escapeJson(_cfg->alarms[i].label) + "\"}";
        }
        j += "]}";
        return j;
    };

    g_server.on("/", HTTP_GET, []() {
        g_server.sendHeader("Cache-Control", "no-store");
        g_server.send_P(200, "text/html", kIndexHtml);
    });

    g_server.on("/favicon.svg", HTTP_GET, []() {
        g_server.sendHeader("Cache-Control", "public, max-age=604800");
        g_server.send_P(200, "image/svg+xml", kFaviconSvg);
    });

    g_server.on("/apple-touch-icon.png", HTTP_GET, []() {
        g_server.sendHeader("Cache-Control", "public, max-age=604800");
        g_server.send_P(200, "image/png",
                        reinterpret_cast<const char *>(kAppleTouchIconPng),
                        sizeof(kAppleTouchIconPng));
    });

    g_server.on("/api/state", HTTP_GET, [buildStateJson]() {
        g_server.send(200, "application/json", buildStateJson());
    });

    g_server.on("/api/set", HTTP_GET, [this, buildStateJson]() {
        const char *toast = nullptr;
        if (g_server.hasArg("screenPct")) {
            int v = constrain(g_server.arg("screenPct").toInt(), 0, 100);
            _cfg->screenPct = static_cast<uint8_t>(v);
            toast = "Screen Updated";
        }
        if (g_server.hasArg("nightlightPct")) {
            int v = constrain(g_server.arg("nightlightPct").toInt(), 0, 100);
            _cfg->nightlightPct = static_cast<uint8_t>(v);
            toast = "Nightlight Updated";
        }
        if (g_server.hasArg("alarmVolume")) {
            int v = constrain(g_server.arg("alarmVolume").toInt(), 0, 100);
            _cfg->alarmVolume = static_cast<uint8_t>(v);
            if (_audio) _audio->setVolumePercent(_cfg->alarmVolume);
            toast = "Volume Updated";
        }
        if (g_server.hasArg("alarmTone")) {
            int v = constrain(g_server.arg("alarmTone").toInt(), 0, TONE_COUNT - 1);
            _cfg->alarmTone = static_cast<uint8_t>(v);
            toast = LoftieAudio::toneName(_cfg->alarmTone);
        }
        if (g_server.hasArg("snoozeMin")) {
            _cfg->snoozeMin = static_cast<uint8_t>(constrain(g_server.arg("snoozeMin").toInt(), 1, 30));
            toast = "Snooze Time Updated";
        }
        if (g_server.hasArg("sunriseFade")) {
            _cfg->sunriseFade = g_server.arg("sunriseFade").toInt() != 0;
            toast = _cfg->sunriseFade ? "Wake-Up Fade ON" : "Wake-Up Fade OFF";
        }
        if (g_server.hasArg("sunriseSec")) {
            _cfg->sunriseSec = static_cast<uint16_t>(constrain(g_server.arg("sunriseSec").toInt(), 5, 60));
            toast = "Fade Duration Updated";
        }
        if (g_server.hasArg("faceIndex")) {
            int v = constrain(g_server.arg("faceIndex").toInt(), 0, FACE_COUNT - 1);
            _cfg->faceIndex = static_cast<uint8_t>(v);
            toast = "Clock Face Changed";
        }
        if (g_server.hasArg("redMode")) {
            _cfg->redMode = g_server.arg("redMode").toInt() != 0;
            toast = _cfg->redMode ? "Red Mode ON" : "Red Mode OFF";
        }
        if (g_server.hasArg("use24h")) {
            _cfg->use24h = g_server.arg("use24h").toInt() != 0;
        }
        if (g_server.hasArg("useCelsius")) {
            _cfg->useCelsius = g_server.arg("useCelsius").toInt() != 0;
            toast = _cfg->useCelsius ? "Units: Celsius" : "Units: Fahrenheit";
        }
        if (g_server.hasArg("rotation")) {
            _cfg->rotation = static_cast<uint8_t>(g_server.arg("rotation").toInt() & 3);
            toast = "Rotation Changed";
        }
        _store->save(*_cfg);
        if (_onChange) _onChange(toast);
        g_server.send(200, "application/json", buildStateJson());
    });

    g_server.on("/api/alarms", HTTP_GET, [this, buildStateJson]() {
        for (uint8_t i = 0; i < MAX_ALARMS; ++i) {
            String si = String(i);
            bool active = g_server.hasArg("aa" + si) ? (g_server.arg("aa" + si).toInt() != 0) : false;
            _cfg->alarms[i].daysMask = active ? 0xFF : 0x7F;
            if (g_server.hasArg("ae" + si)) _cfg->alarms[i].enabled = active && (g_server.arg("ae" + si).toInt() != 0);
            if (g_server.hasArg("ah" + si)) _cfg->alarms[i].hour    = constrain(g_server.arg("ah" + si).toInt(), 0, 23);
            if (g_server.hasArg("am" + si)) _cfg->alarms[i].minute  = constrain(g_server.arg("am" + si).toInt(), 0, 59);
            if (g_server.hasArg("al" + si)) strlcpy(_cfg->alarms[i].label, g_server.arg("al" + si).c_str(), sizeof(_cfg->alarms[i].label));
        }
        // Keep active alarms sorted chronologically and deduplicate identical times (inactive slots at end)
        for (uint8_t i = 0; i + 1 < MAX_ALARMS; ++i) {
            for (uint8_t j = i + 1; j < MAX_ALARMS; ++j) {
                bool ai = (_cfg->alarms[i].daysMask & 0x80) != 0;
                bool aj = (_cfg->alarms[j].daysMask & 0x80) != 0;
                int ti = _cfg->alarms[i].hour * 60 + _cfg->alarms[i].minute;
                int tj = _cfg->alarms[j].hour * 60 + _cfg->alarms[j].minute;
                if (ai && aj && ti == tj) {
                    _cfg->alarms[j].daysMask = 0x7F;
                    _cfg->alarms[j].enabled  = false;
                    aj = false;
                }
                if ((!ai && aj) || (ai && aj && tj < ti)) {
                    AlarmSlot tmp = _cfg->alarms[i];
                    _cfg->alarms[i] = _cfg->alarms[j];
                    _cfg->alarms[j] = tmp;
                }
            }
        }
        _store->saveAlarms(*_cfg);
        if (_onChange) _onChange("Alarms Updated");
        g_server.send(200, "application/json", buildStateJson());
    });

    g_server.on("/api/audio", HTTP_GET, [this]() {
        String cmd = g_server.hasArg("cmd") ? g_server.arg("cmd") : "";
        if (cmd == "test" && _audio) {
            _audio->setVolumePercent(_cfg->alarmVolume);
            _audio->playTestChime(_cfg->alarmTone);
            if (_onChange) _onChange("Playing Test Chime");
        } else if (cmd == "snooze") {
            if (_onSnooze) _onSnooze();
        } else if (cmd == "stop") {
            if (_audio) _audio->stop();
            if (_onDismiss) _onDismiss();
        }
        g_server.send(200, "application/json", "{\"ok\":true}");
    });

    g_server.on("/api/location", HTTP_GET, [this]() {
        String q = g_server.hasArg("q") ? g_server.arg("q") : "";
        q.trim();
        float lat = 0, lon = 0;
        char city[32] = "";
        bool ok = (_weather && q.length() > 0 &&
                   _weather->geocodeAndSetLocation(q.c_str(), lat, lon, city, sizeof(city)));
        if (ok) {
            _cfg->wxCustomLoc = true;
            _cfg->wxLat = lat;
            _cfg->wxLon = lon;
            strlcpy(_cfg->wxCity, city, sizeof(_cfg->wxCity));
            _store->save(*_cfg);
            if (_onChange) _onChange("Location Updated");
            g_server.send(200, "application/json",
                          "{\"ok\":true,\"city\":\"" + escapeJson(city) + "\"}");
        } else {
            g_server.send(200, "application/json", "{\"ok\":false}");
        }
    });

    g_server.on("/api/wifi", HTTP_POST, [this]() {
        if (!requireAdminAuth()) return;
        if (g_server.hasArg("ssid")) {
            strlcpy(_cfg->wifiSsid, g_server.arg("ssid").c_str(), sizeof(_cfg->wifiSsid));
        }
        if (g_server.hasArg("pass")) {
            strlcpy(_cfg->wifiPass, g_server.arg("pass").c_str(), sizeof(_cfg->wifiPass));
        }
        if (g_server.hasArg("tz") && g_server.arg("tz").length() > 0) {
            strlcpy(_cfg->tzString, g_server.arg("tz").c_str(), sizeof(_cfg->tzString));
        }
        _store->saveWifi(_cfg->wifiSsid, _cfg->wifiPass);
        _store->save(*_cfg);
        g_server.send(200, "application/json", "{\"ok\":true}");
        if (_cfg->wifiSsid[0] != '\0') {
            delay(200);
            connectWifi(_cfg->wifiSsid, _cfg->wifiPass);
        }
    });

    // Browser OTA upload
    static bool s_otaSucceeded = false;
    g_server.on("/ota", HTTP_POST,
        []() {
            if (!requireAdminAuth()) return;
            bool ok = s_otaSucceeded && !Update.hasError();
            s_otaSucceeded = false;
            g_server.send(ok ? 200 : 400, "text/plain", ok ? "Update OK! Rebooting..." : "Update FAILED!");
            if (ok) { delay(400); ESP.restart(); }
        },
        [this]() {
            static bool authorized = false;
            HTTPUpload &up = g_server.upload();
            if (up.status == UPLOAD_FILE_START) {
                s_otaSucceeded = false;
                authorized = (LOFTED_OTA_PASSWORD[0] == '\0') ||
                             g_server.authenticate("lofted", LOFTED_OTA_PASSWORD);
                if (!authorized) {
                    Serial.println("[OTA] Rejected unauthenticated upload");
                    return;
                }
                Serial.printf("[OTA] Receiving: %s\n", up.filename.c_str());
                if (_onOtaStart) _onOtaStart();
                Update.begin(UPDATE_SIZE_UNKNOWN);
            } else if (!authorized) {
                return;
            } else if (up.status == UPLOAD_FILE_WRITE) {
                Update.write(up.buf, up.currentSize);
            } else if (up.status == UPLOAD_FILE_ABORTED) {
                Update.abort();
            } else if (up.status == UPLOAD_FILE_END) {
                if (Update.end(true)) {
                    s_otaSucceeded = true;
                    Serial.printf("[OTA] Success: %u bytes\n", up.totalSize);
                } else {
                    Update.printError(Serial);
                }
            }
        }
    );
}
