# Puente CSAFE a BLE FTMS + RSC para Caminadora Life Fitness (CLST-DMHXX-01)

Pasarela inalámbrica sobre **PlatformIO + ESP32 WROOM-32 + NimBLE-Arduino 2.x** que conecta una caminadora **Life Fitness CLST-DMHXX-01** a través de su puerto RJ45 **P9/P10** (**FitLinxx CSAFE** sobre RS-232 con transceptor **MAX3232**) y la expone simultáneamente por Bluetooth Low Energy como:

- **BLE FTMS (`0x1826` – Fitness Machine Service v1.0):** velocidad, inclinación, distancia fluida, tiempo, calorías y frecuencia cardíaca.
- **BLE RSC (`0x1814` – Running Speed & Cadence / Footpod):** velocidad de alta precisión (`1/256 m/s`), distancia acumulada en decímetros y estado *Walking/Running*.
- **Dashboard Web, API REST, Telnet y HTTP OTA** por Wi-Fi en coexistencia estable con NimBLE.

> Consulta el historial detallado de versiones en [CHANGELOG.md](CHANGELOG.md).

---

## Características Principales (`v3.6.0`)

- **Superficie Bluetooth SIG FTMS v1.0 completa (7/7 características) + RSC (`0x1814`) en paralelo:** expone `0x2ACC`, `0x2ACD`, `0x2AD3` (*Training Status*), `0x2AD4`, `0x2AD5`, `0x2AD9` y `0x2ADA` (*Machine Status* con eventos autónomos), junto a RSC (`0x1814`), anunciando ambos servicios dentro del límite de 31 bytes a 2 Hz.
- **Multiconexión BLE (hasta 2 dispositivos simultáneos):** permite conectar a la vez, por ejemplo, una tablet/PC (Zwift/Kinni vía FTMS) y un reloj deportivo (vía FTMS o RSC).
- **3 modos FTMS persistentes en NVS (`ftms control off|incline|on`):**
  - `incline` (**recomendado para Life Fitness CLST real**): declara `Target Settings = 0x00000002` (*solo inclinación automática*). Al iniciar con `Start + Intro` (estado **`IN_USE 0x05`**), apps como **Zwift, Kinni, Kinomap y Rouvy** ajustan automáticamente la inclinación física en vivo (`0x28` en `0x4C + 0x80`), mientras velocidad/pausa/stop quedan en teclado físico sin *timeouts*.
  - `off`: telemetría pura solo-lectura (`Target Settings = 0x00000000`, ideal si arrancas con *Quick Start*).
  - `on` / `full`: control completo velocidad + inclinación (`0x00000003`, ideal para validar el 100% del **Kinni FTMS Checker** junto a `sim on`).
- **Calibración verificada en hardware real (Life Fitness CLST v1.90):**
  - Soporta telemetría en sesiones manuales *Quick Start* (estado CSAFE `0x09 OFFLINE`).
  - Decodificación automática de unidades FitLinxx (`0x31 = 0.1 km/h`, `0x4C = 0.1%`, `0x23 = 0.01 km`).
  - **Interpolación suave de distancia metro a metro** entre cada salto de 10 m de la consola, sincronizada sin retrocesos.
  - Secuencia atómica de sesión FitLinxx (`GOIDLE → GOHAVEID → SETUSERINFO 0x2B → GOINUSE`) con perfil de usuario persistente en NVS (`70 kg / 35 años` por defecto, editable con `user set`).
  - Anexado `0x80 (GETSTATUS)` a los comandos largos de escritura (`SETSPEED`, `SETGRADE`, `SETUSERINFO`) para ACK inmediato en la consola Life Fitness CLST.
- **Web UI completa (`http://lifefitness-bridge.local`):**
  - Tarjetas de telemetría en tiempo real, badge de versión de firmware, **Changelog desplegable** y enlace directo a GitHub.
  - **Información del Hardware:** marca, modelo, firmware de consola, número de serie, sistema de unidades, **odómetro total de fábrica**, programa activo, chips de **capabilities CSAFE detectadas** y datos del ESP32/BLE.
  - **Panel táctil de controles:** flechas `▲/▼` de velocidad e inclinación y botones `Start`, `Pause` y `STOP`.
  - **Consola CLI y sniffer HEX** en vivo (compartidos entre USB Serial, Web UI y Telnet puerto 23).
