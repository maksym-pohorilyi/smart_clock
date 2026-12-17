#include "web.h"
#include "telegram.h"
#include "outage.h"
#include "settings.h"
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <DNSServer.h>
#include <Update.h>
#include <ArduinoJson.h>
#include "battery.h"

extern bool nightMode;   // з main.cpp
static WebServer server(80);
static DNSServer dns;
static bool portalMode = false;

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
<label for="src">Джерело</label>
<select id="src"><option value="0">alerts.in.ua</option><option value="1">ukrainealarm.com («Повітряна тривога»)</option></select>
<div class="row"><div style="flex:0 0 7em"><label for="uid">ID громади</label><input type="number" id="uid" min="1"></div>
<div><label for="lname">Назва на екрані</label><input type="text" id="lname" maxlength="60"></div></div>
<div class="row"><div><label for="raUid">ID району</label><input type="number" id="raUid" min="0"></div>
<div><label for="obUid">ID області</label><input type="number" id="obUid" min="0"></div></div>
<div class="hint">Номери громади, її району й області — з <a href="https://docs.google.com/spreadsheets/d/1XnTOzcPHd1LZUrarR1Fk43FUyl8Ae6a6M7pcwDRjNdA/edit" target="_blank">повного списку локацій alerts.in.ua</a> — у ukrainealarm номери ті самі. 1473 — м. Черкаси та Черкаська громада, 152 — Черкаський район, 24 — Черкаська область. Район і область потрібні для підпису типу загрози (БпЛА, балістика…).</div>
<div id="srcIn"><label for="tok">Токен API alerts.in.ua</label>
<input type="text" id="tok" autocomplete="off" spellcheck="false">
<div class="hint" id="tokh"></div></div>
<div id="srcUa"><label for="uatok">Ключ API ukrainealarm.com</label>
<input type="text" id="uatok" autocomplete="off" spellcheck="false">
<div class="hint" id="uatokh"></div>
<div class="hint">Перевірка раз на хвилину. Жовтий — тривога в іншій частині області.</div></div>
<label class="check" style="margin-top:12px"><input type="checkbox" id="alNight"> Звук тривоги навіть уночі</label>
<label class="check" style="margin-top:8px"><input type="checkbox" id="ledOn"> Блимати світлодіодом під час сповіщень</label>
<div class="row" style="margin-top:12px"><button id="tRaid">Тест: тривога</button><button id="tYel">Тест: загроза</button><button id="tClear">Тест: відбій</button></div>
</section>

<section><h2>Графік відключень</h2>
<label for="outq">Підчерга</label>
<input type="text" id="outq" maxlength="5" placeholder="3.1" style="max-width:6em">
<div class="hint">Своя черга — на <a href="https://cherkasyoblenergo.com/off" target="_blank">cherkasyoblenergo.com/off</a> за адресою. Порожньо — не показувати. У рядку статусу: зелена лампочка й час — світло є, вимкнуть о…; червона — світла немає, увімкнуть о… Графік оновлюється раз на 10 хв.</div>
</section>

<section><h2>Світло в Telegram</h2>
<label class="check"><input type="checkbox" id="tgOn"> Писати, коли світло зникає і зʼявляється</label>
<label for="tgtok">Токен бота</label>
<input type="text" id="tgtok" autocomplete="off" spellcheck="false">
<div class="hint" id="tgtokh"></div>
<label for="tgchat">Chat ID</label>
<input type="text" id="tgchat" autocomplete="off" spellcheck="false" placeholder="напр. 123456789 або кілька через кому: 123456789, 987654321">
<div class="hint">Бота створює <a href="https://t.me/BotFather" target="_blank">@BotFather</a>. Chat ID свого чату покаже, наприклад, <a href="https://t.me/userinfobot" target="_blank">@userinfobot</a>; для групи — додай туди бота. Кілька отримувачів (до 4) — через кому; кожен має спершу написати боту будь-що, інакше бот не зможе йому писати. Світло годинник бачить через дільник на GPIO5 (<span id="tgsense"></span>).</div>
<div class="row" style="margin-top:12px"><button id="tgTest">Надіслати тест</button><span class="hint" id="tgres"></span></div>
</section>

