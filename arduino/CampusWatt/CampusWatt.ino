#include <Adafruit_GFX.h>
#include <Adafruit_INA219.h>
#include <Adafruit_SSD1306.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <Wire.h>
#include <math.h>
#include <sys/time.h>
#include <time.h>

// CampusWatt: one low-voltage classroom room, ESP32 DevKit V1 / ESP-WROOM-32.
// Install Arduino libraries: Adafruit GFX, Adafruit SSD1306, Adafruit INA219.

constexpr uint8_t PIN_I2C_SDA = 21;
constexpr uint8_t PIN_I2C_SCL = 22;
constexpr uint8_t PIN_PIR = 27;
constexpr uint8_t PIN_LDR_AO = 34;
constexpr uint8_t PIN_LDR_DO = 35;  // Optional input-only comparator output.
constexpr uint8_t PIN_RELAY = 25;
constexpr uint8_t PIN_FAN_MOSFET = 26;

constexpr char AP_SSID[] = "CampusWatt-Classroom";
constexpr char AP_PASSWORD[] = "CampusWatt1"; // Change this before sharing the prototype.
const IPAddress AP_IP(192, 168, 4, 1);
const IPAddress AP_MASK(255, 255, 255, 0);

constexpr unsigned long VACANCY_DELAY_MS = 8000;
constexpr unsigned long SENSOR_INTERVAL_MS = 500;
constexpr unsigned long SAVE_INTERVAL_MS = 60000;
constexpr unsigned long ALERT_CLEAR_DELAY_MS = 10000;
constexpr size_t HISTORY_DAYS = 7;
constexpr int OLED_WIDTH = 128;
constexpr int OLED_HEIGHT = 64;
constexpr bool RELAY_ACTIVE_LOW_DEFAULT = true; // Change to false for active-high relay boards.
constexpr bool FAN_ACTIVE_LOW_DEFAULT = false;  // Most MOSFET driver inputs are active-high.

struct DayRecord {
  int32_t dayKey; // Local day number supplied by a connected phone/browser.
  float wattHours;
};

Adafruit_SSD1306 display(OLED_WIDTH, OLED_HEIGHT, &Wire, -1);
Adafruit_INA219 ina219;
DNSServer dnsServer;
WebServer server(80);
Preferences preferences;

bool oledAvailable = false;
bool ina219Available = false;
bool clockSynced = false;
bool hasSeenMotion = false;
bool roomOccupied = false;
bool roomDark = false;
bool lightOutput = false;
bool fanOutput = false;
bool manualMode = false;
bool manualLight = false;
bool manualFan = false;
bool alertActive = false;
bool alertLatched = false;
bool ldrDarkIsLow = false; // This module reads higher in darkness, based on the observed behavior.
bool relayActiveLow = RELAY_ACTIVE_LOW_DEFAULT;
bool fanActiveLow = FAN_ACTIVE_LOW_DEFAULT;

uint8_t overLimitSamples = 0;
int ldrRaw = 0;
int ldrDigital = 0;
int ldrDarkThreshold = 2200;
int timezoneOffsetMinutes = 0;
int32_t activeDayKey = INT32_MIN;
unsigned long lastMotionMs = 0;
unsigned long lastSensorMs = 0;
unsigned long lastSaveMs = 0;
unsigned long underLimitSinceMs = 0;
unsigned long lastOledMs = 0;
float busVoltageV = 0.0f;
float currentMa = 0.0f;
float powerW = 0.0f;
float totalEnergyWh = 0.0f;
float unsyncedEnergyWh = 0.0f;
float tariffRsPerKwh = 8.0f;
float alertPowerLimitW = 25.0f;
float alertCurrentLimitA = 2.5f;
char roomName[25] = "Classroom 1";
char alertText[72] = "No abnormal usage detected";
DayRecord history[HISTORY_DAYS];

void runAutomation(unsigned long now);