- **HTTP OTA rápido (`POST /api/ota`):** actualización inalámbrica en ~15 segundos sin desconectar el ESP32 de la caminadora (con pausa automática del *advertising* BLE durante el flasheo).
- **Simulador físico integrado (`sim on`):** permite probar apps FTMS/RSC y la Web UI desde escritorio sin estar conectado a la caminadora.

---

## Compatibilidad de Apps y Relojes (FTMS vs. RSC)

| Plataforma / Dispositivo | App recomendada | Perfil BLE usado | Datos recibidos |
| :--- | :--- | :---: | :--- |
| **PC / Tablet / Móvil** | Zwift, Kinni, Kinomap, Rouvy, FulGaz | **FTMS (`0x1826`)** | Velocidad, inclinación, distancia, tiempo, calorías, FC |
| **Apple Watch (watchOS)** | **Watchletic** (sincroniza Apple Health / Strava) | **FTMS (`0x1826`)** | Velocidad, inclinación, distancia, tiempo |
| **Apple Watch (watchOS)** | **WorkOutDoors**, **iSmoothRun** | **RSC (`0x1814`)** | Velocidad exacta, distancia, estado caminar/correr |
| **Pixel Watch / Wear OS** | **Watchletic**, **FTMS Workout** (Health Connect / Strava) | **FTMS (`0x1826`)** | Velocidad, inclinación, distancia, tiempo |
| **Garmin / Coros / Suunto / Polar** | Sensor nativo *Footpod / Velocidad y Cadencia* | **RSC (`0x1814`)** | Velocidad exacta, distancia (cadencia desde el reloj) |

---

## Perfil Verificado en Hardware Real (Life Fitness CLST-DMHXX-01)

Sondeo real obtenido vía `probe` y `hwinfo` sobre consola **Life Fitness CLST (`GETVERSION 0x91`: `09 02 29 01 5A` → Fabricante `0x09`, Treadmill `0x02`, Modelo `0x29`, Firmware `v1.90`)**:

| Categoría | Comandos / Comportamiento | Estado en CLST v1.90 |
| :--- | :--- | :---: |
| **Identidad y Hardware** | `GETVERSION (0x91)`, `GETUNITS (0x93)`, `GETSERIAL (0x94)`, `GETODOMETER (0x9B)`, `GETPROGRAM (0xA4)` | ✅ Soportado |
| **Telemetría en vivo** | `GETSPEED (0xA5, 0x31=0.1 km/h)`, `GETGRADE (0xA8, 0x4C=0.1%)`, `GETTTIME (0xA0)`, `GETHORIZONTAL (0xA1, 0x23=0.01 km)`, `GETCALORIES (0xA3)`, `GETHRCUR (0xB0)`, `GETMETS (0xB3)`, `GETPOWER (0xB4)` | ✅ Soportado |
| **No soportados por consola** | `GETPACE (0xA6)`, `GETCADENCE (0xA7)`, `GETVERTICAL (0xA2)`, `GETERRORCODE (0x9C)` | ❌ Omitidos/Timeout |
| **Máquina de estados** | `GOIDLE (0x82)` → `GOHAVEID (0x83)` → `GOINUSE (0x85)` → `GOFINISHED (0x86)` → `GOIDLE (0x82)` | ✅ Soportado |
| **Inclinación remota (`SETGRADE 0x28`)** | Unidad estricta `0x4C` (`0.1%`) + `0x80`: **control en vivo 100% funcional en `IN_USE (0x05)`** (sesión iniciada por `Start + Intro`); ignorado en `MANUAL (0x08)` (*Quick Start*) | ✅ Funcional en vivo (`IN_USE`) |
| **Velocidad / Parada remota** | `SETSPEED (0x25, 0x31+0x80)` aceptado solo como preajuste en `IDLE`; descartado en marcha (`IN_USE`/`MANUAL`). `0x87`/`0x86`/`0x82`/`0x81` no frenan el tapiz en marcha | ⚠️ Solo preajuste inicial |
| **Quick Start manual** | La consola reporta estado **`0x09 (OFFLINE)`** con telemetría activa en vivo | ✅ Soportado por el puente |

