#include "wifi_debug.h"
#include "debug_log.h"
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <Update.h>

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
<title>Life Fitness CSAFE-BLE Bridge</title>
<style>
  :root{--bg:#0f172a;--card:#1e293b;--fg:#e2e8f0;--muted:#94a3b8;--ok:#22c55e;--warn:#f59e0b;--err:#ef4444;--acc:#38bdf8}
  *{box-sizing:border-box;margin:0;padding:0;font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
  body{background:var(--bg);color:var(--fg);padding:14px;max-width:1080px;margin:0 auto}
  header{display:flex;flex-wrap:wrap;justify-content:space-between;align-items:center;gap:10px;margin-bottom:10px}
  .title-wrap{display:flex;flex-wrap:wrap;align-items:center;gap:8px}
  h1{font-size:1.15rem;color:var(--acc)}
  .gh-link{display:inline-flex;align-items:center;gap:5px;background:#1e293b;color:#e2e8f0;border:1px solid #475569;border-radius:999px;padding:4px 10px;font-size:.78rem;text-decoration:none}
  .gh-link:hover{background:#334155;border-color:var(--acc);color:var(--acc)}
  .badges{display:flex;flex-wrap:wrap;gap:6px;font-size:.78rem}
  .badge{background:var(--card);border:1px solid #334155;padding:4px 9px;border-radius:999px}
  .ok{color:var(--ok);border-color:#166534}.err{color:var(--err);border-color:#7f1d1d}.warn{color:var(--warn);border-color:#78350f}.acc{color:var(--acc);border-color:#0369a1}
  details.changelog{background:var(--card);border:1px solid #334155;border-radius:10px;padding:8px 12px;margin-bottom:14px;font-size:.82rem}
  details.changelog summary{cursor:pointer;font-weight:600;color:var(--acc);list-style:none;display:flex;justify-content:space-between;align-items:center}
  details.changelog summary::-webkit-details-marker{display:none}
  .cl-body{margin-top:10px;padding-top:10px;border-top:1px solid #334155;display:grid;gap:8px;color:#cbd5e1}
  .cl-ver{font-weight:700;color:var(--fg)}.cl-ver span{font-weight:400;color:var(--muted);font-size:.75rem;margin-left:6px}
  .cl-body ul{margin-left:18px;margin-top:3px;line-height:1.45}
  details.hw-panel{background:var(--card);border:1px solid #334155;border-radius:10px;padding:10px 12px;margin-bottom:14px;font-size:.82rem}
  details.hw-panel summary{cursor:pointer;font-weight:600;color:var(--acc);list-style:none;display:flex;justify-content:space-between;align-items:center}
  details.hw-panel summary::-webkit-details-marker{display:none}
  .hw-grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(260px,1fr));gap:12px;margin-top:10px;padding-top:10px;border-top:1px solid #334155}
  .hw-sec{background:#0f172a;border:1px solid #334155;border-radius:8px;padding:10px}
  .hw-sec h3{font-size:.76rem;text-transform:uppercase;letter-spacing:.05em;color:var(--acc);margin-bottom:8px}
  .hw-kv{display:grid;grid-template-columns:auto 1fr;gap:4px 10px;font-size:.8rem}
  .hw-k{color:var(--muted)}.hw-v{color:var(--fg);font-weight:600;text-align:right;word-break:break-word}
  .caps{display:flex;flex-wrap:wrap;gap:5px;margin-top:6px}
  .cap{font-size:.72rem;padding:2px 7px;border-radius:999px;border:1px solid #334155;background:#1e293b;color:var(--muted)}
  .cap.on{color:var(--ok);border-color:#166534;background:#052e16}
  .hw-actions{display:flex;justify-content:flex-end;gap:8px;margin-top:10px}
  .grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(140px,1fr));gap:10px;margin-bottom:14px}
  .card{background:var(--card);border:1px solid #334155;border-radius:10px;padding:10px 12px}
  .lbl{font-size:.72rem;color:var(--muted);text-transform:uppercase;letter-spacing:.04em}
  .val{font-size:1.35rem;font-weight:700;margin-top:4px}
  .sub{font-size:.75rem;color:var(--muted);margin-top:2px}
  .ctrl-panel{display:grid;grid-template-columns:repeat(auto-fit,minmax(240px,1fr));gap:10px;margin-bottom:14px}
  .ctrl-box{background:var(--card);border:1px solid #334155;border-radius:10px;padding:12px;display:flex;flex-direction:column;gap:8px}
  .ctrl-row{display:flex;align-items:center;justify-content:space-between;gap:6px}
  .ctrl-val{font-size:1.25rem;font-weight:700;min-width:86px;text-align:center;color:var(--fg)}
  .step-btn{background:#334155;color:var(--fg);border:1px solid #475569;border-radius:8px;padding:8px 10px;font-size:.85rem;font-weight:600;cursor:pointer;min-width:52px}
  .step-btn:hover{background:#475569;border-color:var(--acc)}
  .step-btn:active{transform:scale(.96)}
  .session-btns{display:flex;gap:8px;flex:1;align-items:center}
  .session-btns button{flex:1;padding:10px 12px;font-weight:700;font-size:.88rem}
  .ctrl-note{font-size:.74rem;color:var(--muted)}
  .toolbar{display:flex;flex-wrap:wrap;gap:6px;margin-bottom:10px}
  button{background:#334155;color:var(--fg);border:1px solid #475569;border-radius:7px;padding:7px 11px;font-size:.82rem;cursor:pointer}
  button:hover{background:#475569}
  button.primary{background:#0284c7;border-color:#0369a1}
  button.success{background:#15803d;border-color:#166534}
  button.warn-btn{background:#b45309;border-color:#92400e}
  button.danger{background:#b91c1c;border-color:#dc2626}
  button.danger:hover{background:#dc2626}
  #logbox{background:#020617;border:1px solid #334155;border-radius:10px;padding:10px;height:320px;overflow-y:auto;font-family:Consolas,Monaco,monospace;font-size:.8rem;line-height:1.4;white-space:pre-wrap;word-break:break-word}
  .cmdbar{display:flex;gap:8px;margin-top:10px}
  input[type=text]{flex:1;background:var(--card);color:var(--fg);border:1px solid #475569;border-radius:7px;padding:8px 10px;font-family:Consolas,monospace;font-size:.88rem}
</style>
</head>
<body>
<header>
  <div class="title-wrap">
    <h1>Life Fitness CLST &mdash; CSAFE &harr; BLE FTMS</h1>
    <span id="bFw" class="badge acc">FW: --</span>
    <a class="gh-link" href="https://github.com/diegoosorno/csafe-to-ble-esp32-bridge" target="_blank" rel="noopener">GitHub &#8599;</a>
  </div>
  <div class="badges">
    <span id="bMode" class="badge">Modo: --</span>
    <span id="bLink" class="badge">CSAFE: --</span>
    <span id="bBle"  class="badge">BLE: --</span>
    <span id="bFtms" class="badge">FTMS: --</span>
    <span id="bRsc"  class="badge acc">RSC: 0x1814</span>
    <span id="bWifi" class="badge">RSSI: --</span>
    <span id="bHeap" class="badge">Heap: --</span>
  </div>
</header>

<details class="changelog">
  <summary>
    <span id="clTitle">Historial de cambios (Changelog)</span>
    <span style="color:var(--muted);font-weight:400">Ver / ocultar &#9662;</span>
  </summary>
  <div class="cl-body">
    <div>
      <div class="cl-ver">v3.6.0 <span>2026-12-08</span></div>
      <ul>
        <li><strong>Nuevo modo <code>ftms control incline</code> (<code>0x2ACC = 0x00000002</code>):</strong> activa control autom&aacute;tico real de <strong>inclinaci&oacute;n en vivo</strong> en Life Fitness CLST (iniciando sesi&oacute;n con <code>Start + Intro</code> &rarr; estado <code>IN_USE 0x05</code>) para Zwift, Kinni, Kinomap y Rouvy, respondiendo <code>NOT_SUPPORTED</code> en velocidad/pausa/stop para cero <em>timeouts</em> y sin sacar la consola de <code>IN_USE</code>.</li>
        <li>Selector persistente en NVS de 3 modos FTMS: <code>ftms control off</code> (solo telemetr&iacute;a), <code>ftms control incline</code> (inclinaci&oacute;n autom&aacute;tica CLST) y <code>ftms control on</code> (control completo para simulador).</li>
      </ul>
    </div>
    <div>
      <div class="cl-ver">v3.5.0 <span>2026-12-08</span></div>
      <ul>
        <li><strong>Superficie FTMS v1.0 completa (7/7) para Kinni:</strong> nueva caracter&iacute;stica <code>0x2AD3</code> (Training Status <em>Idle / Pre-Workout / Manual / Post-Workout</em>) y eventos aut&oacute;nomos <code>0x2ADA</code> (Machine Status) en arranques/paradas f&iacute;sicas y de Control Point (con 15 ms de separaci&oacute;n tras <code>0x2AD9</code>).</li>
        <li><strong>Telemetr&iacute;a <code>0x2ACD</code> conforme a Bluetooth SIG:</strong> reposo limpio sin fuga de <code>00:30:00</code> ni falso <code>0.80 km/h</code> pre-Intro, c&aacute;lculo real de <em>Ramp Angle</em> en grados y sentinels <code>0xFFFF</code>/<code>0xFF</code> en tasa cal&oacute;rica.</li>
        <li><strong>Control Point <code>0x2AD9</code> estricto y honesto:</strong> exige <code>Request Control (0x00)</code> por defecto, valida rangos exactos y en modo Solo-Lectura responde <code>NOT_SUPPORTED</code> sin enviar escrituras CSAFE; simulador (<code>sim on</code>) 100% compatible con Kinni FTMS Checker (<em>Pause/Resume</em>, <em>Cold Start</em> seguro y <em>Reset</em>).</li>
      </ul>
    </div>
    <div>
      <div class="cl-ver">v3.4.1 <span>2026-12-08</span></div>
      <ul>
        <li>Polling HTTP 100% secuencial en Web UI con prioridad inmediata para botones (<code>AbortController</code> cancela polls en curso al pulsar Start/Pause/STOP/flechas).</li>
        <li>Evitado relanzar <code>goInUse()</code> en <code>SET_SPEED</code> BLE cuando la consola ya est&aacute; en <code>OFFLINE (0x09)</code>.</li>
      </ul>
    </div>
    <div>
      <div class="cl-ver">v3.4.0 <span>2026-12-08</span></div>
      <ul>
        <li>Secuencia at&oacute;mica <code>goInUse()</code> (&lt;300 ms): <code>GOIDLE &rarr; GOHAVEID &rarr; SETUSERINFO (0x2B+0x80) &rarr; GOINUSE</code> (default <code>70 kg, 35 a&ntilde;os, M</code>, editable con <code>user set</code> en NVS).</li>
        <li>A&ntilde;adido <code>0x80 (GETSTATUS)</code> a todos los comandos largos de escritura (<code>SETSPEED</code>, <code>SETGRADE</code>, <code>SETUSERINFO</code>) para ACK inmediato en Life Fitness CLST.</li>
        <li>Potencia BLE restaurada a <code>+3 dBm</code> para Wi-Fi/HTTP fluido manteniendo <code>0x2AD9</code> siempre presente.</li>
      </ul>
    </div>
    <div>
      <div class="cl-ver">v3.3.2 <span>2026-12-08</span></div>
      <ul>
        <li>Restauradas caracter&iacute;sticas <code>0x2AD4</code>/<code>0x2AD5</code>/<code>0x2AD9</code> en modo Telemetr&iacute;a para compatibilidad con Kinni (respondiendo <code>NOT_SUPPORTED</code> en velocidad/inclinaci&oacute;n).</li>
        <li>Potencia BLE ajustada a <code>+6 dBm</code> para evitar desconexiones por <code>reason=520</code>.</li>
      </ul>
    </div>
    <div>
      <div class="cl-ver">v3.3.1 <span>2026-12-08</span></div>
      <ul>
        <li>Ampliado buffer JSON de <code>/api/hardware</code> (960 &rarr; 1280 bytes) para evitar truncado de <code>ble_services</code>.</li>
      </ul>
    </div>
    <div>
      <div class="cl-ver">v3.3.0 <span>2026-12-08</span></div>
      <ul>
        <li>Nuevo servicio <strong>BLE RSC (<code>0x1814</code> &ndash; Running Speed &amp; Cadence / Footpod)</strong> en paralelo a FTMS para relojes Garmin/Coros/Suunto/Polar y apps como WorkOutDoors.</li>
        <li>Nuevo apartado <strong>Informaci&oacute;n del Hardware</strong> en Web UI + endpoint <code>GET /api/hardware</code> y CLI <code>hwinfo</code> (marca, modelo, firmware consola, serie, unidades, od&oacute;metro de f&aacute;brica, capabilities CSAFE y detalles del ESP32/BLE).</li>
      </ul>
    </div>
    <div>
      <div class="cl-ver">v3.2.1 <span>2026-12-08</span></div>
      <ul>
        <li>Corregido enlace a <code>CHANGELOG.md</code> en GitHub apuntando a la rama <code>master</code>.</li>
      </ul>
    </div>
    <div>
      <div class="cl-ver">v3.2.0 <span>2026-12-08</span></div>
      <ul>
        <li>Web UI mejorada con badge de versi&oacute;n, desplegable de Changelog y enlace directo a GitHub.</li>
        <li>Panel de controles t&aacute;ctiles en Web UI: flechas de velocidad/inclinaci&oacute;n y botones Start / Pause / STOP.</li>
        <li>Badges de clientes BLE simult&aacute;neos (0/2) y modo FTMS activo (Solo-Lectura / Control).</li>
      </ul>
    </div>
    <div>
      <div class="cl-ver">v3.1.3 <span>2026-12-08</span></div>
      <ul>
        <li>Modo FTMS Telemetr&iacute;a Solo-Lectura por defecto (<code>ftms control on|off</code> en NVS) para compatibilidad limpia con Kinni/Zwift/Watchletic.</li>
        <li>Multiconexi&oacute;n BLE simult&aacute;nea para hasta 2 dispositivos (tablet + reloj).</li>
        <li>Interpolaci&oacute;n suave de distancia metro a metro sincronizada con los pasos de 10 m de CSAFE.</li>
        <li>Secuencia segura FitLinxx <code>GOIDLE &rarr; GOHAVEID &rarr; GOINUSE</code> en <code>goInUse()</code>.</li>
      </ul>
    </div>
    <div>
      <div class="cl-ver">v3.1.2 <span>2026-12-08</span></div>
      <ul>
        <li>Correcci&oacute;n verificada en vivo de unidad de inclinaci&oacute;n Life Fitness CLST (<code>0x4C = 0.1%</code>, <code>0x4B = 0.01%</code>).</li>
        <li>Limpieza del polling CSAFE omitiendo comandos no soportados (<code>0xA7</code>) y redundantes (<code>0x80</code>).</li>
      </ul>
    </div>
    <div>
      <div class="cl-ver">v3.1.1 <span>2026-12-08</span></div>
      <ul>
        <li>Lectura real de velocidad habilitada en estado local Quick Start (<code>0x09 OFFLINE</code>).</li>
        <li>Estabilidad Wi-Fi + BLE (advertising 100&ndash;150 ms a +3 dBm, pausa BLE en OTA) y endpoint HTTP OTA <code>POST /api/ota</code>.</li>
        <li>Comandos de diagn&oacute;stico <code>probe</code> y <code>raw &lt;hex&gt;</code>.</li>
      </ul>
    </div>
    <div>
      <div class="cl-ver">v3.1.0 <span>2026-12-06</span></div>
      <ul>
        <li>Arquitectura PlatformIO + NimBLE 2.x + cola FreeRTOS + Consola Web, Telnet, mDNS, OTA y NVS.</li>
      </ul>
    </div>
    <div>
      <a class="gh-link" href="https://github.com/diegoosorno/csafe-to-ble-esp32-bridge/blob/master/CHANGELOG.md" target="_blank" rel="noopener">Ver CHANGELOG.md completo en GitHub &#8599;</a>
    </div>
  </div>
</details>

<section class="grid">
  <div class="card"><div class="lbl">Velocidad</div><div class="val" id="vSpd">0.00 km/h</div><div class="sub" id="vSpdMph">0.00 mph</div></div>
  <div class="card"><div class="lbl">Inclinaci&oacute;n</div><div class="val" id="vInc">0.0 %</div><div class="sub" id="vState">OFFLINE</div></div>
  <div class="card"><div class="lbl">Distancia</div><div class="val" id="vDst">0.00 km</div><div class="sub" id="vDstM">0 m</div></div>
  <div class="card"><div class="lbl">Tiempo</div><div class="val" id="vTim">00:00:00</div><div class="sub" id="vCal">0 kcal</div></div>
  <div class="card"><div class="lbl">Ritmo Card&iacute;aco</div><div class="val" id="vHr">0 bpm</div><div class="sub" id="vPwr">0 W</div></div>
  <div class="card"><div class="lbl">Unidades CSAFE</div><div class="val" style="font-size:.95rem" id="vUnits">--</div><div class="sub" id="vPkts">RX:0 ERR:0</div></div>
</section>

<section class="ctrl-panel">
  <div class="ctrl-box">
    <div class="lbl">Control de Velocidad (km/h)</div>
    <div class="ctrl-row">
      <button class="step-btn" onclick="stepSpeed(-0.5)" title="Bajar 0.5 km/h">&#9660; 0.5</button>
      <button class="step-btn" onclick="stepSpeed(-0.1)" title="Bajar 0.1 km/h">&#9660; 0.1</button>
      <div class="ctrl-val" id="cSpd">0.0</div>
      <button class="step-btn" onclick="stepSpeed(0.1)" title="Subir 0.1 km/h">&#9650; 0.1</button>
      <button class="step-btn" onclick="stepSpeed(0.5)" title="Subir 0.5 km/h">&#9650; 0.5</button>
    </div>
    <div class="ctrl-note" id="ctrlHint">Rango 0.8 &ndash; 20.0 km/h (en consola CLST requiere soporte de escritura CSAFE o modo Simulador).</div>
  </div>

  <div class="ctrl-box">
    <div class="lbl">Control de Inclinaci&oacute;n (%)</div>
    <div class="ctrl-row">
      <button class="step-btn" onclick="stepIncline(-1.0)" title="Bajar 1.0%">&#9660; 1.0</button>
      <button class="step-btn" onclick="stepIncline(-0.5)" title="Bajar 0.5%">&#9660; 0.5</button>
      <div class="ctrl-val" id="cInc">0.0%</div>
      <button class="step-btn" onclick="stepIncline(0.5)" title="Subir 0.5%">&#9650; 0.5</button>
      <button class="step-btn" onclick="stepIncline(1.0)" title="Subir 1.0%">&#9650; 1.0</button>
    </div>
    <div class="ctrl-note">Rango 0.0 &ndash; 15.0 % en pasos de 0.5 %.</div>
  </div>

  <div class="ctrl-box">
    <div class="lbl">Control de Sesi&oacute;n</div>
    <div class="session-btns">
      <button class="success" onclick="sendCmd('inuse')">&#9654; Start</button>
      <button class="warn-btn" onclick="sendCmd('ready')">&#9208; Pause</button>
      <button class="danger" onclick="sendCmd('stop')">&#9632; STOP</button>
    </div>
    <div class="ctrl-note" id="cmdFeedback">Listo. Start usa secuencia segura GOIDLE &rarr; GOHAVEID &rarr; GOINUSE.</div>
  </div>
</section>

<details class="hw-panel" open>
  <summary>
    <span>Informaci&oacute;n del Hardware y Capacidades</span>
    <span id="hwSummary" style="color:var(--muted);font-weight:400">Cargando... &#9662;</span>
  </summary>
  <div class="hw-grid">
    <div class="hw-sec">
      <h3>Caminadora (CSAFE)</h3>
      <div class="hw-kv">
        <div class="hw-k">Marca</div><div class="hw-v" id="hwMfg">--</div>
        <div class="hw-k">Tipo / Modelo</div><div class="hw-v" id="hwModel">--</div>
        <div class="hw-k">Firmware Consola</div><div class="hw-v" id="hwVer">--</div>
        <div class="hw-k">N&ordm; de Serie</div><div class="hw-v" id="hwSer">--</div>
        <div class="hw-k">Sistema Unidades</div><div class="hw-v" id="hwUnit">--</div>
        <div class="hw-k">Od&oacute;metro F&aacute;brica</div><div class="hw-v" id="hwOdo">--</div>
        <div class="hw-k">Programa / Nivel</div><div class="hw-v" id="hwProg">--</div>
      </div>
    </div>
    <div class="hw-sec">
      <h3>Puente ESP32 &amp; Perfiles BLE</h3>
      <div class="hw-kv">
        <div class="hw-k">Chip / CPU</div><div class="hw-v" id="hwChip">--</div>
        <div class="hw-k">Flash / Heap</div><div class="hw-v" id="hwMem">--</div>
        <div class="hw-k">Uptime</div><div class="hw-v" id="hwUp">--</div>
        <div class="hw-k">MAC Wi-Fi</div><div class="hw-v" id="hwMac">--</div>
        <div class="hw-k">Perfiles BLE</div><div class="hw-v" id="hwBleSvc">--</div>
        <div class="hw-k">Modo FTMS</div><div class="hw-v" id="hwFtmsMode">--</div>
        <div class="hw-k">Clientes BLE</div><div class="hw-v" id="hwBleMax">--</div>
        <div class="hw-k">Perfil Usuario</div><div class="hw-v" id="hwUser">--</div>
      </div>
    </div>
    <div class="hw-sec">
      <h3>Capabilities CSAFE Detectadas</h3>
      <div class="caps" id="hwCaps"><span class="cap">Consultando...</span></div>
    </div>
  </div>
  <div class="hw-actions">
    <button class="primary" onclick="refreshHardware()">Actualizar Hardware (hwinfo)</button>
  </div>
</details>

<section class="toolbar">
  <button class="primary" onclick="sendCmd('debug hex on')">HEX ON</button>
  <button onclick="sendCmd('debug hex off')">HEX OFF</button>
  <button onclick="sendCmd('ping')">Ping</button>
  <button onclick="sendCmd('poll')">Poll</button>
  <button class="primary" onclick="sendCmd('probe')">Probe</button>
  <button onclick="sendCmd('info')">Info</button>
  <button onclick="sendCmd('sim on')">Sim ON</button>
  <button onclick="sendCmd('sim off')">Sim OFF</button>
  <button onclick="clearView()">Limpiar pantalla</button>
</section>

<div id="logbox">Conectando con ESP32...</div>

<form class="cmdbar" onsubmit="submitInput(event)">
  <input id="cmdInput" type="text" placeholder="Comando CLI (ej: help, probe, raw 91, speed 6.5, ftms control on|off)..." autocomplete="off">
  <button class="primary" type="submit">Enviar</button>
</form>

<script>
let logSeq = 0;
const logEl = document.getElementById('logbox');
let firstLoad = true;
let curSpeed = 0.0;
let curIncline = 0.0;
let cmdInFlight = 0;
let pollAbort = null;
let wantHwRefresh = true;
let lastHwFetchMs = 0;

function setBadge(id, text, cls){
  const el = document.getElementById(id);
  el.textContent = text;
  el.className = 'badge ' + (cls || '');
}

async function fetchBgJson(url, timeoutMs){
  if(cmdInFlight > 0) return null;
  const ctrl = new AbortController();
  pollAbort = ctrl;
  const timer = setTimeout(() => ctrl.abort(), timeoutMs || 6000);
  try{
    const r = await fetch(url, { signal: ctrl.signal });
    if(!r.ok) return null;
    return await r.json();
  }catch(e){
    return null;
  }finally{
    clearTimeout(timer);
    if(pollAbort === ctrl) pollAbort = null;
  }
}

async function pollTelemetry(){
  const d = await fetchBgJson('/api/telemetry', 6000);
  if(!d) return;
  curSpeed = Number(d.speed_kmh || 0);
  curIncline = Number(d.incline_pct || 0);
  if(d.fw){
    setBadge('bFw', 'v' + d.fw, 'acc');
    document.getElementById('clTitle').textContent = 'Changelog \u2014 v' + d.fw;
  }
  setBadge('bMode', 'Modo: ' + (d.mode || '').toUpperCase(), d.mode==='sim' ? 'warn' : '');
  setBadge('bLink', 'CSAFE: ' + (d.connected ? 'ON' : 'OFF'), d.connected ? 'ok' : 'err');
  const bleClients = (typeof d.ble_clients === 'number') ? d.ble_clients : (d.ble_connected ? 1 : 0);
  setBadge('bBle',  'BLE: ' + bleClients + '/2', bleClients > 0 ? 'ok' : '');
  const ftmsMode = d.ftms_mode || (d.ftms_control ? 'full' : 'off');
  if(ftmsMode === 'incline'){
    setBadge('bFtms', 'FTMS: Inclinacion', 'ok');
  } else if(ftmsMode === 'full'){
    setBadge('bFtms', 'FTMS: Control Full', 'warn');
  } else {
    setBadge('bFtms', 'FTMS: Telemetria', 'acc');
  }
  setBadge('bRsc',  'RSC: ' + (d.rsc_enabled === false ? 'OFF' : 'ON'), d.rsc_enabled === false ? '' : 'ok');
  setBadge('bWifi', 'RSSI: ' + (d.wifi_rssi || 0) + ' dBm', '');
  setBadge('bHeap', 'Heap: ' + Math.round((d.free_heap || 0)/1024) + ' KB', '');
  document.getElementById('vSpd').textContent = curSpeed.toFixed(2) + ' km/h';
  document.getElementById('vSpdMph').textContent = (d.speed_mph || 0).toFixed(2) + ' mph';
  document.getElementById('vInc').textContent = curIncline.toFixed(1) + ' %';
  document.getElementById('cSpd').textContent = curSpeed.toFixed(1);
  document.getElementById('cInc').textContent = curIncline.toFixed(1) + '%';
  document.getElementById('vState').textContent = (d.state || '--') + ' (prev:' + (d.prev || '--') + ')';
  document.getElementById('vDst').textContent = (d.distance_km || 0).toFixed(2) + ' km';
  document.getElementById('vDstM').textContent = (d.distance_m || 0) + ' m';
  document.getElementById('vTim').textContent = d.time || '00:00:00';
  document.getElementById('vCal').textContent = (d.calories || 0) + ' kcal';
  document.getElementById('vHr').textContent = (d.heart_rate || 0) + ' bpm';
  document.getElementById('vPwr').textContent = (d.power_w || 0) + ' W';
  document.getElementById('ctrlHint').textContent = (d.mode === 'sim')
    ? 'Modo SIMULADOR activo: velocidad e inclinacion responden al instante.'
    : 'CLST real: inicia con Start + Intro (estado IN_USE) para control real de inclinacion en vivo (velocidad y parada desde teclado fisico).';
  if(d.units){
    document.getElementById('vUnits').textContent = 'S:' + d.units.spd + ' G:' + d.units.grd + ' D:' + d.units.dst;
  }
  document.getElementById('vPkts').textContent = 'RX:' + (d.rx_pkts||0) + ' ERR:' + (d.chk_errs||0) + ' TO:' + (d.timeouts||0);
}

async function pollLogs(){
  const d = await fetchBgJson('/api/logs?since=' + logSeq, 6000);
  if(!d) return;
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
}

async function sendCmd(cmd){
  if(!cmd) return;
  const fb = document.getElementById('cmdFeedback');
  if(fb) fb.textContent = 'Enviando: ' + cmd + ' ...';
  cmdInFlight++;
  if(pollAbort){
    try{ pollAbort.abort(); }catch(e){}
  }
  const ctrl = new AbortController();
  const timer = setTimeout(() => ctrl.abort(), 12000);
  try{
    const r = await fetch('/api/cmd?c=' + encodeURIComponent(cmd), { method: 'POST', signal: ctrl.signal });
    if(fb) fb.textContent = r.ok ? ('OK: ' + cmd) : ('Error HTTP ' + r.status + ': ' + cmd);
  }catch(e){
    if(fb) fb.textContent = 'Timeout enviando: ' + cmd;
  }finally{
    clearTimeout(timer);
    cmdInFlight = Math.max(0, cmdInFlight - 1);
  }
}

function stepSpeed(delta){
  let next = curSpeed + delta;
  if(delta > 0 && curSpeed < 0.8){
    next = 0.8;
  } else if(delta < 0 && next < 0.8){
    next = 0.0;
  }
  next = Math.max(0.0, Math.min(20.0, Math.round(next * 10) / 10));
  curSpeed = next;
  document.getElementById('cSpd').textContent = next.toFixed(1);
  sendCmd('speed ' + next.toFixed(1));
}

function stepIncline(delta){
  let next = Math.max(0.0, Math.min(15.0, Math.round((curIncline + delta) * 10) / 10));
  curIncline = next;
  document.getElementById('cInc').textContent = next.toFixed(1) + '%';
  sendCmd('incline ' + next.toFixed(1));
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

function fmtUptime(s){
  const h = Math.floor(s/3600), m = Math.floor((s%3600)/60), sec = s%60;
  return h + 'h ' + String(m).padStart(2,'0') + 'm ' + String(sec).padStart(2,'0') + 's';
}

async function pollHardware(){
  const h = await fetchBgJson('/api/hardware', 8000);
  if(!h) return;
  lastHwFetchMs = Date.now();
  wantHwRefresh = false;
  const tm = h.treadmill || {};
  const br = h.bridge || {};
  document.getElementById('hwSummary').textContent =
    (tm.manufacturer || 'Sin detectar') + (tm.odometer_km ? (' \u2022 ' + Number(tm.odometer_km).toLocaleString('es-MX', {maximumFractionDigits:2}) + ' km') : '') + ' \u25BE';
  document.getElementById('hwMfg').textContent = tm.has_version ? (tm.manufacturer + ' (' + tm.mfg_hex + ')') : 'Sin respuesta';
  document.getElementById('hwModel').textContent = tm.has_version ? (tm.device_type + ' \u2022 Model ' + tm.model_hex) : '--';
  document.getElementById('hwVer').textContent = tm.has_version ? tm.console_fw : '--';
  document.getElementById('hwSer').textContent = tm.serial || '--';
  document.getElementById('hwUnit').textContent = tm.has_units ? tm.units_str : '--';
  document.getElementById('hwOdo').textContent = tm.has_odometer ? (Number(tm.odometer_km).toLocaleString('es-MX', {minimumFractionDigits:2, maximumFractionDigits:2}) + ' km (' + tm.odometer_unit + ')') : '--';
  document.getElementById('hwProg').textContent = tm.has_program ? ('ID ' + tm.program_id + ' / Nivel ' + tm.program_level) : '--';

  document.getElementById('hwChip').textContent = (br.chip || 'ESP32') + ' @ ' + (br.cpu_mhz || 240) + ' MHz';
  document.getElementById('hwMem').textContent = (br.flash_mb || 4) + ' MB Flash \u2022 ' + Math.round((br.free_heap || 0)/1024) + ' KB RAM libre';
  document.getElementById('hwUp').textContent = fmtUptime(br.uptime_sec || 0);
  document.getElementById('hwMac').textContent = br.wifi_mac || '--';
  document.getElementById('hwBleSvc').textContent = (br.ble_services || []).join(' + ');
  const hwMode = br.ftms_mode || (br.ftms_control ? 'full' : 'off');
  document.getElementById('hwFtmsMode').textContent =
    hwMode === 'incline' ? 'Telemetria + Inclinacion Auto (CLST)' :
    (hwMode === 'full' ? 'Control Completo (Simulador)' : 'Telemetria Solo-Lectura');
  document.getElementById('hwBleMax').textContent = (br.ble_clients || 0) + ' / ' + (br.ble_max_clients || 2);
  document.getElementById('hwUser').textContent = (br.user_weight_kg || 70) + ' kg \u2022 ' + (br.user_age || 35) + ' a\u00f1os \u2022 ' + (br.user_gender || 'M');

  const capEl = document.getElementById('hwCaps');
  const caps = tm.capabilities || {};
  const labels = [
    ['version','GETVERSION 0x91'],['units','GETUNITS 0x93'],['serial','GETSERIAL 0x94'],
    ['odometer','GETODOMETER 0x9B'],['program','GETPROGRAM 0xA4'],['speed','GETSPEED 0xA5'],
    ['grade','GETGRADE 0xA8'],['time','GETTTIME 0xA0'],['distance','GETHORIZONTAL 0xA1'],
    ['calories','GETCALORIES 0xA3'],['heart_rate','GETHRCUR 0xB0'],['mets','GETMETS 0xB3'],
    ['power','GETPOWER 0xB4'],['pace','GETPACE 0xA6'],['cadence','GETCADENCE 0xA7'],
    ['vertical','GETVERTICAL 0xA2'],['error_code','GETERROR 0x9C']
  ];
  capEl.innerHTML = labels.map(([k,lbl]) =>
    '<span class="cap ' + (caps[k] ? 'on' : '') + '">' + (caps[k] ? '\u2713 ' : '\u2717 ') + lbl + '</span>'
  ).join('');
}

async function refreshHardware(){
  await sendCmd('hwinfo');
  wantHwRefresh = true;
}

const sleep = ms => new Promise(r => setTimeout(r, ms));

async function pollLoop(){
  while(true){
    if(cmdInFlight === 0){
      await pollTelemetry();
    }
    if(cmdInFlight === 0){
      await pollLogs();
    }
    if(cmdInFlight === 0 && (wantHwRefresh || (Date.now() - lastHwFetchMs) > 45000)){
      await pollHardware();
    }
    await sleep(cmdInFlight > 0 ? 150 : 900);
  }
}

pollLoop();
</script>
</body>
</html>)rawliteral";

} // namespace

WiFiDebugServer::WiFiDebugServer()
    : _webServer(HTTP_PORT),
      _telnetServer(TELNET_PORT),
      _onCommand(nullptr),
      _onTelemetry(nullptr),
      _onHardware(nullptr),
      _onOtaState(nullptr),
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

    _webServer.on("/api/hardware", HTTP_GET, [this]() {
        String payload = _onHardware ? _onHardware() : "{}";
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

    _webServer.on("/api/ota", HTTP_POST,
        [this]() {
            bool ok = !Update.hasError();
            _otaInProgress = false;
            if (!ok && _onOtaState) _onOtaState(false);
            _webServer.send(ok ? 200 : 500, "application/json",
                            ok ? "{\"ok\":true,\"msg\":\"OTA OK, rebooting\"}"
                               : "{\"ok\":false,\"msg\":\"OTA failed\"}");
            if (ok) {
                delay(300);
                ESP.restart();
            }
        },
        [this]() {
            HTTPUpload& upload = _webServer.upload();
            if (upload.status == UPLOAD_FILE_START) {
                _otaInProgress = true;
                if (_onOtaState) _onOtaState(true);
                DebugLog::printf("[HTTP-OTA] Inicio: %s", upload.filename.c_str());
                if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
                    DebugLog::printf("[HTTP-OTA] Error begin: %s", Update.errorString());
                }
            } else if (upload.status == UPLOAD_FILE_WRITE) {
                if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
                    DebugLog::printf("[HTTP-OTA] Error write: %s", Update.errorString());
                }
            } else if (upload.status == UPLOAD_FILE_END) {
                if (Update.end(true)) {
                    DebugLog::printf("[HTTP-OTA] OK (%u bytes). Reiniciando...", (unsigned int)upload.totalSize);
                } else {
                    DebugLog::printf("[HTTP-OTA] Error end: %s", Update.errorString());
                }
            } else if (upload.status == UPLOAD_FILE_ABORTED) {
                Update.abort();
                _otaInProgress = false;
                if (_onOtaState) _onOtaState(false);
                DebugLog::println("[HTTP-OTA] Abortado.");
            }
        }
    );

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
    ArduinoOTA.setTimeout(5000);
    ArduinoOTA.onStart([this]() {
        _otaInProgress = true;
        if (_onOtaState) _onOtaState(true);
        DebugLog::println("[OTA] Iniciando actualizacion de firmware por Wi-Fi...");
    });
    ArduinoOTA.onEnd([this]() {
        _otaInProgress = false;
        DebugLog::println("[OTA] Actualizacion completada. Reiniciando ESP32...");
    });
    ArduinoOTA.onError([this](ota_error_t error) {
        _otaInProgress = false;
        if (_onOtaState) _onOtaState(false);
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