static const char DASHBOARD_HTML[] PROGMEM = R"CWHTML(
<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><meta name="theme-color" content="#0b1324"><title>CampusWatt</title>
<style>
:root{color-scheme:dark;--bg:#0b1324;--card:#151f33;--muted:#aab7ca;--line:#2b3850;--mint:#4de0bd;--blue:#7bb7ff;--red:#ff7272;--gold:#ffd36b}*{box-sizing:border-box}body{margin:0;background:radial-gradient(ellipse at 50% -10%,#1b3450,var(--bg) 55%);color:#eef5ff;font:16px system-ui,Segoe UI,Arial,sans-serif}main{max-width:1040px;margin:auto;padding:22px}.head{display:flex;justify-content:space-between;align-items:center;gap:10px;flex-wrap:wrap}.brand{font-size:25px;font-weight:800;letter-spacing:.2px}.sub,.muted{color:var(--muted);font-size:13px}.pill{border:1px solid var(--line);border-radius:99px;padding:7px 12px;color:var(--mint);font-size:13px}.grid{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:12px;margin:18px 0}.card{background:linear-gradient(145deg,#19253b,#121b2c);border:1px solid var(--line);border-radius:16px;padding:16px;box-shadow:0 8px 20px #03081255}.label{color:var(--muted);font-size:13px}.value{font-size:25px;font-weight:750;margin-top:7px}.small{font-size:13px;color:var(--muted);margin-top:5px}.ok{color:var(--mint)}.warn{color:var(--gold)}.bad{color:var(--red)}h2{font-size:17px;margin:0 0 12px}.wide{grid-column:span 2}.alert{display:none;border-color:#843e48;color:#ffd6d6;background:#351d2b}.controls{display:grid;grid-template-columns:repeat(4,1fr);gap:8px}.controls button,button{border:1px solid #3b506e;background:#1d2d46;color:#eef5ff;border-radius:10px;padding:10px 12px;font-weight:650;cursor:pointer}.controls button:hover,button:hover{border-color:var(--mint)}button.active{background:#134b45;border-color:var(--mint);color:#b8fff0}label{display:block;font-size:13px;color:var(--muted);margin:10px 0 5px}input,select{width:100%;background:#0e1727;color:#eef5ff;border:1px solid #3b506e;border-radius:9px;padding:10px;font:inherit}form .formgrid{display:grid;grid-template-columns:repeat(2,1fr);gap:10px}.records{width:100%;border-collapse:collapse}.records td,.records th{text-align:left;border-bottom:1px solid var(--line);padding:8px 4px;font-size:14px}.records th{color:var(--muted);font-weight:500}.meter{height:9px;border-radius:9px;background:#26354c;overflow:hidden}.meter i{display:block;height:100%;background:linear-gradient(90deg,var(--mint),var(--blue));width:0}.footer{margin:18px 2px;color:var(--muted);font-size:12px;line-height:1.5}.actions{display:flex;gap:8px;flex-wrap:wrap;margin-top:12px}@media(max-width:760px){main{padding:14px}.grid{grid-template-columns:repeat(2,minmax(0,1fr))}.wide{grid-column:span 2}.controls{grid-template-columns:repeat(2,1fr)}}@media(max-width:400px){.grid{gap:8px}.card{padding:12px}.value{font-size:21px}}
</style></head><body><main>
<header class="head"><div><div class="brand">⚡ CampusWatt</div><div class="sub" id="roomHead">Single-room energy monitor</div></div><div class="pill" id="net">ESP32 local dashboard</div></header>
<section class="grid">
<article class="card"><div class="label">Room occupancy</div><div class="value" id="occupied">—</div><div class="small" id="pir">PIR waiting</div></article>
<article class="card"><div class="label">Brightness</div><div class="value" id="brightness">—</div><div class="small">LDR AO <span id="ldr">—</span> · D0 <span id="ldrd">—</span></div></article>
<article class="card"><div class="label">Live power</div><div class="value" id="power">—</div><div class="small"><span id="voltage">—</span> V · <span id="current">—</span> A</div></article>
<article class="card"><div class="label">Today's energy</div><div class="value"><span id="today">—</span> Wh</div><div class="small">Estimated cost ₹<span id="cost">—</span></div></article>
<article class="card alert wide" id="alert"><h2>⚠ Abnormal usage alert</h2><div id="alertText">—</div></article>
<article class="card wide"><h2>Loads &amp; control</h2><div class="small">Light relay: <b id="light">—</b> &nbsp; Fan MOSFET: <b id="fan">—</b></div><div class="small">Control mode: <b id="mode">—</b> · Connected devices: <b id="clients">—</b></div><div class="controls" style="margin-top:12px"><button id="autoBtn" onclick="control('auto')">AUTO</button><button onclick="control('light',1)">Light ON</button><button onclick="control('light',0)">Light OFF</button><button onclick="control('fan',1)">Fan ON</button><button onclick="control('fan',0)">Fan OFF</button></div><div class="small" style="margin-top:10px">AUTO uses PIR and LDR locally. Manual settings stay active until AUTO is selected.</div></article>
<article class="card wide"><h2>Room-wise energy record · last 7 days</h2><table class="records"><thead><tr><th>Day</th><th>Energy</th><th>Estimated cost</th></tr></thead><tbody id="records"></tbody></table><div class="small">Energy accumulates from the INA219. A phone sets the room's local date when it opens this dashboard.</div></article>
<article class="card wide"><h2>Room &amp; alert settings</h2><form id="settings"><div class="formgrid"><div><label for="room">Room name</label><input id="roomInput" name="room" maxlength="24" value="Classroom 1"></div><div><label for="rate">Electricity rate (₹ / kWh)</label><input id="rate" name="rate" type="number" min="0" max="10000" step="0.01" value="8"></div><div><label for="threshold">LDR dark threshold (0–4095)</label><input id="threshold" name="threshold" type="number" min="0" max="4095" value="2200"></div><div><label for="direction">LDR reading in darkness</label><select id="direction" name="darkLow"><option value="0">AO is higher when dark</option><option value="1">AO is lower when dark</option></select></div><div><label for="relayLow">Relay turns on with</label><select id="relayLow" name="relayLow"><option value="1">LOW input</option><option value="0">HIGH input</option></select></div><div><label for="fanLow">Fan driver turns on with</label><select id="fanLow" name="fanLow"><option value="0">HIGH input</option><option value="1">LOW input</option></select></div><div><label for="alertW">High power alert (W)</label><input id="alertW" name="alertW" type="number" min="0.1" max="1000" step="0.1" value="25"></div><div><label for="alertA">High current alert (A)</label><input id="alertA" name="alertA" type="number" min="0.01" max="10" step="0.01" value="2.5"></div></div><div class="actions"><button type="submit">Save settings</button><button type="button" onclick="clearAlert()">Acknowledge alert</button></div></form></article>
<article class="card wide"><h2>Meter &amp; automation status</h2><div class="small" id="meterStatus">Checking INA219…</div><div class="meter" style="margin:12px 0"><i id="meterBar"></i></div><div class="small">Automation runs on the ESP32 and does not need Wi‑Fi or a connected phone. This access point hosts the dashboard locally and has no internet connection.</div></article>
</section><div class="footer">CampusWatt · ESP32-hosted page at http://192.168.4.1 · Low-voltage prototype only. Sensor inputs must stay at or below 3.3 V. Do not connect this classroom prototype to mains electricity.</div></main>
<script>
const $=id=>document.getElementById(id);let first=true,refreshing=false;
async function control(kind,val){try{let q=kind==='auto'?'mode=auto':`mode=manual&${kind}=${val}`;let r=await fetch('/api/control?'+q,{cache:'no-store'});if(!r.ok)throw new Error('control');await refresh()}catch(e){$('net').textContent='Control failed; reconnect to ESP32 Wi-Fi'}}
async function clearAlert(){await fetch('/api/ack',{method:'POST'});await refresh()}
async function syncClock(){try{await fetch('/api/time?epoch='+Math.floor(Date.now()/1000)+'&tz='+new Date().getTimezoneOffset(),{method:'POST'})}catch(e){}}
function dayLabel(k){if(k===null)return 'Session';let d=new Date((k*86400000)+(new Date().getTimezoneOffset()*60000));return d.toLocaleDateString(undefined,{month:'short',day:'numeric'})}
async function refresh(){if(refreshing)return;refreshing=true;try{let r=await fetch('/api/state',{cache:'no-store'});if(!r.ok)throw new Error('state');let s=await r.json();$('roomHead').textContent=s.room+' · single-room monitor';$('net').textContent='AP clients: '+s.clients;$('occupied').textContent=s.occupied?'OCCUPIED':'VACANT';$('occupied').className='value '+(s.occupied?'ok':'');$('pir').textContent='PIR '+(s.motion?'detecting motion':'clear')+' · auto off delay 8 s';$('brightness').textContent=s.dark?'DARK':'BRIGHT';$('brightness').className='value '+(s.dark?'warn':'');$('ldr').textContent=s.ldr;$('ldrd').textContent=s.ldrd;$('power').textContent=s.meter?' '+s.power.toFixed(2)+' W':'—';$('voltage').textContent=s.meter?s.voltage.toFixed(2):'—';$('current').textContent=s.meter?s.current.toFixed(3):'—';$('today').textContent=s.todayWh.toFixed(4);$('cost').textContent=s.cost.toFixed(6);$('light').textContent=s.light?'ON':'OFF';$('light').className=s.light?'ok':'muted';$('fan').textContent=s.fan?'ON':'OFF';$('fan').className=s.fan?'ok':'muted';$('mode').textContent=s.manual?'MANUAL':'AUTO';$('autoBtn').classList.toggle('active',!s.manual);$('clients').textContent=s.clients;$('meterStatus').textContent=s.meter?'INA219 detected · energy total '+s.totalWh.toFixed(4)+' Wh · tariff ₹'+s.rate.toFixed(2)+'/kWh':'INA219 not detected; sensor automation is still running, but energy and cost cannot be measured.';$('meterBar').style.width=Math.min(100,(s.power/Math.max(1,s.alertW))*100)+'%';$('alert').style.display=s.alert?'block':'none';$('alertText').textContent=s.alertText;
let rows='';for(let i=s.days.length-1;i>=0;i--){let d=s.days[i];rows+=`<tr><td>${dayLabel(d.key)}</td><td>${d.wh.toFixed(4)} Wh</td><td>₹${(d.wh*s.rate/1000).toFixed(6)}</td></tr>`}$('records').innerHTML=rows||'<tr><td colspan="3">No daily readings recorded yet</td></tr>';
if(first){$('roomInput').value=s.room;$('rate').value=s.rate;$('threshold').value=s.threshold;$('direction').value=s.darkLow?'1':'0';$('relayLow').value=s.relayLow?'1':'0';$('fanLow').value=s.fanLow?'1':'0';$('alertW').value=s.alertW;$('alertA').value=s.alertA;first=false}
}catch(e){$('net').textContent='Dashboard connection lost; reconnect to ESP32 Wi-Fi'}finally{refreshing=false}}
$('settings').addEventListener('submit',async e=>{e.preventDefault();let p=new URLSearchParams(new FormData(e.target));await fetch('/api/settings?'+p.toString(),{method:'POST'});first=true;await refresh()});
syncClock();setInterval(syncClock,60000);refresh();setInterval(refresh,3000);
</script></body></html>
)CWHTML";

