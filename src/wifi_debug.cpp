#include "wifi_debug.h"
#include "debug_log.h"
#include <ESPmDNS.h>
#include <ArduinoOTA.h>

#if __has_include("wifi_secrets.h")
#include "wifi_secrets.h"
#endif

#ifndef WIFI_DEFAULT_SSID
#define WIFI_DEFAULT_SSID ""
#endif

#ifndef WIFI_DEFAULT_PASS
#define WIFI_DEFAULT_PASS ""
#endif

#ifndef FIRMWARE_VERSION
#define FIRMWARE_VERSION "3.1.0-PIO-NIMBLE-WIFI"
#endif

namespace {

constexpr const char* PREFS_NAMESPACE    = "wifi_cfg";
constexpr uint16_t    HTTP_PORT          = 80;
constexpr uint16_t    TELNET_PORT        = 23;
constexpr uint32_t    RECONNECT_MS       = 15000;

const char DASHBOARD_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Life Fitness CSAFE-BLE Debug</title>
<style>
  :root{--bg:#0f172a;--card:#1e293b;--fg:#e2e8f0;--muted:#94a3b8;--ok:#22c55e;--warn:#f59e0b;--err:#ef4444;--acc:#38bdf8}
  *{box-sizing:border-box;margin:0;padding:0;font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
  body{background:var(--bg);color:var(--fg);padding:14px;max-width:1050px;margin:0 auto}
  header{display:flex;flex-wrap:wrap;justify-content:space-between;align-items:center;gap:8px;margin-bottom:14px}
  h1{font-size:1.15rem;color:var(--acc)}
  .badges{display:flex;flex-wrap:wrap;gap:6px;font-size:.8rem}
  .badge{background:var(--card);border:1px solid #334155;padding:4px 9px;border-radius:999px}
  .ok{color:var(--ok);border-color:#166534}.err{color:var(--err);border-color:#7f1d1d}.warn{color:var(--warn);border-color:#78350f}
  .grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(135px,1fr));gap:10px;margin-bottom:14px}
  .card{background:var(--card);border:1px solid #334155;border-radius:10px;padding:10px 12px}
  .lbl{font-size:.72rem;color:var(--muted);text-transform:uppercase;letter-spacing:.04em}
  .val{font-size:1.35rem;font-weight:700;margin-top:4px}
  .sub{font-size:.75rem;color:var(--muted);margin-top:2px}
  .toolbar{display:flex;flex-wrap:wrap;gap:6px;margin-bottom:10px}
  button{background:#334155;color:var(--fg);border:1px solid #475569;border-radius:7px;padding:7px 11px;font-size:.82rem;cursor:pointer}
  button:hover{background:#475569}
  button.primary{background:#0284c7;border-color:#0369a1}
  button.danger{background:#991b1b;border-color:#b91c1c}
  #logbox{background:#020617;border:1px solid #334155;border-radius:10px;padding:10px;height:360px;overflow-y:auto;font-family:Consolas,Monaco,monospace;font-size:.8rem;line-height:1.4;white-space:pre-wrap;word-break:break-word}
  .cmdbar{display:flex;gap:8px;margin-top:10px}
  input[type=text]{flex:1;background:var(--card);color:var(--fg);border:1px solid #475569;border-radius:7px;padding:8px 10px;font-family:Consolas,monospace;font-size:.88rem}
</style>
</head>
<body>
<header>
  <h1>Life Fitness CLST &mdash; CSAFE &harr; BLE FTMS Debug</h1>
  <div class="badges">
    <span id="bMode" class="badge">Modo: --</span>
    <span id="bLink" class="badge">CSAFE: --</span>
    <span id="bBle"  class="badge">BLE: --</span>
    <span id="bWifi" class="badge">RSSI: --</span>
    <span id="bHeap" class="badge">Heap: --</span>
  </div>
</header>

<section class="grid">
  <div class="card"><div class="lbl">Velocidad</div><div class="val" id="vSpd">0.00</div><div class="sub" id="vSpdMph">0.00 mph</div></div>
  <div class="card"><div class="lbl">Inclinacion</div><div class="val" id="vInc">0.0 %</div><div class="sub" id="vState">OFFLINE</div></div>
  <div class="card"><div class="lbl">Distancia</div><div class="val" id="vDst">0.00 km</div><div class="sub" id="vDstM">0 m</div></div>
  <div class="card"><div class="lbl">Tiempo</div><div class="val" id="vTim">00:00:00</div><div class="sub" id="vCal">0 kcal</div></div>
  <div class="card"><div class="lbl">Ritmo Cardiaco</div><div class="val" id="vHr">0 bpm</div><div class="sub" id="vPwr">0 W</div></div>
  <div class="card"><div class="lbl">Unidades CSAFE</div><div class="val" style="font-size:.95rem" id="vUnits">--</div><div class="sub" id="vPkts">RX:0 ERR:0</div></div>
</section>

<section class="toolbar">
  <button class="primary" onclick="sendCmd('debug hex on')">HEX ON</button>
  <button onclick="sendCmd('debug hex off')">HEX OFF</button>
  <button onclick="sendCmd('ping')">Ping</button>
  <button onclick="sendCmd('poll')">Poll</button>
  <button onclick="sendCmd('info')">Info</button>
  <button onclick="sendCmd('sim on')">Sim ON</button>
  <button onclick="sendCmd('sim off')">Sim OFF</button>
  <button class="danger" onclick="sendCmd('stop')">Stop</button>
  <button onclick="clearView()">Limpiar pantalla</button>
</section>

<div id="logbox">Conectando con ESP32...</div>

<form class="cmdbar" onsubmit="submitInput(event)">
  <input id="cmdInput" type="text" placeholder="Comando CLI (ej: help, debug hex on, speed 6.5, wifi status)..." autocomplete="off">
  <button class="primary" type="submit">Enviar</button>
</form>

<script>
let logSeq = 0;
const logEl = document.getElementById('logbox');
let firstLoad = true;

function setBadge(id, text, cls){
  const el = document.getElementById(id);
  el.textContent = text;
  el.className = 'badge ' + (cls || '');
}

async function pollTelemetry(){
  try{
    const r = await fetch('/api/telemetry');
    if(!r.ok) return;
    const d = await r.json();
    setBadge('bMode', 'Modo: ' + (d.mode || '').toUpperCase(), d.mode==='sim' ? 'warn' : '');
    setBadge('bLink', 'CSAFE: ' + (d.connected ? 'ON' : 'OFF'), d.connected ? 'ok' : 'err');
    setBadge('bBle',  'BLE: ' + (d.ble_connected ? 'ON' : 'OFF'), d.ble_connected ? 'ok' : '');
    setBadge('bWifi', 'RSSI: ' + (d.wifi_rssi || 0) + ' dBm', '');
    setBadge('bHeap', 'Heap: ' + Math.round((d.free_heap || 0)/1024) + ' KB', '');
    document.getElementById('vSpd').textContent = (d.speed_kmh || 0).toFixed(2) + ' km/h';
    document.getElementById('vSpdMph').textContent = (d.speed_mph || 0).toFixed(2) + ' mph';
    document.getElementById('vInc').textContent = (d.incline_pct || 0).toFixed(1) + ' %';
    document.getElementById('vState').textContent = (d.state || '--') + ' (prev:' + (d.prev || '--') + ')';
    document.getElementById('vDst').textContent = (d.distance_km || 0).toFixed(2) + ' km';
    document.getElementById('vDstM').textContent = (d.distance_m || 0) + ' m';
    document.getElementById('vTim').textContent = d.time || '00:00:00';
    document.getElementById('vCal').textContent = (d.calories || 0) + ' kcal';
    document.getElementById('vHr').textContent = (d.heart_rate || 0) + ' bpm';
    document.getElementById('vPwr').textContent = (d.power_w || 0) + ' W';
    if(d.units){
      document.getElementById('vUnits').textContent = 'S:' + d.units.spd + ' G:' + d.units.grd + ' D:' + d.units.dst;
    }
    document.getElementById('vPkts').textContent = 'RX:' + (d.rx_pkts||0) + ' ERR:' + (d.chk_errs||0) + ' TO:' + (d.timeouts||0);
  }catch(e){}
}

async function pollLogs(){
  try{
    const r = await fetch('/api/logs?since=' + logSeq);
    if(!r.ok) return;
    const d = await r.json();
    if(firstLoad){ logEl.textContent = ''; firstLoad = false; }
    if(d.lines && d.lines.length){
      const atBottom = (logEl.scrollTop + logEl.clientHeight) >= (logEl.scrollHeight - 25);
      logEl.textContent += d.lines.join('\n') + '\n';
      if(logEl.textContent.length > 35000){
        logEl.textContent = logEl.textContent.slice(-25000);
      }
      if(atBottom) logEl.scrollTop = logEl.scrollHeight;
    }
    if(typeof d.next === 'number') logSeq = d.next;
  }catch(e){}
}

async function sendCmd(cmd){
  if(!cmd) return;
  try{
    await fetch('/api/cmd?c=' + encodeURIComponent(cmd), { method: 'POST' });
    setTimeout(pollLogs, 120);
  }catch(e){}
}

function submitInput(ev){
  ev.preventDefault();
  const inp = document.getElementById('cmdInput');
  const cmd = inp.value.trim();
  if(!cmd) return;
  inp.value = '';
  sendCmd(cmd);
}

function clearView(){ logEl.textContent = ''; }

pollTelemetry();
pollLogs();
setInterval(pollTelemetry, 1000);
setInterval(pollLogs, 500);
</script>
</body>
</html>)rawliteral";

} // namespace

WiFiDebugServer::WiFiDebugServer()
    : _webServer(HTTP_PORT),
      _telnetServer(TELNET_PORT),
      _onCommand(nullptr),
      _onTelemetry(nullptr),
      _hostname("lifefitness-bridge"),
      _enabled(false),
      _servicesStarted(false),
      _otaInProgress(false),
      _lastReconnectMs(0),
      _lastTelnetSeq(0),
      _iacSkipCount(0) {
}

void WiFiDebugServer::begin(CommandHandler onCommand, TelemetryBuilder onTelemetry, const char* hostname) {
    _onCommand = onCommand;
    _onTelemetry = onTelemetry;
    if (hostname != nullptr && strlen(hostname) > 0) {
        _hostname = hostname;
    }

    loadConfig();
    setupWebRoutes();

    if (_enabled && _ssid.length() > 0) {
        DebugLog::printf("[WIFI] Iniciando conexion en segundo plano a SSID '%s'...", _ssid.c_str());
        startStationConnection();
    } else {
        WiFi.mode(WIFI_OFF);
        DebugLog::println("[WIFI] Sin credenciales configuradas. Usa: wifi set \"TuSSID\" \"TuClave\"");
    }
}

void WiFiDebugServer::loadConfig() {
    _prefs.begin(PREFS_NAMESPACE, true);
    _ssid     = _prefs.getString("ssid", "");
    _password = _prefs.getString("pass", "");
    _enabled  = _prefs.getBool("enabled", false);
    _prefs.end();

    // Fallback opcional de compilacion (wifi_secrets.h) si NVS esta vacio
    if (_ssid.length() == 0 && strlen(WIFI_DEFAULT_SSID) > 0) {
        _ssid     = WIFI_DEFAULT_SSID;
        _password = WIFI_DEFAULT_PASS;
        _enabled  = true;
    }
}

bool WiFiDebugServer::setCredentials(const String& ssid, const String& password) {
    if (ssid.length() == 0 || ssid.length() > 32) return false;

    _ssid     = ssid;
    _password = password;
    _enabled  = true;

    _prefs.begin(PREFS_NAMESPACE, false);
    _prefs.putString("ssid", _ssid);
    _prefs.putString("pass", _password);
    _prefs.putBool("enabled", true);
    _prefs.end();

    stopNetworkServices();
    DebugLog::printf("[WIFI] Credenciales guardadas en NVS. Conectando a '%s'...", _ssid.c_str());
    startStationConnection();
    return true;
}

void WiFiDebugServer::clearCredentials() {
    _ssid     = "";
    _password = "";
    _enabled  = false;

    _prefs.begin(PREFS_NAMESPACE, false);
    _prefs.clear();
    _prefs.end();

    stopNetworkServices();
    WiFi.disconnect(true, true);
    WiFi.mode(WIFI_OFF);
    DebugLog::println("[WIFI] Credenciales borradas y radio Wi-Fi apagada.");
}

void WiFiDebugServer::setEnabled(bool enabled) {
    _enabled = enabled;
    _prefs.begin(PREFS_NAMESPACE, false);
    _prefs.putBool("enabled", _enabled);
    _prefs.end();

    if (!_enabled) {
        stopNetworkServices();
        WiFi.disconnect(true, false);
        WiFi.mode(WIFI_OFF);
        DebugLog::println("[WIFI] Wi-Fi desactivado (BLE y CSAFE continuan activos).");
    } else if (_ssid.length() > 0) {
        DebugLog::printf("[WIFI] Wi-Fi activado. Conectando a '%s'...", _ssid.c_str());
        startStationConnection();
    } else {
        DebugLog::println("[WIFI] Wi-Fi activado pero falta SSID. Usa: wifi set \"SSID\" \"PASS\"");
    }
}

void WiFiDebugServer::startStationConnection() {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(_hostname.c_str());
    WiFi.setAutoReconnect(true);
    // Modem sleep habilitado: requisito ESP-IDF para coexistencia estable Wi-Fi + NimBLE
    WiFi.setSleep(true);
    WiFi.begin(_ssid.c_str(), _password.c_str());
    _lastReconnectMs = millis();
}

void WiFiDebugServer::setupWebRoutes() {
    _webServer.on("/", HTTP_GET, [this]() {
        _webServer.send_P(200, "text/html; charset=utf-8", DASHBOARD_HTML);
    });

    _webServer.on("/api/telemetry", HTTP_GET, [this]() {
        String payload = _onTelemetry ? _onTelemetry() : "{}";
        _webServer.send(200, "application/json", payload);
    });

    _webServer.on("/api/logs", HTTP_GET, [this]() {
        uint32_t since = 0;
        if (_webServer.hasArg("since")) {
            since = (uint32_t)_webServer.arg("since").toInt();
        }
        _webServer.send(200, "application/json", DebugLog::getLogsJSON(since));
    });

    _webServer.on("/api/cmd", HTTP_POST, [this]() {
        String cmd;
        if (_webServer.hasArg("c")) {
            cmd = _webServer.arg("c");
        } else if (_webServer.hasArg("plain")) {
            cmd = _webServer.arg("plain");
        }
        cmd.trim();
        if (cmd.length() == 0) {
            _webServer.send(400, "application/json", "{\"ok\":false,\"error\":\"empty\"}");
            return;
        }
        if (_onCommand) {
            _onCommand(cmd);
        }
        _webServer.send(200, "application/json", "{\"ok\":true}");
    });

    _webServer.onNotFound([this]() {
        _webServer.send(404, "text/plain", "Not Found");
    });
}

void WiFiDebugServer::startNetworkServices() {
    if (_servicesStarted) return;

    if (MDNS.begin(_hostname.c_str())) {
        MDNS.addService("http", "tcp", HTTP_PORT);
        MDNS.addService("telnet", "tcp", TELNET_PORT);
    }

    ArduinoOTA.setHostname(_hostname.c_str());
    ArduinoOTA.onStart([this]() {
        _otaInProgress = true;
        DebugLog::println("[OTA] Iniciando actualizacion de firmware por Wi-Fi...");
    });
    ArduinoOTA.onEnd([this]() {
        _otaInProgress = false;
        DebugLog::println("[OTA] Actualizacion completada. Reiniciando ESP32...");
    });
    ArduinoOTA.onError([this](ota_error_t error) {
        _otaInProgress = false;
        DebugLog::printf("[OTA] Error #%u durante actualizacion.", (unsigned int)error);
    });
    ArduinoOTA.begin();

    _webServer.begin();
    _telnetServer.begin();
    _telnetServer.setNoDelay(true);
    _servicesStarted = true;

    DebugLog::printf("[WIFI] Conectado! IP: %s | Web: http://%s.local | Telnet: %s:23 | OTA listo",
                     WiFi.localIP().toString().c_str(),
                     _hostname.c_str(),
                     WiFi.localIP().toString().c_str());
}

void WiFiDebugServer::stopNetworkServices() {
    if (!_servicesStarted) return;
    if (_telnetClient) {
        _telnetClient.stop();
    }
    _telnetServer.stop();
    _webServer.stop();
    MDNS.end();
    _servicesStarted = false;
    _otaInProgress = false;
}

void WiFiDebugServer::handleTelnet() {
    if (_telnetServer.hasClient()) {
        WiFiClient incoming = _telnetServer.available();
        if (_telnetClient && _telnetClient.connected()) {
            _telnetClient.println("[TELNET] Sesion reemplazada por nueva conexion.");
            _telnetClient.stop();
        }
        _telnetClient = incoming;
        _telnetClient.setNoDelay(true);
        _telnetLineBuf = "";
        _iacSkipCount = 0;

        // Reenviar historial reciente al nuevo cliente Telnet
        uint32_t oldest = DebugLog::oldestAvailableSeq();
        _lastTelnetSeq = (oldest > 0) ? (oldest - 1) : 0;

        _telnetClient.printf("=== LifeFitness CSAFE-BLE Debug (%s) ===\r\n", FIRMWARE_VERSION);
        _telnetClient.println("Escribe 'help' para ver comandos disponibles.\r\n");
    }

    if (!_telnetClient || !_telnetClient.connected()) {
        return;
    }

    // 1. Drenar logs nuevos del buffer circular hacia Telnet (seguro en Core 1)
    uint32_t latest = DebugLog::latestSeq();
    if (latest > _lastTelnetSeq) {
        uint32_t oldest = DebugLog::oldestAvailableSeq();
        if (_lastTelnetSeq + 1 < oldest) {
            _lastTelnetSeq = oldest - 1;
        }
        char lineBuf[DebugLog::MAX_LINE_LEN];
        while (_lastTelnetSeq < latest) {
            ++_lastTelnetSeq;
            if (DebugLog::copyLine(_lastTelnetSeq, lineBuf, sizeof(lineBuf))) {
                _telnetClient.println(lineBuf);
            }
        }
    }

    // 2. Leer comandos escritos por el usuario en Telnet
    while (_telnetClient.available()) {
        uint8_t b = (uint8_t)_telnetClient.read();

        // Ignorar secuencias de negociacion Telnet IAC (0xFF <cmd> <opt>)
        if (_iacSkipCount > 0) {
            --_iacSkipCount;
            continue;
        }
        if (b == 0xFF) {
            _iacSkipCount = 2;
            continue;
        }

        if (b == '\r' || b == '\n') {
            _telnetLineBuf.trim();
            if (_telnetLineBuf.length() > 0 && _onCommand) {
                String cmd = _telnetLineBuf;
                _telnetLineBuf = "";
                _onCommand(cmd);
            } else {
                _telnetLineBuf = "";
            }
        } else if (b >= 0x20 && b <= 0x7E && _telnetLineBuf.length() < 120) {
            _telnetLineBuf += (char)b;
        }
    }
}

void WiFiDebugServer::update() {
    if (!_enabled || _ssid.length() == 0) {
        return;
    }

    if (WiFi.status() == WL_CONNECTED) {
        if (!_servicesStarted) {
            startNetworkServices();
        }
        ArduinoOTA.handle();
        if (!_otaInProgress) {
            _webServer.handleClient();
            handleTelnet();
        }
    } else {
        if (_servicesStarted) {
            DebugLog::println("[WIFI] Conexion Wi-Fi perdida. Reintentando en segundo plano...");
            stopNetworkServices();
        }
        unsigned long now = millis();
        if (now - _lastReconnectMs >= RECONNECT_MS) {
            _lastReconnectMs = now;
            WiFi.reconnect();
        }
    }
}

void WiFiDebugServer::printStatus() const {
    DebugLog::println("-------------------- ESTADO WI-FI DEBUG --------------------");
    DebugLog::printf(" Habilitado : %s", _enabled ? "SI" : "NO");
    DebugLog::printf(" SSID       : %s", _ssid.length() > 0 ? _ssid.c_str() : "(no configurado)");
    DebugLog::printf(" Conectado  : %s", isConnected() ? "SI" : "NO");
    if (isConnected()) {
        DebugLog::printf(" IP / mDNS  : %s  (http://%s.local)", getIP().c_str(), _hostname.c_str());
        DebugLog::printf(" Telnet     : %s:23", getIP().c_str());
        DebugLog::printf(" RSSI       : %ld dBm", (long)getRSSI());
        DebugLog::printf(" OTA Host   : %s.local", _hostname.c_str());
    }
    DebugLog::println("------------------------------------------------------------");
}