---

## Conexión Rápida de Hardware

```text
ESP32 (3.3V TTL)           MAX3232 Board             Puerto RJ45 Caminadora (P9/P10)
-----------------         ----------------           -------------------------------
3V3               ------> VCC
GND               <-----> GND                <-----> Pin 7 (Signal Ground)
GPIO16 (RX2)      <------ TXD (R1OUT TTL)
GPIO17 (TX2)      ------> RXD (T1IN TTL)
                          RS232 TX (T1OUT)   ------> Pin 3 (Treadmill In)
                          RS232 RX (R1IN)    <------ Pin 4 (Treadmill Out)
                                                     Pin 5 (10V DC) -> ¡NO CONECTAR!
```

> [!CAUTION]
> **Seguridad Eléctrica:** El Pin 5 del puerto RJ45 está limitado a **85 mA**. El ESP32 consume picos >200 mA al usar Wi-Fi y BLE. **Alimenta el ESP32 siempre por USB (5V 1A/2A)** y conecta únicamente la masa común (**GND**) al Pin 7 del RJ45.

Más detalles en [docs/diagrama_conexion.md](docs/diagrama_conexion.md) y [docs/lista_componentes.md](docs/lista_componentes.md).

---

## Arquitectura del Repositorio

```text
├── platformio.ini                   # Entornos esp32dev, esp32dev_ota y native (Unity C++)
├── CHANGELOG.md                     # Historial de versiones y cambios
├── lib/
│   └── protocol/                    # Codecs C++ puros (portables entre ESP32 y tests en PC)
│       ├── csafe_protocol.h         # Comandos, estados, hardware info y unidades FitLinxx
│       ├── csafe_codec.h/.cpp       # Framing, byte-stuffing 0xF3, XOR, parser de telemetría y HW
│       ├── ftms_packet.h/.cpp       # BLE FTMS v1.0 (0x1826): Treadmill Data (19B), Features, Rangos
│       └── rsc_packet.h/.cpp        # BLE RSC v1.0 (0x1814): RSC Measurement (8B), Feature, Location
├── include/
│   ├── bridge_commands.h            # Cola FreeRTOS (BLE Core 0 -> UART2 Core 1)
│   ├── debug_log.h                  # Logger unificado thread-safe (USB + Web + Telnet)
│   ├── wifi_debug.h                 # Servidor Wi-Fi (Web UI, API REST, Telnet, mDNS, HTTP/ArduinoOTA)
│   ├── wifi_secrets.example.h       # Plantilla opcional de credenciales Wi-Fi (wifi_secrets.h ignorado)
│   ├── csafe_master.h               # Driver UART2 RS-232 + distancia fluida + probe + hwinfo
│   ├── ble_ftms.h                   # Servidor NimBLE dual (FTMS 0x1826 + RSC 0x1814 + DevInfo 0x180A)
│   └── treadmill_simulator.h        # Simulador físico integrado para pruebas sin caminadora
├── src/
│   ├── debug_log.cpp
│   ├── wifi_debug.cpp
│   ├── csafe_master.cpp
│   ├── ble_ftms.cpp
│   ├── treadmill_simulator.cpp
│   └── main.cpp                     # Orquestador FreeRTOS, CLI unificado y endpoints JSON
├── test/
│   ├── test_protocol/test_main.cpp  # Pruebas unitarias Unity C++ (CSAFE real, FTMS, RSC, HW info)
│   ├── test_csafe.py                # Pruebas rápidas del protocolo CSAFE en Python
│   └── test_ftms.py                 # Pruebas rápidas de paquetes BLE FTMS en Python
└── docs/
    ├── requerimientos.md
    ├── especificaciones.md
    ├── tareas.md
    ├── diagrama_conexion.md
    └── lista_componentes.md
```

---

## Compilación, Carga y Actualización OTA