void setRelay(bool on) {
  digitalWrite(PIN_RELAY, (on == relayActiveLow) ? LOW : HIGH);
}

bool isDark(int value) {
  return ldrDarkIsLow ? value < ldrDarkThreshold : value > ldrDarkThreshold;
}

int32_t localDayKey(time_t epoch) {
  return static_cast<int32_t>((epoch - timezoneOffsetMinutes * 60L) / 86400L);
}

int findDay(int32_t key) {
  for (size_t i = 0; i < HISTORY_DAYS; ++i) {
    if (history[i].dayKey == key) return static_cast<int>(i);
  }
  return -1;
}

int ensureDay(int32_t key) {
  int slot = findDay(key);
  if (slot >= 0) return slot;
  for (size_t i = 0; i < HISTORY_DAYS; ++i) {
    if (history[i].dayKey == INT32_MIN) {
      history[i] = {key, 0.0f};
      return static_cast<int>(i);
    }
  }
  for (size_t i = 1; i < HISTORY_DAYS; ++i) history[i - 1] = history[i];
  history[HISTORY_DAYS - 1] = {key, 0.0f};
  return HISTORY_DAYS - 1;
}

float todayEnergyWh() {
  if (!clockSynced || activeDayKey == INT32_MIN) return unsyncedEnergyWh;
  int slot = findDay(activeDayKey);
  return slot >= 0 ? history[slot].wattHours : 0.0f;
}