<section><h2>Вигляд</h2>
<label for="pal">Денна палітра</label>
<div class="row"><select id="pal"><option value="0">Пісок (світла)</option><option value="1">Мʼята (світла)</option><option value="2">Нічне море (темна)</option><option value="3">Ліс (темна)</option><option value="4">Випадкова — щодня нова</option><option value="5" id="myopt">Моя (збережена)</option></select></div>
<div class="row" style="margin-top:8px"><button id="reroll">Інша випадкова</button><button id="keep">Залишити цю</button></div>
<div class="hint">Вночі завжди темна. «Інша випадкова» — нові кольори просто зараз. «Залишити цю» — поточна випадкова стає постійною палітрою «Моя».</div>
</section>

<section><h2>WiFi</h2>
<div class="hint" id="wifiname" style="margin-top:0"></div>
<button id="wifireset" style="margin-top:10px">Змінити WiFi</button>
<div class="hint">Годинник забуде мережу, перезапуститься і створить свою мережу SmartClock-… для налаштування — як при першому ввімкненні.</div>
</section>

<section><h2>Оновлення прошивки</h2>
<label for="otaNew">Задати пароль для оновлень</label>
<input type="text" id="otaNew" autocomplete="off" spellcheck="false">
<div class="hint" id="otah"></div>
<label for="fw">Файл прошивки (.bin)</label>
<input type="file" id="fw" accept=".bin">
<label for="otaPass">Пароль (щоб оновити)</label>
<input type="password" id="otaPass">
<button id="upd" style="margin-top:10px">Оновити</button>
<progress id="updp" max="100" value="0" style="width:100%;margin-top:10px;display:none"></progress>
<div class="hint">Файл після збірки в PlatformIO: <code>.pio/build/esp32-c3-devkitm-1/firmware.bin</code>. Налаштування при оновленні зберігаються.</div>
</section>

<section><h2>Прогноз</h2>
<label for="fcs">Крок прогнозу по годинах</label>
<select id="fcs"><option value="1">1 година</option><option value="2">2 години</option><option value="3">3 години</option></select>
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
  $('pop').value=s.popMin;$('pal').value=s.dayPalette;$('fcs').value=s.forecastStep;
  $('otaNew').value='';$('otaNew').placeholder=s.hasOtaPass?'збережено (залиш порожнім, щоб не міняти)':'задай пароль';
  $('otah').textContent=s.hasOtaPass?'Пароль задано — оновлення по WiFi увімкнено.':'Пароль не задано — оновлення по WiFi вимкнено.';
  $('alOn').checked=s.alertsOn;$('uid').value=s.locUid;$('raUid').value=s.raionUid;$('obUid').value=s.oblastUid;$('lname').value=s.locName;$('alNight').checked=s.alertSoundNight;$('ledOn').checked=s.ledOn;
  $('src').value=s.alertSource;srcShow();
  $('outq').value=s.outQueue;
  $('tgOn').checked=s.tgOn;$('tgchat').value=s.tgChat;
  $('tgtok').value='';$('tgtok').placeholder=s.hasTgToken?'збережено (залиш порожнім, щоб не міняти)':'встав токен';
  $('tgtokh').textContent=s.hasTgToken?'Токен збережено на годиннику.':'Токен ще не задано.';
  $('tgsense').textContent=s.usbSense?'під\u2019єднано':'не під\u2019єднано — сповіщення не працюватимуть';
  $('uatok').value='';$('uatok').placeholder=s.hasUaToken?'збережено (залиш порожнім, щоб не міняти)':'встав ключ';
  $('uatokh').textContent=s.hasUaToken?'Ключ збережено на годиннику. Щоб замінити — встав новий.':'Ключ ще не задано.';
  $('tok').value='';$('tok').placeholder=s.hasToken?'збережено (залиш порожнім, щоб не міняти)':'встав токен';
  $('tokh').textContent=s.hasToken?'Токен збережено на годиннику. Щоб замінити — встав новий.':'Токен ще не задано — без нього тривоги не працюють.';
}
function srcShow(){const ua=$('src').value=='1';$('srcIn').hidden=ua;$('srcUa').hidden=!ua;}
$('src').onchange=srcShow;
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
$('tgTest').onclick=async()=>{$('tgres').textContent='…';const r=await fetch('/api/tgtest',{method:'POST'});$('tgres').textContent=r.ok?'надіслано':'не вийшло — збережи токен і Chat ID та перевір їх';};
$('tRaid').onclick=()=>fetch('/api/alerttest?kind=2',{method:'POST'});
$('tYel').onclick=()=>fetch('/api/alerttest?kind=1',{method:'POST'});
$('tClear').onclick=()=>fetch('/api/alerttest?kind=0',{method:'POST'});
$('keep').onclick=async()=>{const r=await fetch('/api/keep',{method:'POST'});msg(r.ok?'Палітру збережено як «Моя» ✓':'Помилка');load();};
$('reroll').onclick=async()=>{$('pal').value=4;await fetch('/api/reroll',{method:'POST'});msg('Нові випадкові кольори ✓');};
$('wifireset').onclick=async()=>{if(!confirm('Забути WiFi і перейти в режим налаштування?'))return;
  await fetch('/api/wifireset',{method:'POST'});msg('Годинник перезапускається в режим налаштування WiFi…');};
