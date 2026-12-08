# Hoja de Ruta y Lista de Tareas (Tasks Roadmap)

**Proyecto:** Pasarela de Comunicación CSAFE a BLE FTMS para Caminadora CLST-DMHXX-01  
**Dispositivo:** ESP32 WROOM-32 + Transceptor MAX3232  
**Última Actualización:** 2026-12-08 (Versión 3.6.0 - Modo FTMS Solo Inclinación Automática en Vivo para Life Fitness CLST `IN_USE`)  

---

## 1. Estado General del Proyecto

| Fase | Descripción | Estado |
| :--- | :--- | :---: |
| **Fase 1** | Definición de Requerimientos y Especificación Técnica (CSAFE + BLE FTMS) | ✅ **Completado** |
| **Fase 2** | Diseño de Hardware, Pinout y Diagrama de Conexión | ✅ **Completado** |
| **Fase 3** | Lista de Componentes y Análisis de Alimentación (BOM) | ✅ **Completado** |
| **Fase 4** | Desarrollo del Driver CSAFE en C++ (`csafe_master`) | ✅ **Completado** |
| **Fase 5** | Desarrollo del Servidor BLE FTMS (Fitness Machine Service `0x1826`) | ✅ **Completado** |
| **Fase 6** | Integración del Firmware Principal ESP32 (CSAFE $\leftrightarrow$ BLE FTMS Bridge) | ✅ **Completado** |
| **Fase 7** | Adaptación y Creación de Sketches Arduino IDE y PlatformIO | ✅ **Completado** |
| **Fase 8** | Verificación de Software y Pruebas Unitarias FTMS / CSAFE | ✅ **Completado** |
| **Fase 9** | Consolidación PlatformIO, NimBLE 2.x, FreeRTOS Queue, FitLinxx Units y Simulador | ✅ **Completado** |
| **Fase 10** | Debug Remoto por Wi-Fi (Consola Web, Telnet, mDNS, OTA y NVS) | ✅ **Completado** |
| **Fase 11** | Validación Real Life Fitness CLST, HTTP OTA, Distancia Fluida, Multiconexión BLE y Web UI v3.2 | ✅ **Completado** |
| **Fase 12** | Servicio BLE RSC (`0x1814`) + Panel de Información del Hardware y Capabilities CSAFE (`v3.3.0`) | ✅ **Completado** |
| **Fase 13** | Secuencia Atómica FitLinxx (`SETUSERINFO 0x2B` + NVS) y ACK `+0x80` en Escrituras CSAFE (`v3.4.0`–`v3.4.1`) | ✅ **Completado** |
| **Fase 14** | Conformidad Completa Bluetooth SIG FTMS v1.0 (`0x2AD3`, `0x2ADA` autónomo, `0x2ACD` limpio, Control Point estricto) y Simulador Kinni (`v3.5.0`) | ✅ **Completado** |
| **Fase 15** | Mapeo HEX Completo en Vivo (`IN_USE` vs `MANUAL`) y Modo FTMS Solo Inclinación Automática (`ftms control incline`, `v3.6.0`) | ✅ **Completado** |

---

## 2. Checklist Detallado de Tareas

### Fase 1: Documentación y Protocolos
- [x] **T1.1:** Actualizar `docs/requerimientos.md` con requerimientos obligatorios de puente BLE FTMS (`0x1826`, `0x2ACD`, `0x2ACC`, `0x2AD9`, `0x2ADA`).
- [x] **T1.2:** Actualizar `docs/especificaciones.md` con la especificación detallada de características GATT de FTMS v1.0, bitmasks de flags, opcodes del Control Point y compatibilidad con Zwift.

### Fase 2 & 3: Hardware y Lista de Materiales
- [x] **T2.1:** `docs/diagrama_conexion.md` con conexiones ESP32 $\leftrightarrow$ MAX3232 $\leftrightarrow$ RJ45 P9/P10 y aislamiento del Pin 5.
- [x] **T3.1:** `docs/lista_componentes.md` con BOM y análisis de consumo eléctrico.

### Fase 4: Protocolo CSAFE
- [x] **T4.1:** `include/csafe_protocol.h` con todos los comandos y enums CSAFE.
- [x] **T4.2:** `include/csafe_master.h` y `src/csafe_master.cpp` con framing, byte-stuffing `0xF3`, checksum XOR y polling.

### Fase 5: Servidor BLE FTMS (Fitness Machine Service)
- [x] **T5.1:** Crear `include/ble_ftms.h` con:
  - UUIDs de servicio FTMS (`0x1826`) y Device Information (`0x180A`).
  - UUIDs de características: Features (`0x2ACC`), Treadmill Data (`0x2ACD`), Control Point (`0x2AD9`), Status (`0x2ADA`).
  - Callbacks para peticiones de control remoto desde apps de entrenamiento (Zwift / Kinomap).