void saveSettings() {
  preferences.putString("roomName", roomName);
  preferences.putFloat("rateRsKwh", tariffRsPerKwh);
  preferences.putInt("darkThreshold", ldrDarkThreshold);
  preferences.putBool("darkLowV2", ldrDarkIsLow);
  preferences.putBool("relayLow", relayActiveLow);
  preferences.putBool("fanLow", fanActiveLow);
  preferences.putFloat("alertPowerW", alertPowerLimitW);
  preferences.putFloat("alertCurrentA", alertCurrentLimitA);
}

void saveEnergy() {
  preferences.putBytes("records", history, sizeof(history));
  preferences.putFloat("totalWh", totalEnergyWh);
  preferences.putFloat("sessionWh", unsyncedEnergyWh);
  preferences.putInt("activeDay", activeDayKey);
  preferences.putInt("tzOffset", timezoneOffsetMinutes);
  time_t now = time(nullptr);
  if (now > 1700000000) preferences.putLong64("lastEpoch", static_cast<int64_t>(now));
}

void loadPersistentData() {
  preferences.begin("campuswatt", false);
  String savedRoom = preferences.getString("roomName", "Classroom 1");
  savedRoom.trim();
  if (savedRoom.length() > 0) strlcpy(roomName, savedRoom.c_str(), sizeof(roomName));
  tariffRsPerKwh = preferences.getFloat("rateRsKwh", 8.0f);
  ldrDarkThreshold = preferences.getInt("darkThreshold", 2200);
  // Ignore the older setting key so this board gets the corrected LDR direction.
  ldrDarkIsLow = preferences.getBool("darkLowV2", false);
  relayActiveLow = preferences.getBool("relayLow", RELAY_ACTIVE_LOW_DEFAULT);
  fanActiveLow = preferences.getBool("fanLow", FAN_ACTIVE_LOW_DEFAULT);
  alertPowerLimitW = preferences.getFloat("alertPowerW", 25.0f);
  alertCurrentLimitA = preferences.getFloat("alertCurrentA", 2.5f);
  totalEnergyWh = preferences.getFloat("totalWh", 0.0f);
  unsyncedEnergyWh = preferences.getFloat("sessionWh", 0.0f);
  activeDayKey = preferences.getInt("activeDay", INT32_MIN);
  timezoneOffsetMinutes = preferences.getInt("tzOffset", 0);

  for (size_t i = 0; i < HISTORY_DAYS; ++i) history[i] = {INT32_MIN, 0.0f};
  if (preferences.getBytesLength("records") == sizeof(history)) {
    preferences.getBytes("records", history, sizeof(history));
  }

  int64_t savedEpoch = preferences.getLong64("lastEpoch", 0);
  if (savedEpoch > 1700000000LL) {
    timeval tv = {static_cast<time_t>(savedEpoch), 0};
    settimeofday(&tv, nullptr);
    clockSynced = true;
  }
}