$('upd').onclick=()=>{
  const f=$('fw').files[0];if(!f){msg('Вибери файл прошивки');return;}
  const fd=new FormData();fd.append('fw',f);
  const x=new XMLHttpRequest();
  x.open('POST','/api/update?pass='+encodeURIComponent($('otaPass').value));
  $('updp').style.display='block';
  x.upload.onprogress=e=>{if(e.lengthComputable)$('updp').value=Math.round(e.loaded/e.total*100);};
  x.onload=()=>msg(x.status===200?'Оновлено ✓ Годинник перезапускається — онови сторінку за пів хвилини':(x.status===401?'Неправильний пароль для оновлень':'Помилка оновлення: '+x.responseText));
  x.onerror=()=>msg('Звʼязок перервався під час оновлення');
  x.send(fd);msg('Завантажую…');
};
$('test').onclick=()=>fetch('/api/chime?vol='+$('vol').value,{method:'POST'});
$('save').onclick=async()=>{
  const r7=f=>[0,1,2,3,4,5,6].map(f);
  const body={city:loc.city,lat:loc.lat,lon:loc.lon,
    nightUntil:r7(i=>+$('u'+i).value),nightFrom:r7(i=>+$('f'+i).value),chimeDays:r7(i=>$('c'+i).checked),
    chimeVolume:+$('vol').value,popMin:+$('pop').value,dayPalette:+$('pal').value,forecastStep:+$('fcs').value,
    alertsOn:$('alOn').checked,locUid:+$('uid').value,raionUid:+$('raUid').value,oblastUid:+$('obUid').value,locName:$('lname').value.trim(),alertSoundNight:$('alNight').checked,ledOn:$('ledOn').checked,alertSource:+$('src').value,outQueue:$('outq').value.trim(),tgOn:$('tgOn').checked,tgChat:$('tgchat').value.trim()};
  const tt=$('tgtok').value.trim();if(tt)body.tgToken=tt;
  const t=$('tok').value.trim();if(t)body.alertToken=t;
  const ut=$('uatok').value.trim();if(ut)body.uaToken=ut;
  const op=$('otaNew').value.trim();if(op)body.otaPass=op;
  const r=await fetch('/api/settings',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)});
  msg(r.ok?'Збережено ✓':'Помилка збереження');
  if(r.ok)load();
};
async function stat(){try{const s=await (await fetch('/api/status')).json();
  $('wifiname').textContent='Підключено до мережі «'+s.ssid+'»';
  $('stat').textContent='Режим: '+(s.night?'нічний':'денний')+' · Батарея: '+(s.batPresent?(s.batCharge==1?'заряджається':s.batCharge==2?'заряджена':s.batVolts.toFixed(2)+' В · ≈'+s.batPercent+'%'):'не підключена')+(s.usbSense?' · Світло: '+s.power:'')+' · WiFi '+s.rssi+' dBm';}catch(e){}}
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
  d["forecastStep"] = settings.forecastStep;
  d["hasMyPalette"] = settings.hasMyPalette;
  d["alertsOn"] = settings.alertsOn;
  d["locUid"] = settings.locUid;
  d["raionUid"] = settings.raionUid;
  d["oblastUid"] = settings.oblastUid;
  d["locName"] = settings.locName;
  d["alertSoundNight"] = settings.alertSoundNight;
  d["ledOn"] = settings.ledOn;
  d["hasToken"] = settings.alertToken[0] != 0;   // сам токен назад не віддаємо
  d["alertSource"] = settings.alertSource;
  d["hasUaToken"] = settings.uaToken[0] != 0;
  d["outQueue"] = settings.outQueue;
  d["tgOn"] = settings.tgOn;
  d["tgChat"] = settings.tgChat;
  d["hasTgToken"] = settings.tgToken[0] != 0;   // сам токен назад не віддаємо
  d["usbSense"] = usbSenseWired();
  d["hasOtaPass"] = settings.otaPass[0] != 0;   // і пароль теж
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
  int newStep = constrain(d["forecastStep"] | settings.forecastStep, 1, 3);
  if (newStep != settings.forecastStep) locationChanged = true;   // треба заново взяти прогноз
  settings.forecastStep = newStep;
  if (settings.dayPalette == 5 && !settings.hasMyPalette) settings.dayPalette = 2;
  settings.alertsOn    = d["alertsOn"] | settings.alertsOn;
  settings.locUid      = max(1, (int)(d["locUid"] | settings.locUid));
  settings.raionUid    = max(0, (int)(d["raionUid"] | settings.raionUid));
  settings.oblastUid   = max(0, (int)(d["oblastUid"] | settings.oblastUid));
  strlcpy(settings.locName, d["locName"] | settings.locName, sizeof(settings.locName));
  settings.alertSoundNight = d["alertSoundNight"] | settings.alertSoundNight;
  settings.ledOn       = d["ledOn"] | settings.ledOn;
  if (d["otaPass"].is<const char*>())
    strlcpy(settings.otaPass, d["otaPass"].as<const char*>(), sizeof(settings.otaPass));
  if (d["alertToken"].is<const char*>())
    strlcpy(settings.alertToken, d["alertToken"].as<const char*>(), sizeof(settings.alertToken));
  settings.alertSource = constrain(d["alertSource"] | settings.alertSource, 0, 1);
  if (d["outQueue"].is<const char*>()) {
    String q = d["outQueue"].as<const char*>();
    q.trim();
    q.replace(",", ".");
    if (q != settings.outQueue) { strlcpy(settings.outQueue, q.c_str(), sizeof(settings.outQueue)); outageReset(); }
  }
  settings.tgOn = d["tgOn"] | settings.tgOn;
  if (d["tgChat"].is<const char*>()) strlcpy(settings.tgChat, d["tgChat"].as<const char*>(), sizeof(settings.tgChat));
  if (d["tgToken"].is<const char*>()) strlcpy(settings.tgToken, d["tgToken"].as<const char*>(), sizeof(settings.tgToken));
  if (d["uaToken"].is<const char*>())
    strlcpy(settings.uaToken, d["uaToken"].as<const char*>(), sizeof(settings.uaToken));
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
  d["batCharge"]  = (int)batteryCharge();   // 0 — ні, 1 — заряджається, 2 — заряджена
  d["usbSense"]   = usbSenseWired();
  d["power"]      = powerStateText();
  d["rssi"]       = WiFi.RSSI();
  d["ssid"]       = WiFi.SSID();
  d["night"]      = nightMode;
  String out;
  serializeJson(d, out);
  server.send(200, "application/json", out);
}