1. Abre esta carpeta en **VS Code** con **PlatformIO IDE** (o usa el CLI `pio`).
2. **Primera carga por USB:**
   ```bash
   # Compilar firmware
   pio run -e esp32dev

   # Subir por USB y abrir Monitor Serie (115200 bps)
   pio run -e esp32dev -t upload -t monitor
   ```
3. **Configurar Wi-Fi (se guarda en flash NVS):**
   ```text
   wifi set "TuRedWiFi" "TuPassword"
   ```
   *(También puedes preconfigurar credenciales en `include/wifi_secrets.h` copiando [include/wifi_secrets.example.h](include/wifi_secrets.example.h)).*
4. **Actualizaciones futuras sin cables (HTTP OTA recomendado, ~15 s):**
   ```bash
   pio run -e esp32dev
   curl.exe -F "firmware=@.pio/build/esp32dev/firmware.bin" http://lifefitness-bridge.local/api/ota
   ```
   *(O usando la IP directamente, ej. `http://192.168.x.x/api/ota`, o mediante `pio run -e esp32dev_ota -t upload`.)*
5. **Logs por Telnet y pruebas unitarias:**
   ```bash
   # Consola remota en vivo por Wi-Fi (Telnet)
   pio device monitor --port socket://lifefitness-bridge.local:23

   # Pruebas unitarias C++ (requiere GCC/MinGW en PATH)
   pio test -e native

   # Pruebas rápidas en Python
   python test/test_csafe.py
   python test/test_ftms.py
   ```

---

## Endpoints HTTP REST

| Método | Ruta | Descripción |
| :---: | :--- | :--- |
| `GET` | `/` | Dashboard Web (telemetría, controles, información de hardware, Changelog y consola) |
| `GET` | `/api/telemetry` | Telemetría en tiempo real en JSON (velocidad, inclinación, distancia fluida, tiempo, calorías, FC, W, BLE, Wi-Fi, heap) |
| `GET` | `/api/hardware` | Información de hardware CSAFE (marca, modelo, FW consola, serie, odómetro, capabilities) y estado del ESP32/BLE |
| `GET` | `/api/logs?since=<seq>` | Líneas incrementales del buffer circular de logs |
| `POST` | `/api/cmd?c=<comando>` | Ejecuta cualquier comando del CLI unificado |
| `POST` | `/api/ota` | Actualización de firmware OTA vía `multipart/form-data` (`firmware=@firmware.bin`) |

---

## Comandos CLI (USB Serial / Consola Web / Telnet)

| Comando | Descripción |
| :--- | :--- |
| `info` / `hwinfo` | Diagnóstico del sistema (BLE FTMS+RSC, Wi-Fi, RAM) y lectura completa de hardware CSAFE (marca, modelo, serie, odómetro) |
| `probe` | Sondea individualmente 17 comandos CSAFE mostrando las respuestas crudas en hexadecimal |
| `raw <hex...>` | Envía una trama CSAFE personalizada (ej. `raw 91 93` o `raw 9B`) |
| `debug hex on\|off` | Activa/desactiva el sniffer hexadecimal TX/RX en vivo |
| `ftms control on\|off` | Alterna entre **Telemetría Solo-Lectura** (default) y **Control Point FTMS** (persistido en NVS, reinicia ESP32) |
| `sim on\|off` / `sim hr <bpm>` | Activa el simulador físico integrado para pruebas sin caminadora |
| `speed <kmh>` / `incline <%>` | Ajusta velocidad (`0.0` o `0.8–20.0`) o inclinación (`0.0–15.0%`) |
| `user set <kg> [edad] [M\|F]` | Guarda en NVS el perfil de usuario enviado por `SETUSERINFO (0x2B)` al iniciar (`70 kg / 35 / M` por defecto) |
| `inuse` / `ready` / `idle` / `stop` / `reset` | Comandos de control de sesión CSAFE (`inuse` usa `GOIDLE → GOHAVEID → SETUSERINFO → GOINUSE`) |
| `wifi set "SSID" "PASS"` | Guarda credenciales Wi-Fi en NVS y conecta |
| `wifi status\|on\|off\|clear` | Consulta estado o controla la radio Wi-Fi |
| `ping` / `poll` / `json` / `reboot` / `help` | Pruebas rápidas de enlace, volcado JSON y reinicio |