void syncClockFromBrowser() {
  if (!server.hasArg("epoch")) {
    server.send(400, "text/plain", "missing epoch");
    return;
  }
  long long epoch = server.arg("epoch").toInt();
  if (epoch < 1700000000LL || epoch > 2200000000LL) {
    server.send(400, "text/plain", "invalid epoch");
    return;
  }
  timezoneOffsetMinutes = constrain(server.arg("tz").toInt(), -840, 840);
  timeval tv = {static_cast<time_t>(epoch), 0};
  settimeofday(&tv, nullptr);
  clockSynced = true;
  int32_t newDay = localDayKey(static_cast<time_t>(epoch));
  if (activeDayKey == INT32_MIN) {
    activeDayKey = newDay;
    int slot = ensureDay(newDay);
    history[slot].wattHours += unsyncedEnergyWh;
    unsyncedEnergyWh = 0.0f;
  } else if (activeDayKey != newDay) {
    activeDayKey = newDay;
    ensureDay(newDay);
  }
  saveEnergy();
  server.send(204, "text/plain", "");
}

String jsonQuoted(const char *value) {
  String out = "\"";
  while (*value) {
    char c = *value++;
    if (c == '"' || c == '\\') out += '\\';
    if (c >= 32) out += c;
  }
  out += '"';
  return out;
}