- [x] **T5.2:** Implementar `src/ble_ftms.cpp` con:
  - Ensamblaje dinámico del paquete binario de Treadmill Data según flags FTMS.
  - Procesador de comandos de Control Point (Request Control, Set Speed, Set Incline, Start, Stop, Pause).
  - Publicidad BLE con apariencia de equipo de fitness y Machine Type bitfield.

### Fase 6: Firmware Principal y Puente Bidireccional
- [x] **T6.1:** Actualizar `src/main.cpp` para enlazar en tiempo real la telemetría CSAFE de la caminadora con las notificaciones BLE FTMS y enrutar comandos desde la app hacia la caminadora.
- [x] **T7.1:** Actualizar `csafe_esp32_treadmill/csafe_esp32_treadmill.ino` con soporte completo de BLE FTMS para usuarios de Arduino IDE.

### Fase 7: Validación, Pruebas y Corrección de Compatibilidad
- [x] **T8.1:** Crear suite de validación `test/test_ftms.py` para verificar la serialización de bytes FTMS v1.0 y el cálculo de parámetros.
- [x] **T8.2:** Ejecutar suite de pruebas y documentar resultados en `walkthrough.md`.
- [x] **T8.3:** **Corrección de Compatibilidad ESP32 Core 3.x:** Corregido error de conversión de tipos `std::string` a `String` en `ControlPointCallbacks::onWrite`.
- [x] **T8.4:** **Optimización tras Informe Kinni FTMS Checker:**
  - Añadidas características **Supported Speed Range (`0x2AD4`)** (0.8–20.0 km/h) y **Supported Inclination Range (`0x2AD5`)** (0.0–15.0 %).
  - Corregidos códigos hex de comandos CSAFE: `CSAFE_SETSPEED_CMD = 0x25` y `CSAFE_SETGRADE_CMD = 0x28`.
  - Optimizado paquete de Treadmill Data a **19 bytes exactos** (`0x058C`) eliminando el problema de paquetes truncados (MTU 20B).
  - Corregida velocidad en reposo para reportar estrictamente `0.00 km/h` cuando el tapiz está detenido o en modo idle.
  - Implementada detención completa del tapiz en el comando `Stop` (`CSAFE_STOP_CMD` + `CSAFE_GOIDLE_CMD`).

### Fase 9: Arquitectura Robusta PlatformIO v3.0
- [x] **T9.1:** Adoptar PlatformIO como única fuente de verdad (retirado `.ino` duplicado, fijada plataforma `espressif32 @ ~6.9.0` y `NimBLE-Arduino @ ^2.1.0`, habilitado `esp32_exception_decoder`).
- [x] **T9.2:** Extraer codec puro C++ en `lib/protocol/` (`csafe_codec` y `ftms_packet`) con protección de buffer en `decodeFrame()` y decodificación estándar FitLinxx de especificadores de unidad (`0x10..0x12`, `0x21..0x25`, `0x30..0x32`, `0x4A..0x4C`).
- [x] **T9.3:** Migrar servidor BLE a **NimBLE-Arduino 2.x**, añadir **Advertising Service Data (`0x1826`, Treadmill `0x0001`)** + GAP Appearance `0x0440`, alinear `0x2ACC` (`0x0000160C`) y corregir opcodes de `0x2ADA`.
- [x] **T9.4:** Desacoplar `onWrite` (Core 0) de `UART2` (Core 1) mediante cola FreeRTOS (`BridgeCommand`), eliminar `RESET` bloqueante en handshake e incorporar CLI `debug hex on|off`, `info` y simulador integrado (`sim on|off`).
- [x] **T9.5:** Añadir suite de pruebas unitarias Unity C++ reales (`test/test_protocol/test_main.cpp`) para `pio test -e native` y actualizar pruebas Python.

### Fase 10: Debug Remoto por Wi-Fi y OTA (v3.1.0)
- [x] **T10.1:** Crear logger unificado thread-safe con buffer circular en RAM (`include/debug_log.h`, `src/debug_log.cpp`).
- [x] **T10.2:** Implementar `WiFiDebugServer` (`include/wifi_debug.h`, `src/wifi_debug.cpp`) con Consola Web (`http://lifefitness-bridge.local`), Telnet (puerto 23), ArduinoOTA, mDNS y almacenamiento de credenciales en NVS (`Preferences`).
- [x] **T10.3:** Configurar tabla de particiones `min_spiffs.csv` (1.9 MB OTA) y entorno `esp32dev_ota` en `platformio.ini`, unificando el CLI entre USB, Web y Telnet.

