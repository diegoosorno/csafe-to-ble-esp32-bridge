# Changelog

Todos los cambios relevantes del puente **CSAFE a BLE FTMS (ESP32)** se documentan en este archivo.

Repositorio oficial: [diegoosorno/csafe-to-ble-esp32-bridge](https://github.com/diegoosorno/csafe-to-ble-esp32-bridge)

---

## [3.6.0] - 2026-12-08
### Añadido
- **Nuevo modo FTMS `ftms control incline` (`FtmsControlMode::INCLINE_ONLY`):**
  - Verificado en vivo byte a byte en **Life Fitness CLST-DMHXX-01 (`v1.90`)** que al iniciar la sesión vía CSAFE (`Start` + `Intro` → estado **`IN_USE 0x05`**), el comando **`SETGRADE (0x28, unidad 0x4C + 0x80)`** mueve la inclinación física en tiempo real mientras caminas/corres (`0.0% → 2.0% → 0.0%`), mientras `SETSPEED (0x25)` solo se acepta como preajuste en `IDLE` y `0x87`/`0x86`/`0x82`/`0x81` no detienen el motor.
  - `0x2ACC` declara honestamente **`Target Settings = 0x00000002`** (`speedTarget=false`, `inclineTarget=true`), permitiendo que **Zwift, Kinni, Kinomap y Rouvy** controlen automáticamente la pendiente real de la caminadora.
  - `0x2AD9` Control Point acepta `Request Control (0x00)` y `Set Target Incline (0x03)`, respondiendo `0x02 NOT_SUPPORTED` a velocidad/start/stop/pause/reset para evitar *timeouts* CSAFE y no sacar a la consola del estado `IN_USE (0x05)`.
- **Selector persistente de 3 modos en NVS (`ftms control off|incline|on` y `ftms status`):** `off` (solo telemetría), `incline` (telemetría + inclinación automática real en CLST) y `on`/`full` (control completo para simulador `sim on`).
- Campo `"ftms_mode"` en `/api/telemetry` y `/api/hardware`, badge diferenciado en la Web UI (`FTMS: Inclinacion`) y prueba unitaria en `test/test_protocol/test_main.cpp`.

---

## [3.5.0] - 2026-12-08
### Añadido
- **Superficie Bluetooth SIG FTMS v1.0 completa (7/7 características) para Kinni:**
  - Nueva característica **`0x2AD3` Training Status** (`READ | NOTIFY`) con sincronización automática de estados (`0x01 Idle`, `0x0E Pre-Workout`, `0x0D Manual Mode`, `0x0F Post-Workout`).
  - Eventos autónomos en **`0x2ADA` Fitness Machine Status** al detectar inicios, pausas o paradas desde la consola física o desde el Control Point, con separación de `15 ms` tras la indicación `0x2AD9` para evitar pérdidas en Android/Kinni.
- **Validación exacta entera de rangos (`isSpeedRawValid` / `isInclineRawValid`)** en `lib/protocol/ftms_packet.h/.cpp` y nuevas pruebas unitarias en `test/test_protocol/test_main.cpp`.

### Corregido
- **Telemetría `0x2ACD` (y RSC `0x2A53`) limpia en reposo:** cero estricto de velocidad, distancia, calorías y tiempo en `IDLE`/`READY`/`HAVE_ID`/`ERROR` (elimina la fuga del tiempo objetivo `00:30:00` = `1800 s` de la consola Life Fitness) y filtrado del falso `0.80 km/h` previo a pulsar Intro en `IN_USE`.
- **Conformidad Bluetooth SIG FTMS v1.0 en `0x2ACD`:** cálculo real del **Ramp Angle Setting** (`atan(grade/100)` en `0.1°`) y uso de sentinels `0xFFFF`/`0xFF` (*Data Not Available*) en tasa calórica por hora/minuto cuando no hay tasa válida.
- **Control Point `0x2AD9` estricto y 100% honesto (Kinni Stage 3.8):**
  - Verificación estricta de `Request Control (0x00)` activada por defecto (`0x05 Control Not Permitted` si no se solicitó control).
  - En modo Telemetría Solo-Lectura (`ftms control off`, recomendado para Life Fitness CLST real), `0x2AD9` acepta `Request Control` para un *handshake* limpio y responde `0x02 Op Code Not Supported` a todos los comandos de control/objetivo, evitando bloqueos, avisos de peso y *timeouts* CSAFE.
- **Simulador (`TreadmillSimulator`) listo para Kinni FTMS Checker (`sim on` + `ftms control on`):** `Set Speed` en reposo o tras `Stop` ya no arranca el tapiz sin `Start`, `Pause`/`Resume` conservan velocidad y métricas acumuladas, `Stop` reinicia acumuladores preservando inclinación y `Reset` limpia todo.
- **Fallback de parada CSAFE (`CSAFEMaster::stopBelt()`):** si `SETSPEED 0` / `GOFINISHED` / `GOIDLE` son bloqueados por la consola en `MANUAL`, recurre a `CSAFE_RESET (0x81)`.

---

## [3.4.1] - 2026-12-08
### Corregido
- **Prioridad inmediata de botones en la Web UI (`src/wifi_debug.cpp`):** reemplazados los tres `setInterval` paralelos por un único bucle HTTP secuencial (`pollLoop`) con `AbortController`; al pulsar `Start`, `Pause`, `STOP` o las flechas, se cancela cualquier *poll* en vuelo para que `POST /api/cmd` llegue de inmediato al `WebServer` mono-hilo del ESP32.
- **Evitar relanzar `goInUse()` en `OFFLINE (0x09)` (`src/main.cpp`):** `SET_SPEED` desde BLE ya no intenta enviar `goInUse()` si la caminadora está corriendo en modo *Quick Start* (`OFFLINE`).

---

## [3.4.0] - 2026-12-08
### Añadido
- **Secuencia atómica de arranque FitLinxx (`CSAFEMaster::goInUse()`):** ejecuta `GOIDLE (0x82)` → `GOHAVEID (0x83)` → **`SETUSERINFO (0x2B + 0x80)`** → `GOINUSE (0x85)` en `<300 ms` directamente en UART2, enviando el peso en kg (`0x27`), edad y género para evitar el aviso de peso manual en la consola Life Fitness CLST.
- **Perfil de usuario persistente en NVS:** valores por defecto `70 kg`, `35 años`, `M`, configurables mediante `user set <kg> [edad] [M|F]` y `user status`, y visibles en la tarjeta de **Información del Hardware** de la Web UI (`/api/hardware`).
- **ACK inmediato en comandos largos de escritura CSAFE:** anexado `CSAFE_GETSTATUS_CMD (0x80)` al final de `SETSPEED (0x25)`, `SETGRADE (0x28)` y `SETUSERINFO (0x2B)` tras verificar en hardware real que la consola Life Fitness CLST ejecuta dichos comandos y responde `PREV_OK` al instante cuando incluye `0x80`.

### Mejorado
- Potencia de transmisión BLE restaurada a `+3 dBm` (manteniendo `0x2AD4`/`0x2AD5`/`0x2AD9` presentes para Kinni) para recuperar la fluidez de la API HTTP/Web UI y OTA por Wi-Fi.

---

## [3.3.2] - 2026-12-08
### Corregido
- **Compatibilidad de conexión con Kinni:** las características FTMS `0x2AD4` (Speed Range), `0x2AD5` (Incline Range) y `0x2AD9` (Control Point) se mantienen siempre expuestas en la tabla GATT incluso en modo Telemetría Solo-Lectura (`ftms_control=false`), aceptando `Request Control`/`Start`/`Stop` y respondiendo `NOT_SUPPORTED (0x02)` a `SetSpeed`/`SetIncline` en coherencia con `0x2ACC`.
- **Estabilidad del enlace BLE:** potencia NimBLE ajustada de `+3 dBm` a `+6 dBm` para evitar desconexiones por *Supervision Timeout* (`reason=520`).

---

## [3.3.1] - 2026-12-08
### Corregido
- Ampliado el buffer de serialización de `buildWebHardwareJSON()` (`960` → `1280` bytes) en `src/main.cpp` para evitar el truncado al final de `/api/hardware`.

---

## [3.3.0] - 2026-12-08
### Añadido
- **Servicio BLE RSC (`0x1814` — Running Speed and Cadence / Footpod)** en paralelo a FTMS (`0x1826`):
  - Nuevo serializador portable `lib/protocol/rsc_packet.h/.cpp` (`0x2A53` RSC Measurement 8B, `0x2A54` RSC Feature `0x0006`, `0x2A5D` Sensor Location `0x00`).
  - Anuncio BLE dual (`0x1826` + `0x1814` dentro del límite de 31 bytes) y notificaciones simultáneas a 2 Hz para relojes deportivos (Garmin, Coros, Suunto, Polar) y apps como WorkOutDoors / iSmoothRun / Zwift Run.
- **Apartado "Información del Hardware" en Web UI (`src/wifi_debug.cpp`, `GET /api/hardware`):**
  - Muestra marca, tipo de equipo, modelo, firmware de consola, número de serie, sistema de unidades, odómetro de fábrica (km), programa/nivel, chips de capacidades CSAFE detectadas en vivo y detalles del puente ESP32 + perfiles BLE.
  - Consulta automática al detectar enlace CSAFE + refresco del odómetro cada 60 s + comando CLI `hwinfo` y botón "Actualizar Hardware".
- Pruebas unitarias en `test/test_protocol/test_main.cpp` para `rsc_packet` y parseo real de `GETVERSION` / `GETUNITS` / `GETODOMETER`.

---

## [3.2.1] - 2026-12-08
### Corregido
- Corregido el enlace a `CHANGELOG.md` dentro de la Web UI para apuntar a la rama `master` del repositorio en GitHub.

---

## [3.2.0] - 2026-12-08
### Añadido
- **Web UI enriquecida (`src/wifi_debug.cpp`):**
  - Badge de versión de firmware en vivo en el encabezado (`v3.2.0-PIO-NIMBLE-WIFI`).
  - Desplegable interactivo de **Changelog** embebido en `PROGMEM` con historial de versiones.
  - Enlace directo al repositorio de **GitHub** y a `CHANGELOG.md`.
  - Panel táctil de **Controles de Caminadora**: flechas `▲/▼` para ajustar velocidad (`±0.1` / `±0.5 km/h`), inclinación (`±0.5%` / `±1.0%`) y botones de sesión (`Start`, `Pause`, `STOP`).
  - Badges en vivo de clientes BLE simultáneos (`0/2`, `1/2`, `2/2`) y modo FTMS activo (`Telemetría` / `Control`).
- Documentación de historial por versión en `CHANGELOG.md` y actualización de `README.md` y `docs/tareas.md`.

### Mejorado
- Prevención de peticiones HTTP superpuestas en la Web UI (`telemBusy` / `logsBusy`) para mayor fluidez del servidor embebido.

---

## [3.1.3] - 2026-12-08
### Añadido
- **Modo FTMS Telemetría Solo-Lectura por defecto** (`Target Settings = 0x00000000`, sin exponer Control Point ni Target Ranges), acorde al bloqueo de seguridad UL de `SETSPEED`/`SETGRADE` verificado en la Life Fitness CLST-DMHXX-01.
- Comando CLI persistente en NVS `ftms control on|off` y comando `reboot`.
- **Multiconexión BLE simultánea (hasta 2 clientes)** aprovechando `CONFIG_BT_NIMBLE_MAX_CONNECTIONS=2` (ej. tablet con Zwift/Kinni + reloj con Watchletic).
- **Interpolación suave de distancia metro a metro** en `CSAFEMaster`, sincronizada con los saltos de `0.01 km` (10 m) de la consola sin retroceder nunca (elimina el aviso `Distance: stuck` en Kinni).
- Secuencia segura FitLinxx `GOIDLE (0x82) → GOHAVEID (0x83) → GOINUSE (0x85)` en `CSAFEMaster::goInUse()`.

### Corregido
- El Control Point FTMS (cuando está habilitado) ahora devuelve el resultado real (`Operation Failed`) si CSAFE hace timeout, en lugar de reportar `Success` falsamente.

---

## [3.1.2] - 2026-12-08
### Corregido
- **Escala de inclinación FitLinxx verificada en hardware real (`A8 03 14 00 4C` = `2.0%`):** corregidos `CSAFE_UNIT_GRADE_PCT_0_1 = 0x4C` (1 decimal) y `CSAFE_UNIT_GRADE_PCT_0_01 = 0x4B` (2 decimales) en `lib/protocol/csafe_protocol.h`.
- Limpieza del batch de `pollAllMetrics()` omitiendo `0x80` (redundante) y `0xA7` (cadencia no soportada por la consola).
- Añadida prueba unitaria de regresión con la trama hexadecimal real capturada de la Life Fitness CLST-DMHXX-01 (`test/test_protocol/test_main.cpp`).

---

## [3.1.1] - 2026-12-08
### Añadido
- Endpoint **HTTP OTA (`POST /api/ota`)** usando `Update.h` para actualizaciones Wi-Fi rápidas y resistentes sin cortes (~15 s).
- Comandos CLI **`probe`** (sondeo individual de comandos CSAFE con botón en Web UI) y **`raw <hex...>`** (envío de tramas CSAFE crudas).
- Pausa automática del *advertising* BLE durante actualizaciones OTA (`ArduinoOTA` y `/api/ota`) y `ArduinoOTA.setTimeout(5000)`.

### Corregido
- **Lectura de velocidad durante Quick Start:** habilitada la decodificación y transmisión FTMS de velocidad en estado `0x09 (OFFLINE)`, que es el estado reportado por la Life Fitness CLST durante sesiones iniciadas manualmente desde la consola.
- **Coexistencia Wi-Fi + BLE:** *advertising* NimBLE espaciado a `100–150 ms` a `+3 dBm` para evitar saturación de la radio de 2.4 GHz.

---

## [3.1.0] - 2026-12-06
### Añadido
- Logger unificado thread-safe con buffer circular en RAM (`DebugLog`).
- Servidor de debug remoto por Wi-Fi (`WiFiDebugServer`): Consola Web, Telnet puerto 23, mDNS (`lifefitness-bridge.local`), ArduinoOTA y almacenamiento de credenciales en NVS (`Preferences`).
- Partición `min_spiffs.csv` (1.9 MB OTA) y entorno `esp32dev_ota` en `platformio.ini`.

---

## [3.0.0] - 2026-12-06
### Cambiado
- Consolidación completa en **PlatformIO + NimBLE-Arduino 2.x**.
- Extracción de codec portable C++ (`lib/protocol/`), cola FreeRTOS para desacoplar Core 0 (BLE) de Core 1 (UART2), decodificación FitLinxx de unidades, simulador físico integrado y suite de pruebas Unity C++.