void sendState() {
  time_t now = time(nullptr);
  String json = "{";
  json += "\"room\":" + jsonQuoted(roomName);
  json += ",\"clients\":" + String(WiFi.softAPgetStationNum());
  json += ",\"occupied\":" + String(roomOccupied ? "true" : "false");
  json += ",\"motion\":" + String(digitalRead(PIN_PIR) == HIGH ? "true" : "false");
  json += ",\"dark\":" + String(roomDark ? "true" : "false");
  json += ",\"ldr\":" + String(ldrRaw);
  json += ",\"ldrd\":" + String(ldrDigital);
  json += ",\"light\":" + String(lightOutput ? "true" : "false");
  json += ",\"fan\":" + String(fanOutput ? "true" : "false");
  json += ",\"manual\":" + String(manualMode ? "true" : "false");
  json += ",\"meter\":" + String(ina219Available ? "true" : "false");
  json += ",\"voltage\":" + String(busVoltageV, 3);
  json += ",\"current\":" + String(currentMa / 1000.0f, 4);
  json += ",\"power\":" + String(powerW, 3);
  json += ",\"todayWh\":" + String(todayEnergyWh(), 4);
  json += ",\"totalWh\":" + String(totalEnergyWh, 4);
  json += ",\"cost\":" + String(todayEnergyWh() * tariffRsPerKwh / 1000.0f, 6);
  json += ",\"rate\":" + String(tariffRsPerKwh, 2);
  json += ",\"threshold\":" + String(ldrDarkThreshold);
  json += ",\"darkLow\":" + String(ldrDarkIsLow ? "true" : "false");
  json += ",\"relayLow\":" + String(relayActiveLow ? "true" : "false");
  json += ",\"fanLow\":" + String(fanActiveLow ? "true" : "false");
  json += ",\"alertW\":" + String(alertPowerLimitW, 2);
  json += ",\"alertA\":" + String(alertCurrentLimitA, 2);
  json += ",\"alert\":" + String(alertActive ? "true" : "false");
  json += ",\"alertText\":" + jsonQuoted(alertText);
  json += ",\"days\":[";
  bool first = true;
  for (size_t i = 0; i < HISTORY_DAYS; ++i) {
    if (history[i].dayKey == INT32_MIN) continue;
    if (!first) json += ',';
    first = false;
    json += "{\"key\":" + String(history[i].dayKey);
    json += ",\"wh\":" + String(history[i].wattHours, 4) + "}";
  }
  if (!clockSynced && unsyncedEnergyWh > 0.0f) {
    if (!first) json += ',';
    json += "{\"key\":null,\"wh\":" + String(unsyncedEnergyWh, 4) + "}";
  }
  json += "]}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json);
}

void updateManualControl() {
  if (server.arg("mode") == "auto") {
    manualMode = false;
  } else {
    if (!manualMode) {
      // Preserve the other load's current automatic state when manual mode starts.
      manualLight = lightOutput;
      manualFan = fanOutput;
    }
    manualMode = true;
    if (server.hasArg("light")) manualLight = server.arg("light") == "1";
    if (server.hasArg("fan")) manualFan = server.arg("fan") == "1";
  }
  runAutomation(millis()); // Apply the selected mode and outputs immediately.
  server.send(204, "text/plain", "");
}

void updateSettings() {
  if (server.hasArg("room")) {
    String room = server.arg("room");
    room.trim();
    room.replace("<", "");
    room.replace(">", "");
    if (room.length() > 0) strlcpy(roomName, room.c_str(), sizeof(roomName));
  }
  if (server.hasArg("rate")) tariffRsPerKwh = constrain(server.arg("rate").toFloat(), 0.0f, 10000.0f);
  if (server.hasArg("threshold")) ldrDarkThreshold = constrain(server.arg("threshold").toInt(), 0, 4095);
  if (server.hasArg("darkLow")) ldrDarkIsLow = server.arg("darkLow") == "1";
  if (server.hasArg("relayLow")) relayActiveLow = server.arg("relayLow") == "1";
  if (server.hasArg("fanLow")) fanActiveLow = server.arg("fanLow") == "1";
  if (server.hasArg("alertW")) alertPowerLimitW = constrain(server.arg("alertW").toFloat(), 0.1f, 1000.0f);
  if (server.hasArg("alertA")) alertCurrentLimitA = constrain(server.arg("alertA").toFloat(), 0.01f, 10.0f);
  saveSettings();
  server.send(204, "text/plain", "");
}