### Fase 11: Validación en Hardware Real y Web UI v3.2.0 (v3.1.1 – v3.2.0)
- [x] **T11.1:** Optimizar coexistencia Wi-Fi + NimBLE (`100–150 ms` a `+3 dBm`, pausa BLE en OTA) y añadir endpoint **HTTP OTA (`POST /api/ota`)**.
- [x] **T11.2:** Incorporar comandos `probe` y `raw <hex...>` y mapear capacidades reales de la consola Life Fitness CLST-DMHXX-01 (`GETVERSION 0x09/0x02/0x29 v1.90`, odómetro `0x9B`, unidades `S:0x31 G:0x4C D:0x23`).
- [x] **T11.3:** Habilitar velocidad en estado local `0x09 (OFFLINE)`, corregir unidad de inclinación (`0x4C = 0.1%`, `0x4B = 0.01%`) e implementar interpolación suave de distancia metro a metro sincronizada con CSAFE.
- [x] **T11.4:** Implementar modo **FTMS Telemetría Solo-Lectura** por defecto (`ftms control on|off` en NVS), multiconexión BLE para hasta 2 clientes simultáneos y secuencia segura FitLinxx `GOIDLE → GOHAVEID → GOINUSE`.
- [x] **T11.5:** Actualizar Web UI (`v3.2.0`) con badge de versión, desplegable de Changelog, enlace a GitHub y panel táctil de controles (velocidad, inclinación, Start/Pause/Stop), y crear `CHANGELOG.md`.

### Fase 12: BLE RSC (`0x1814`) e Información del Hardware (v3.3.0)
- [x] **T12.1:** Implementar módulo portable `lib/protocol/rsc_packet.h/.cpp` y servicio GATT BLE RSC (`0x1814`, `0x2A53`, `0x2A54`, `0x2A5D`) en paralelo a FTMS con anuncio dual (`<= 31 B`).
- [x] **T12.2:** Añadir `TreadmillHardwareInfo_t`, parser de `GETVERSION`/`GETUNITS`/`GETSERIAL`/`GETODOMETER`/`GETPROGRAM` y detección de capabilities CSAFE, con consulta automática al conectar y refresco de odómetro cada 60 s.
- [x] **T12.3:** Exponer endpoint `GET /api/hardware`, comando CLI `hwinfo` y apartado visual **Información del Hardware** en la Web UI.

### Fase 13: Secuencia Atómica FitLinxx y Escrituras CSAFE con ACK (v3.4.0 – v3.4.1)
- [x] **T13.1:** Implementar `buildSetUserInfoPayload()` (`0x2B`, unidad `0x27` kg) y persistencia NVS (`user set <kg> [edad] [M|F]`, por defecto `70 kg / 35 años / M`).
- [x] **T13.2:** Anexar `CSAFE_GETSTATUS_CMD (0x80)` a `SETSPEED`, `SETGRADE` y `SETUSERINFO` y unificar la secuencia atómica `GOIDLE → GOHAVEID → SETUSERINFO → GOINUSE` en `CSAFEMaster::goInUse()`.
- [x] **T13.3:** Polling HTTP secuencial con `AbortController` en la Web UI para prioridad inmediata de botones (`v3.4.1`).

### Fase 14: Conformidad Completa Bluetooth SIG FTMS v1.0 y Kinni (v3.5.0)
- [x] **T14.1:** Añadir característica **`0x2AD3` Training Status** (`READ | NOTIFY`) y eventos autónomos en **`0x2ADA` Machine Status** con separación de `15 ms` tras `0x2AD9`.
- [x] **T14.2:** Limpiar telemetría en reposo (`0x2ACD` y `0x2A53`, sin fuga de `00:30:00` ni falso `0.80 km/h` pre-Intro), calcular **Ramp Angle** real y aplicar sentinels `0xFFFF`/`0xFF` en tasa calórica.
- [x] **T14.3:** Activar verificación estricta de `Request Control (0x00)`, alinear modo Solo-Lectura (`0x02 NOT_SUPPORTED` en `0x2AD9`) y adaptar `TreadmillSimulator` para superar el 100% del **Kinni FTMS Checker** en modo `sim on` + `ftms control on`.

### Fase 15: Control Real de Inclinación en Vivo CLST (`v3.6.0`)
- [x] **T15.1:** Verificación HEX en vivo de `SETGRADE (0x28, 0x4C+0x80)` en `IN_USE (0x05)` (`0.0% → 2.0% → 0.0%`), `SETSPEED (0x25, 0x31+0x80)` como preajuste en `IDLE` y comportamiento real de `0x87`/`0x86`/`0x82`/`0x81`.
- [x] **T15.2:** Implementar `FtmsControlMode` de 3 estados en NVS (`off | incline | full`), exponiendo `0x2ACC = 0x00000002` en modo `incline` con soporte en Web UI y pruebas unitarias.