static void handleWifiReset() {
  server.send(200, "application/json", "{\"ok\":true}");
  delay(300);
  wifiCredsClear();
  ESP.restart();
}

// ---------- Оновлення прошивки файлом зі сторінки ----------
static bool updAuthorized = false;
static String updError;

static void handleUpdateUpload() {
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    updError = "";
    updAuthorized = settings.otaPass[0] && server.arg("pass") == settings.otaPass;
    if (!updAuthorized) return;
    Serial.printf("Оновлення: %s\n", up.filename.c_str());
    otaScreenStart();
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) updError = Update.errorString();
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!updAuthorized || updError.length()) return;
    if (Update.write(up.buf, up.currentSize) != up.currentSize) updError = Update.errorString();
    else if (up.totalSize) otaScreenProgress(min(99, (int)(Update.progress() * 100 / max((size_t)1, (size_t)server.header("Content-Length").toInt()))));
  } else if (up.status == UPLOAD_FILE_END) {
    if (!updAuthorized) return;
    if (!updError.length() && !Update.end(true)) updError = Update.errorString();
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    updError = "перервано";
  }
}

static void handleUpdateDone() {
  if (!updAuthorized) { server.send(401, "text/plain", "wrong password"); return; }
  if (updError.length()) {
    otaScreenEnd(false, updError.c_str());
    server.send(500, "text/plain", updError);
    return;
  }
  server.send(200, "text/plain", "ok");
  otaScreenEnd(true, "");
  delay(1000);
  ESP.restart();
}