void acknowledgeAlert() {
  alertLatched = false;
  alertActive = false;
  strlcpy(alertText, "Alert acknowledged", sizeof(alertText));
  server.send(204, "text/plain", "");
}

void redirectToDashboard() {
  server.sendHeader("Location", "http://192.168.4.1/", true);
  server.send(302, "text/plain", "Open CampusWatt at http://192.168.4.1/");
}

void updateAlert() {
  bool overLimit = ina219Available &&
      (powerW > alertPowerLimitW || currentMa / 1000.0f > alertCurrentLimitA);
  if (overLimit) {
    if (overLimitSamples < 255) ++overLimitSamples;
    underLimitSinceMs = 0;
    if (overLimitSamples >= 3) {
      alertActive = true;
      alertLatched = true;
      if (powerW > alertPowerLimitW) {
        snprintf(alertText, sizeof(alertText), "High power: %.2f W (limit %.2f W)", powerW, alertPowerLimitW);
      } else {
        snprintf(alertText, sizeof(alertText), "High current: %.2f A (limit %.2f A)", currentMa / 1000.0f, alertCurrentLimitA);
      }
    }
  } else {
    overLimitSamples = 0;
    if (alertActive && underLimitSinceMs == 0) underLimitSinceMs = millis();
    if (alertActive && millis() - underLimitSinceMs >= ALERT_CLEAR_DELAY_MS && !alertLatched) {
      alertActive = false;
      strlcpy(alertText, "No abnormal usage detected", sizeof(alertText));
    }
  }
}

void runAutomation(unsigned long now) {
  bool motion = digitalRead(PIN_PIR) == HIGH;
  if (motion) {
    lastMotionMs = now;
    hasSeenMotion = true;
  }
  roomOccupied = motion || (hasSeenMotion && now - lastMotionMs < VACANCY_DELAY_MS);
  ldrRaw = analogRead(PIN_LDR_AO);
  ldrDigital = digitalRead(PIN_LDR_DO);
  roomDark = isDark(ldrRaw);

  if (manualMode) {
    lightOutput = manualLight;
    fanOutput = manualFan;
  } else {
    lightOutput = roomOccupied && roomDark;
    fanOutput = roomOccupied;
  }
  setRelay(lightOutput);
  digitalWrite(PIN_FAN_MOSFET, (fanOutput == fanActiveLow) ? LOW : HIGH);
}

void updateMeterAndEnergy(unsigned long now) {
  if (ina219Available) {
    busVoltageV = ina219.getBusVoltage_V();
    currentMa = fabsf(ina219.getCurrent_mA());
    powerW = fmaxf(0.0f, ina219.getPower_mW() / 1000.0f);
  } else {
    busVoltageV = 0.0f;
    currentMa = 0.0f;
    powerW = 0.0f;
  }

  unsigned long elapsedMs = now - lastSensorMs;
  if (ina219Available && elapsedMs > 0 && elapsedMs < 5000) {
    float incrementWh = powerW * static_cast<float>(elapsedMs) / 3600000.0f;
    totalEnergyWh += incrementWh;
    if (clockSynced && activeDayKey != INT32_MIN) {
      int slot = ensureDay(activeDayKey);
      history[slot].wattHours += incrementWh;
    } else {
      unsyncedEnergyWh += incrementWh;
    }
  }
  lastSensorMs = now;

  if (clockSynced) {
    int32_t day = localDayKey(time(nullptr));
    if (activeDayKey != day) {
      activeDayKey = day;
      ensureDay(day);
    }
  }
  updateAlert();
}

