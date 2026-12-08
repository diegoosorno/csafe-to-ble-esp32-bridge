# Puente CSAFE a BLE FTMS para Caminadora Life Fitness (CLST-DMHXX-01)

Proyecto de ingeniería sobre **PlatformIO + ESP32 WROOM-32 + NimBLE-Arduino** para conectar la caminadora **Life Fitness CLST-DMHXX-01** a través de sus puertos RJ45 **P9/P10** (estándar **FitLinxx CSAFE** + transceptor **MAX3232**) y exponerla de forma inalámbrica como un dispositivo Bluetooth SIG **Fitness Machine Service (FTMS v1.0)**.

Compatible con:
- **Zwift (Running / Treadmill)**
- **Kinni / Kinomap**
- **Rouvy / FulGaz / Peloton**
- **Garmin / Wahoo Fitness / Apple Watch**

---

## Arquitectura del Repositorio (PlatformIO v3.3)

Consulta el historial completo de versiones en [CHANGELOG.md](CHANGELOG.md).

```text
├── platformio.ini                   # Entornos esp32dev, esp32dev_ota (Wi-Fi OTA) y native (Unity C++)
├── lib/
│   └── protocol/                    # Codec C++ puro (portable entre ESP32 y tests en PC)
│       ├── csafe_protocol.h         # Comandos, estados y especificadores de unidad FitLinxx
│       ├── csafe_codec.h/.cpp       # Framing, byte-stuffing 0xF3, XOR, parser con límite seguro
│       ├── ftms_packet.h/.cpp       # Paquete Treadmill Data (19B), Features, Rangos y Adv Data
│       └── rsc_packet.h/.cpp        # Paquete BLE RSC Footpod (0x1814 / 0x2A53 / 0x2A54 / 0x2A5D)
├── include/
│   ├── bridge_commands.h            # Comandos para la cola FreeRTOS (BLE Core 0 -> UART2 Core 1)
│   ├── debug_log.h                  # Logger unificado thread-safe (USB + buffer circular Web/Telnet)
│   ├── wifi_debug.h                 # Servidor Wi-Fi Debug (Web UI, Telnet, mDNS, OTA, NVS)
│   ├── wifi_secrets.example.h       # Plantilla opcional de credenciales Wi-Fi (wifi_secrets.h ignorado)
│   ├── csafe_master.h               # Driver UART2 RS-232 + sniffer hexadecimal en vivo
│   ├── ble_ftms.h                   # Servidor NimBLE FTMS (0x1826, 0x2ACC..0x2ADA)
│   └── treadmill_simulator.h        # Simulador físico integrado para pruebas sin caminadora
├── src/
│   ├── debug_log.cpp
│   ├── wifi_debug.cpp
│   ├── csafe_master.cpp
│   ├── ble_ftms.cpp
│   ├── treadmill_simulator.cpp
│   └── main.cpp                     # Orquestador FreeRTOS + puente CSAFE<->BLE + Wi-Fi Debug + CLI
├── test/
│   ├── test_protocol/test_main.cpp  # Pruebas unitarias Unity en C++ contra lib/protocol
│   ├── test_csafe.py                # Pruebas rápidas del protocolo CSAFE en Python
│   └── test_ftms.py                 # Pruebas rápidas de paquetes BLE FTMS en Python
└── docs/
    ├── requerimientos.md            # Requerimientos funcionales y seguridad eléctrica
    ├── especificaciones.md          # Especificación CSAFE (FitLinxx) y perfil GATT BLE FTMS
    ├── tareas.md                    # Hoja de ruta e historial de hitos
    ├── diagrama_conexion.md         # Pinout ESP32 <-> MAX3232 <-> RJ45 P9/P10
    └── lista_componentes.md         # BOM y análisis de corriente
```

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
> **Seguridad Eléctrica:** El Pin 5 del puerto RJ45 está limitado a **85 mA**. El ESP32 consume picos >200 mA al usar BLE. **Alimenta el ESP32 siempre por USB** y conecta únicamente la masa común (**GND**) al Pin 7 del RJ45.

---

## Compilación, Carga y Pruebas con PlatformIO

1. Abre esta carpeta en **VS Code** con la extensión **PlatformIO IDE**.
2. Conecta el ESP32 por USB y ejecuta:
   ```bash
   # Compilar firmware (ESP32 + NimBLE-Arduino)
   pio run -e esp32dev

   # Subir por USB y abrir Monitor Serie (115200 bps con decodificador de excepciones)
   pio run -e esp32dev -t upload -t monitor

   # Subir futuras actualizaciones por Wi-Fi (HTTP OTA rápido recomendado, ~15 s)
   curl.exe -F "firmware=@.pio/build/esp32dev/firmware.bin" http://lifefitness-bridge.local/api/ota

   # O mediante ArduinoOTA (PlatformIO)
   pio run -e esp32dev_ota -t upload

   # Ver logs en vivo por Wi-Fi (Telnet) desde VS Code
   pio device monitor --port socket://lifefitness-bridge.local:23

   # Ejecutar pruebas unitarias reales en C++ (requiere GCC/MinGW en PATH)
   pio test -e native

   # Ejecutar pruebas de protocolo en Python
   python test/test_csafe.py
   python test/test_ftms.py
   ```

---

## Debug Remoto por Wi-Fi (Consola Web + Telnet + OTA)

1. Conecta el ESP32 una primera vez por USB, sube el firmware y escribe en el Monitor Serie:
   ```text
   wifi set "TuRedWiFi" "TuPassword"
   ```
   *(Las credenciales quedan guardadas en la memoria flash NVS del ESP32; no necesitas recompilar. También puedes preconfigurarlas en `include/wifi_secrets.h` usando [wifi_secrets.example.h](include/wifi_secrets.example.h)).*
2. Lleva el ESP32 a la caminadora con un **cargador USB de 5V (1A o 2A)**.
3. Desde tu PC o celular en otra habitación abre:
   - **Consola Web en vivo:** `http://lifefitness-bridge.local` (o `http://<IP>` mostrada por `wifi status`).
   - **Telnet en vivo:** `pio device monitor --port socket://lifefitness-bridge.local:23`.
   - **Actualización OTA:** `pio run -e esp32dev_ota -t upload`.

---

## Diagnóstico y Simulador por Consola (USB / Web / Telnet)

Desde cualquiera de las tres consolas puedes usar:
- `info` / `hwinfo` — Diagnóstico completo del sistema (BLE FTMS+RSC, Wi-Fi, RAM) e información de hardware CSAFE (marca, modelo, serie, odómetro y capabilities).
- `debug hex on` / `debug hex off` — Muestra en vivo las tramas crudas TX/RX en hexadecimal.
- `probe` / `raw <hex...>` — Sondea comandos CSAFE individuales o envía una trama hexadecimal personalizada.
- `ftms control on` / `ftms control off` — Alterna entre modo **Telemetría Solo-Lectura** (por defecto para Life Fitness CLST) y **Control Point FTMS** (guardado en NVS).
- `wifi status` / `wifi set "SSID" "PASS"` / `wifi on` / `wifi off` / `wifi clear` — Gestión de Wi-Fi Debug y OTA.
- `sim on` / `sim off` — Activa el **simulador integrado** para probar **Zwift / Kinni / Kinomap** en escritorio sin estar conectado a la caminadora.
- `speed 8.5` / `incline 3.5` / `sim hr 145` — Ajusta parámetros manualmente (también disponibles como flechas táctiles en la Web UI).
- `ping`, `poll`, `json`, `inuse`, `idle`, `ready`, `stop`, `reset`, `reboot`, `help`.
