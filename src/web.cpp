#include "web.h"
#include "settings.h"
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <ArduinoJson.h>
#include "battery.h"

static WebServer server(80);

// ---------- Сама сторінка ----------
// Пошук міста виконує браузер телефона/комп'ютера (у нього є інтернет),
// годинник лише зберігає вибрані координати.
static const char PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="uk"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Годинник — налаштування</title>
<style>
body{margin:0;font-family:system-ui,sans-serif;background:#f4f4f2;color:#1e2227}
main{max-width:480px;margin:0 auto;padding:20px 16px 40px}
h1{font-size:22px;margin:4px 0 16px}
section{background:#fff;border-radius:12px;padding:16px;margin-bottom:12px}
h2{font-size:15px;margin:0 0 12px}
label{display:block;font-size:14px;margin:10px 0 4px;color:#4a4f57}
input,select,button{font:inherit;font-size:16px}
input[type=text],input[type=number],select{width:100%;box-sizing:border-box;padding:10px;border:1px solid #cfd2d6;border-radius:8px;background:#fff}
.row{display:flex;gap:8px;align-items:center}
.row>*{flex:1}
button{padding:10px 14px;border:0;border-radius:8px;background:#e4e6e9;color:#1e2227;cursor:pointer}
button.main{background:#1e2227;color:#fff;width:100%;padding:12px;margin-top:4px}
.hint{font-size:13px;color:#5e636b;margin-top:6px}
#results button{display:block;width:100%;text-align:left;margin-top:6px;background:#f0f1f3}
.check{display:flex;gap:8px;align-items:center;font-size:15px;color:#1e2227}
.check input{width:20px;height:20px}
#msg{text-align:center;font-size:14px;min-height:20px;margin-top:10px}
table{width:100%;border-collapse:collapse}
th{font-size:13px;font-weight:500;color:#5e636b;text-align:left;padding:0 4px 6px}
td{padding:3px 4px}
td:first-child{font-weight:600;white-space:nowrap}
td select{padding:8px 4px}
td input[type=checkbox]{width:22px;height:22px}
</style></head><body><main>
<h1>Годинник — налаштування</h1>
<div class="hint" id="stat" style="margin:-8px 0 14px"></div>

<section><h2>Місто для погоди</h2>
<div class="row"><input type="text" id="q" placeholder="Назва міста"><button id="find" style="flex:0">Знайти</button></div>
<div id="results"></div>
<div class="hint" id="cur"></div>
</section>

<section><h2>Розклад</h2>
<table id="sched"><thead><tr><th>Ніч</th><th>з</th><th>до</th><th>Сигнал</th></tr></thead><tbody></tbody></table>
<div class="hint">Рядок «Пн → Вт» — ніч з вечора понеділка до ранку вівторка. «з» можна ставити й після 00:00; «—» — цієї ночі нічного режиму немає. Сигнал щогодини звучить лише вдень у позначені дні.</div>
<label for="vol">Гучність сигналу: <span id="volv"></span></label>
<div class="row"><input type="range" id="vol" min="1" max="10"><button id="test" style="flex:0">Перевірити</button></div>
</section>

<section><h2>Тривоги</h2>
<label class="check"><input type="checkbox" id="alOn"> Відстежувати повітряні тривоги</label>
<div class="row"><div style="flex:0 0 7em"><label for="uid">UID локації</label><input type="number" id="uid" min="1"></div>
<div><label for="lname">Назва на екрані</label><input type="text" id="lname" maxlength="60"></div></div>
<div class="hint">UID громади, району чи області — з <a href="https://docs.google.com/spreadsheets/d/1XnTOzcPHd1LZUrarR1Fk43FUyl8Ae6a6M7pcwDRjNdA/edit" target="_blank">повного списку локацій alerts.in.ua</a>. 1473 — м. Черкаси та Черкаська громада.</div>
<label for="tok">Токен API alerts.in.ua</label>
<input type="text" id="tok" autocomplete="off" spellcheck="false">
<div class="hint" id="tokh"></div>
<label class="check" style="margin-top:12px"><input type="checkbox" id="alNight"> Звук тривоги навіть уночі</label>
<label class="check" style="margin-top:8px"><input type="checkbox" id="ledOn"> Блимати світлодіодом під час сповіщень</label>
<div class="row" style="margin-top:12px"><button id="tRaid">Тест: тривога</button><button id="tYel">Тест: загроза</button><button id="tClear">Тест: відбій</button></div>
</section>

<section><h2>Вигляд</h2>
<label for="pal">Денна палітра</label>
<div class="row"><select id="pal"><option value="0">Пісок (світла)</option><option value="1">Мʼята (світла)</option><option value="2">Нічне море (темна)</option><option value="3">Ліс (темна)</option><option value="4">Випадкова — щодня нова</option><option value="5" id="myopt">Моя (збережена)</option></select></div>
<div class="row" style="margin-top:8px"><button id="reroll">Інша випадкова</button><button id="keep">Залишити цю</button></div>
<div class="hint">Вночі завжди темна. «Інша випадкова» — нові кольори просто зараз. «Залишити цю» — поточна випадкова стає постійною палітрою «Моя».</div>
</section>

<section><h2>Опади</h2>
<label for="pop">Показувати ймовірність опадів від, %</label>
<input type="number" id="pop" min="0" max="100" step="5">
</section>

<button class="main" id="save">Зберегти</button>
<div id="msg"></div>
</main><script>
const $=id=>document.getElementById(id);
let loc={city:'',lat:0,lon:0};
const DAYS=['Пн','Вт','Ср','Чт','Пт','Сб','Нд'];
const hh=h=>String(h).padStart(2,'0')+':00';
function sel(hours){const s=document.createElement('select');for(const h of hours)s.add(new Option(h===255?'—':hh(h),h));return s;}
const FROM=[255,18,19,20,21,22,23,0,1,2,3,4,5], UNTIL=[3,4,5,6,7,8,9,10,11,12];
for(let i=0;i<7;i++){
  const tr=document.createElement('tr');
  const td=x=>{const c=document.createElement('td');c.append(x);tr.append(c);};
  td(DAYS[i]+' → '+DAYS[(i+1)%7]);
  const f=sel(FROM);f.id='f'+i;td(f);
  const u=sel(UNTIL);u.id='u'+i;td(u);
  const c=document.createElement('input');c.type='checkbox';c.id='c'+i;c.title='Сигнал у '+DAYS[i];td(c);
  $('sched').tBodies[0].append(tr);
}
function showLoc(){$('cur').textContent='Зараз: '+(loc.city||'без назви')+' ('+loc.lat.toFixed(4)+', '+loc.lon.toFixed(4)+')';}
function msg(t){$('msg').textContent=t;}
$('vol').oninput=()=>$('volv').textContent=$('vol').value;
async function load(){
  const s=await (await fetch('/api/settings')).json();
  loc={city:s.city,lat:s.lat,lon:s.lon};showLoc();
  for(let i=0;i<7;i++){$('u'+i).value=s.nightUntil[i];$('f'+i).value=s.nightFrom[i];$('c'+i).checked=s.chimeDays[i];}
  $('vol').value=s.chimeVolume;$('volv').textContent=s.chimeVolume;
  $('myopt').hidden=!s.hasMyPalette;$('myopt').disabled=!s.hasMyPalette;
  $('pop').value=s.popMin;$('pal').value=s.dayPalette;
  $('alOn').checked=s.alertsOn;$('uid').value=s.locUid;$('lname').value=s.locName;$('alNight').checked=s.alertSoundNight;$('ledOn').checked=s.ledOn;
  $('tok').value='';$('tok').placeholder=s.hasToken?'збережено (залиш порожнім, щоб не міняти)':'встав токен';
  $('tokh').textContent=s.hasToken?'Токен збережено на годиннику. Щоб замінити — встав новий.':'Токен ще не задано — без нього тривоги не працюють.';
}
$('find').onclick=async()=>{
  const q=$('q').value.trim();if(!q)return;
  $('results').textContent='Шукаю…';
  try{
    const r=await (await fetch('https://geocoding-api.open-meteo.com/v1/search?count=5&language=uk&format=json&name='+encodeURIComponent(q))).json();
    $('results').textContent='';
    if(!r.results){$('results').textContent='Нічого не знайдено';return;}
    for(const p of r.results){
      const b=document.createElement('button');
      b.textContent=[p.name,p.admin1,p.country].filter(Boolean).join(', ');
      b.onclick=()=>{loc={city:p.name,lat:p.latitude,lon:p.longitude};showLoc();$('results').textContent='';msg('Місто вибрано — не забудь зберегти');};
      $('results').appendChild(b);
    }
  }catch(e){$('results').textContent='Пошук недоступний (немає інтернету?)';}
};
$('tRaid').onclick=()=>fetch('/api/alerttest?kind=2',{method:'POST'});
$('tYel').onclick=()=>fetch('/api/alerttest?kind=1',{method:'POST'});
$('tClear').onclick=()=>fetch('/api/alerttest?kind=0',{method:'POST'});
$('keep').onclick=async()=>{const r=await fetch('/api/keep',{method:'POST'});msg(r.ok?'Палітру збережено як «Моя» ✓':'Помилка');load();};
$('reroll').onclick=async()=>{$('pal').value=4;await fetch('/api/reroll',{method:'POST'});msg('Нові випадкові кольори ✓');};
$('test').onclick=()=>fetch('/api/chime?vol='+$('vol').value,{method:'POST'});
$('save').onclick=async()=>{
  const r7=f=>[0,1,2,3,4,5,6].map(f);
  const body={city:loc.city,lat:loc.lat,lon:loc.lon,
    nightUntil:r7(i=>+$('u'+i).value),nightFrom:r7(i=>+$('f'+i).value),chimeDays:r7(i=>$('c'+i).checked),
    chimeVolume:+$('vol').value,popMin:+$('pop').value,dayPalette:+$('pal').value,
    alertsOn:$('alOn').checked,locUid:+$('uid').value,locName:$('lname').value.trim(),alertSoundNight:$('alNight').checked,ledOn:$('ledOn').checked};
  const t=$('tok').value.trim();if(t)body.alertToken=t;
  const r=await fetch('/api/settings',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)});
  msg(r.ok?'Збережено ✓':'Помилка збереження');
  if(r.ok)load();
};
async function stat(){try{const s=await (await fetch('/api/status')).json();
  $('stat').textContent='Батарея: '+(s.batPresent?s.batVolts.toFixed(2)+' В · ≈'+s.batPercent+'%':'не підключена')+' · WiFi '+s.rssi+' dBm';}catch(e){}}
stat();setInterval(stat,5000);
load().catch(()=>msg('Не вдалося прочитати налаштування'));
</script></body></html>)HTML";

// ---------- Обробники ----------

static void handlePage() {
  server.send_P(200, "text/html; charset=utf-8", PAGE);
}

static void handleGet() {
  JsonDocument d;
  d["city"] = settings.city;
  d["lat"] = settings.lat;
  d["lon"] = settings.lon;
  for (int i = 0; i < 7; i++) {
    d["nightUntil"][i] = settings.nightUntil[i];
    d["nightFrom"][i]  = settings.nightFrom[i];
    d["chimeDays"][i]  = (settings.chimeDays >> i & 1) == 1;
  }
  d["chimeVolume"] = settings.chimeVolume;
  d["popMin"] = settings.popMin;
  d["dayPalette"] = settings.dayPalette;
  d["hasMyPalette"] = settings.hasMyPalette;
  d["alertsOn"] = settings.alertsOn;
  d["locUid"] = settings.locUid;
  d["locName"] = settings.locName;
  d["alertSoundNight"] = settings.alertSoundNight;
  d["ledOn"] = settings.ledOn;
  d["hasToken"] = settings.alertToken[0] != 0;   // сам токен назад не віддаємо
  String out;
  serializeJson(d, out);
  server.send(200, "application/json", out);
}

static void handlePost() {
  JsonDocument d;
  if (deserializeJson(d, server.arg("plain"))) {
    server.send(400, "text/plain", "bad json");
    return;
  }
  float lat = d["lat"] | settings.lat;
  float lon = d["lon"] | settings.lon;
  bool locationChanged = fabsf(lat - settings.lat) > 0.0001f || fabsf(lon - settings.lon) > 0.0001f;

  strlcpy(settings.city, d["city"] | settings.city, sizeof(settings.city));
  settings.lat         = constrain(lat, -90.0f, 90.0f);
  settings.lon         = constrain(lon, -180.0f, 180.0f);
  for (int i = 0; i < 7; i++) {
    int from  = d["nightFrom"][i] | (int)settings.nightFrom[i];
    int until = constrain(d["nightUntil"][i] | (int)settings.nightUntil[i], 0, 12);
    if (from != NIGHT_OFF) {
      from = constrain(from, 0, 23);
      if (from < 12 && until <= from) until = min(from + 1, 12);   // після півночі: кінець пізніше за початок
    }
    settings.nightFrom[i]  = from;
    settings.nightUntil[i] = until;
    bool on = d["chimeDays"][i] | ((settings.chimeDays >> i & 1) == 1);
    settings.chimeDays = on ? (settings.chimeDays | (1 << i)) : (settings.chimeDays & ~(1 << i));
  }
  settings.chimeVolume = constrain(d["chimeVolume"] | settings.chimeVolume, 1, 10);
  settings.popMin      = constrain(d["popMin"] | settings.popMin, 0, 100);
  settings.dayPalette  = constrain(d["dayPalette"] | settings.dayPalette, 0, 5);
  if (settings.dayPalette == 5 && !settings.hasMyPalette) settings.dayPalette = 2;
  settings.alertsOn    = d["alertsOn"] | settings.alertsOn;
  settings.locUid      = max(1, (int)(d["locUid"] | settings.locUid));
  strlcpy(settings.locName, d["locName"] | settings.locName, sizeof(settings.locName));
  settings.alertSoundNight = d["alertSoundNight"] | settings.alertSoundNight;
  settings.ledOn       = d["ledOn"] | settings.ledOn;
  if (d["alertToken"].is<const char*>())
    strlcpy(settings.alertToken, d["alertToken"].as<const char*>(), sizeof(settings.alertToken));
  settingsSave();
  Serial.println("Налаштування збережено");

  server.send(200, "application/json", "{\"ok\":true}");
  onSettingsChanged(locationChanged);
}

static void handleChime() {
  int vol = constrain(server.arg("vol").toInt(), 1, 10);
  server.send(200, "application/json", "{\"ok\":true}");
  playChime(vol);
}

static void handleAlertTest() {
  server.send(200, "application/json", "{\"ok\":true}");
  testAlert(constrain(server.arg("kind").toInt(), 0, 2));
}

static void handleKeep() {
  keepRandomPalette();
  server.send(200, "application/json", "{\"ok\":true}");
  onSettingsChanged(false);
}

static void handleReroll() {
  settings.dayPalette = 4;
  settings.randOffset++;
  settingsSave();
  server.send(200, "application/json", "{\"ok\":true}");
  onSettingsChanged(false);
}

static void handleStatus() {
  JsonDocument d;
  d["batPresent"] = batteryPresent();
  d["batVolts"]   = batteryVolts();
  d["batPercent"] = batteryPercent();
  d["rssi"]       = WiFi.RSSI();
  String out;
  serializeJson(d, out);
  server.send(200, "application/json", out);
}

void webBegin() {
  server.on("/", HTTP_GET, handlePage);
  server.on("/api/settings", HTTP_GET, handleGet);
  server.on("/api/settings", HTTP_POST, handlePost);
  server.on("/api/chime", HTTP_POST, handleChime);
  server.on("/api/alerttest", HTTP_POST, handleAlertTest);
  server.on("/api/reroll", HTTP_POST, handleReroll);
  server.on("/api/keep", HTTP_POST, handleKeep);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.onNotFound([] { server.send(404, "text/plain", "not found"); });
  server.begin();
  if (MDNS.begin("smartclock")) MDNS.addService("http", "tcp", 80);
  Serial.printf("Налаштування: http://smartclock.local або http://%s\n",
                WiFi.localIP().toString().c_str());
}

void webLoop() {
  server.handleClient();
}