void updateDisplay(unsigned long now) {
  if (!oledAvailable || now - lastOledMs < 1000) return;
  lastOledMs = now;
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println(F("CampusWatt / Room 1"));
  display.print(F("Room: "));
  display.println(roomOccupied ? F("OCCUPIED") : F("VACANT"));
  display.print(F("LDR: "));
  display.print(roomDark ? F("DARK ") : F("BRIGHT "));
  display.println(ldrRaw);
  display.print(F("Light:"));
  display.print(lightOutput ? F("ON ") : F("OFF "));
  display.print(F("Fan:"));
  display.println(fanOutput ? F("ON") : F("OFF"));
  if (ina219Available) {
    display.print(powerW, 1);
    display.print(F("W "));
    display.print(currentMa, 0);
    display.println(F("mA"));
    display.print(todayEnergyWh(), 2);
    display.println(F("Wh today"));
  } else {
    display.println(F("INA219 unavailable"));
  }
  display.println(manualMode ? F("MANUAL") : F("AUTO"));
  display.display();
}

void setupWebPortal() {
  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(AP_IP, AP_IP, AP_MASK);
  bool apStarted = WiFi.softAP(AP_SSID, AP_PASSWORD, 6, false, 4);
  if (!apStarted) Serial.println(F("ERROR: CampusWatt access point did not start"));

  dnsServer.start(53, "*", AP_IP);
  server.on("/", HTTP_GET, []() { server.send_P(200, "text/html", DASHBOARD_HTML); });
  server.on("/api/state", HTTP_GET, sendState);
  server.on("/api/control", HTTP_GET, updateManualControl);
  server.on("/api/control", HTTP_POST, updateManualControl);
  server.on("/api/settings", HTTP_POST, updateSettings);
  server.on("/api/ack", HTTP_POST, acknowledgeAlert);
  server.on("/api/time", HTTP_POST, syncClockFromBrowser);

  // Common captive-network probes are answered with the dashboard so phones
  // can open their captive portal window. Other paths are redirected to root.
  server.on("/generate_204", HTTP_GET, []() { server.send_P(200, "text/html", DASHBOARD_HTML); });
  server.on("/gen_204", HTTP_GET, []() { server.send_P(200, "text/html", DASHBOARD_HTML); });
  server.on("/hotspot-detect.html", HTTP_GET, []() { server.send_P(200, "text/html", DASHBOARD_HTML); });
  server.on("/connecttest.txt", HTTP_GET, []() { server.send_P(200, "text/html", DASHBOARD_HTML); });
  server.on("/ncsi.txt", HTTP_GET, []() { server.send_P(200, "text/html", DASHBOARD_HTML); });
  server.onNotFound(redirectToDashboard);
  server.begin();

  Serial.printf("Dashboard AP: %s  password: %s  URL: http://%s/\n",
                AP_SSID, AP_PASSWORD, WiFi.softAPIP().toString().c_str());
}

void setup() {
  Serial.begin(115200);
  delay(200);
  pinMode(PIN_PIR, INPUT);
  pinMode(PIN_LDR_DO, INPUT);
  loadPersistentData();
  digitalWrite(PIN_RELAY, relayActiveLow ? HIGH : LOW);
  digitalWrite(PIN_FAN_MOSFET, fanActiveLow ? HIGH : LOW);
  pinMode(PIN_RELAY, OUTPUT);
  pinMode(PIN_FAN_MOSFET, OUTPUT);
  analogReadResolution(12);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  oledAvailable = display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  ina219Available = ina219.begin();
  setupWebPortal();

  Serial.println(F("CampusWatt ready. Local sensor automation runs without Wi-Fi clients."));
  Serial.printf("OLED: %s | INA219: %s\n",
                oledAvailable ? "found" : "not found",
                ina219Available ? "found" : "not found");
}

void loop() {
  dnsServer.processNextRequest();
  server.handleClient();
  unsigned long now = millis();
  if (now - lastSensorMs >= SENSOR_INTERVAL_MS) {
    runAutomation(now);
    updateMeterAndEnergy(now);
    updateDisplay(now);
  }
  if (now - lastSaveMs >= SAVE_INTERVAL_MS) {
    saveEnergy();
    lastSaveMs = now;
  }
  delay(2);
}