// ================= Режим першого налаштування =================

static const char PORTAL_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="uk"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Годинник — підключення до WiFi</title>
<style>
body{margin:0;font-family:system-ui,sans-serif;background:#f4f4f2;color:#1e2227}
main{max-width:440px;margin:0 auto;padding:20px 16px 40px}
h1{font-size:21px;margin:4px 0 6px}
p{color:#4a4f57;font-size:15px;margin:0 0 14px}
section{background:#fff;border-radius:12px;padding:16px;margin-bottom:12px}
label{display:block;font-size:14px;margin:10px 0 4px;color:#4a4f57}
input,button{font:inherit;font-size:16px}
input[type=text],input[type=password]{width:100%;box-sizing:border-box;padding:10px;border:1px solid #cfd2d6;border-radius:8px}
button{padding:10px 14px;border:0;border-radius:8px;background:#e4e6e9;color:#1e2227;cursor:pointer}
button.main{background:#1e2227;color:#fff;width:100%;padding:12px;margin-top:14px}
#nets button{display:flex;justify-content:space-between;width:100%;margin-top:6px;background:#f0f1f3;text-align:left}
#nets small{color:#5e636b}
.check{display:flex;gap:8px;align-items:center;font-size:14px;margin-top:8px}
#msg{margin-top:14px;font-size:15px;line-height:1.4}
</style></head><body><main>
<h1>Підключення годинника до WiFi</h1>
<p>Вибери свою домашню мережу і введи пароль. Годинник працює лише з мережами 2,4 ГГц.</p>
<section>
<div style="display:flex;justify-content:space-between;align-items:center"><b>Мережі поруч</b><button id="rescan">Оновити</button></div>
<div id="nets">Шукаю мережі…</div>
<label for="ssid">Назва мережі</label><input type="text" id="ssid" autocomplete="off">
<label for="pass">Пароль</label><input type="password" id="pass">
<label class="check"><input type="checkbox" id="show"> Показати пароль</label>
<button class="main" id="go">Підключити</button>
<div id="msg"></div>
</section>
</main><script>
const $=id=>document.getElementById(id);
$('show').onchange=()=>$('pass').type=$('show').checked?'text':'password';
async function scan(refresh){
  $('nets').textContent='Шукаю мережі…';
  try{
    const list=await (await fetch('/api/scan'+(refresh?'?refresh=1':''))).json();
    $('nets').textContent=list.length?'':'Мереж не знайдено';
    for(const n of list){
      const b=document.createElement('button');
      b.innerHTML='<span></span><small></small>';
      b.firstChild.textContent=n.ssid+(n.open?'':' 🔒');
      b.lastChild.textContent=n.rssi>-60?'сильний':n.rssi>-72?'середній':'слабкий';
      b.onclick=()=>{$('ssid').value=n.ssid;$('pass').focus();};
      $('nets').appendChild(b);
    }
  }catch(e){$('nets').textContent='Не вдалося отримати список';}
}
$('rescan').onclick=()=>scan(true);
async function poll(){
  try{
    const s=(await (await fetch('/api/wifistatus')).json()).status;
    if(s==='connecting'){setTimeout(poll,1000);return;}
    if(s.startsWith('ok:')){const ip=s.slice(3);
      $('msg').innerHTML='<b>Готово!</b> Годинник підключився і зараз перезапуститься.<br><br>Підключи телефон назад до своєї мережі і відкрий <b>http://'+ip+'</b> — там налаштовуються місто, тривоги та розклад. Ця адреса також буде на екрані годинника.';return;}
    if(s==='fail'){$('msg').textContent='Не вдалося підключитися. Перевір назву мережі та пароль і спробуй ще раз.';$('go').disabled=false;return;}
    setTimeout(poll,1000);
  }catch(e){
    $('msg').textContent='Звʼязок із годинником перервався — так буває під час підключення. Подивись на екран годинника: якщо там адреса, усе вдалося.';
  }
}
$('go').onclick=async()=>{
  const ssid=$('ssid').value.trim();if(!ssid){$('msg').textContent='Вибери або введи назву мережі';return;}
  $('go').disabled=true;$('msg').textContent='Підключаюсь… це може зайняти до 20 секунд.';
  await fetch('/api/wifi',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({ssid,pass:$('pass').value})});
  setTimeout(poll,1500);
};
scan(false);
</script></body></html>)HTML";

static String scanJson;
static String pendingSsid, pendingPass;
static bool pending = false;
static String portalStatus = "idle";

static void doScan() {
  int n = WiFi.scanNetworks();
  JsonDocument d;
  JsonArray arr = d.to<JsonArray>();
  for (int i = 0; i < n; i++) {
    String ssid = WiFi.SSID(i);
    if (ssid.isEmpty()) continue;
    bool dup = false;   // одна мережа може бути видна кілька разів — лишаємо найсильнішу
    for (JsonObject o : arr) if (o["ssid"] == ssid) { dup = true; if (WiFi.RSSI(i) > (int)o["rssi"]) o["rssi"] = WiFi.RSSI(i); }
    if (dup) continue;
    JsonObject o = arr.add<JsonObject>();
    o["ssid"] = ssid;
    o["rssi"] = WiFi.RSSI(i);
    o["open"] = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
  }
  WiFi.scanDelete();
  scanJson = "";
  serializeJson(d, scanJson);
}

static void redirectToPortal() {
  server.sendHeader("Location", "http://192.168.4.1/", true);
  server.send(302, "text/plain", "");
}

void webBeginPortal() {
  portalMode = true;
  doScan();
  dns.start(53, "*", WiFi.softAPIP());   // будь-яка адреса веде на годинник — так телефон сам відкриває сторінку
  server.on("/", HTTP_GET, [] { server.send_P(200, "text/html; charset=utf-8", PORTAL_PAGE); });
  server.on("/api/scan", HTTP_GET, [] {
    if (server.hasArg("refresh")) doScan();
    server.send(200, "application/json", scanJson);
  });
  server.on("/api/wifi", HTTP_POST, [] {
    JsonDocument d;
    if (deserializeJson(d, server.arg("plain"))) { server.send(400, "text/plain", "bad json"); return; }
    pendingSsid = d["ssid"] | "";
    pendingPass = d["pass"] | "";
    pending = pendingSsid.length() > 0;
    portalStatus = pending ? "connecting" : "fail";
    server.send(200, "application/json", "{\"ok\":true}");
  });
  server.on("/api/wifistatus", HTTP_GET, [] {
    server.send(200, "application/json", "{\"status\":\"" + portalStatus + "\"}");
  });
  server.onNotFound(redirectToPortal);   // перевірки "чи є інтернет" від телефонів теж сюди
  server.begin();
}

bool webPortalSubmitted(String& ssid, String& pass) {
  if (!pending) return false;
  pending = false;
  ssid = pendingSsid;
  pass = pendingPass;
  return true;
}

void webSetPortalStatus(const String& status) { portalStatus = status; }

// ================= Звичайний режим =================

void webBegin() {
  server.on("/", HTTP_GET, handlePage);
  server.on("/api/settings", HTTP_GET, handleGet);
  server.on("/api/settings", HTTP_POST, handlePost);
  server.on("/api/chime", HTTP_POST, handleChime);
  server.on("/api/alerttest", HTTP_POST, handleAlertTest);
  server.on("/api/tgtest", HTTP_POST, [] {
    bool ok = settings.tgChat[0] &&
              tgSendAll(settings.tgToken, settings.tgChat, "✅ Годинник на звʼязку. Світло зараз: " + String(powerStateText())) == 0;
    server.send(ok ? 200 : 500, "text/plain", ok ? "ok" : "fail");
  });
  server.on("/api/reroll", HTTP_POST, handleReroll);
  server.on("/api/keep", HTTP_POST, handleKeep);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/wifireset", HTTP_POST, handleWifiReset);
  server.on("/api/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  const char* hdrs[] = {"Content-Length"};
  server.collectHeaders(hdrs, 1);
  server.onNotFound([] { server.send(404, "text/plain", "not found"); });
  server.begin();
  if (MDNS.begin("smartclock")) {
    MDNS.addService("http", "tcp", 80);
    if (settings.otaPass[0]) MDNS.enableArduino(3232, true);   // щоб PlatformIO бачив годинник як ціль оновлення
  }
  Serial.printf("Налаштування: http://smartclock.local або http://%s\n",
                WiFi.localIP().toString().c_str());
}

void webLoop() {
  if (portalMode) dns.processNextRequest();
  server.handleClient();
}
