# Puente CSAFE a BLE FTMS para Caminadora Life Fitness (CLST-DMHXX-01)

Proyecto de ingeniería para conectar un microcontrolador **ESP32 WROOM-32** a la caminadora **Life Fitness CLST-DMHXX-01** a través de sus puertos RJ45 **P9/P10** usando el protocolo **CSAFE** y un transceptor **MAX3232**, convirtiendo la caminadora en un dispositivo inteligente inalámbrico compatible con el estándar Bluetooth SIG **Fitness Machine Service (FTMS v1.0)**.

Compatible de forma nativa con:
- 🚴 **Zwift (Running / Treadmill mode)**
- 🏃 **Kinomap**
- 🗺️ **Rouvy / FulGaz / Peloton**
- ⌚ **Garmin / Wahoo Fitness / Apple Watch**

---

## 📁 Estructura del Repositorio

```
├── docs/
│   ├── requerimientos.md       # Requerimientos funcionales (CSAFE + BLE FTMS) y seguridad
│   ├── especificaciones.md     # Especificación técnica del protocolo CSAFE y perfil GATT BLE FTMS
│   ├── tareas.md               # Hoja de ruta y checklist de tareas del proyecto (100% completado)
│   ├── diagrama_conexion.md    # Diagrama de pines, esquemáticos y correspondencia de colores RJ45
│   └── lista_componentes.md    # Lista de materiales (BOM) y justificación técnica
├── include/
│   ├── csafe_protocol.h        # Definiciones de comandos, enums, estados y estructuras CSAFE
│   ├── csafe_master.h          # Declaración de la clase controladora CSAFEMaster
│   └── ble_ftms.h              # Servidor BLE FTMS (GATT 0x1826, 0x2ACD, 0x2ACC, 0x2AD9, 0x2ADA)
├── src/
│   ├── csafe_master.cpp        # Driver CSAFE (framing, byte-stuffing 0xF3, checksum XOR, polling)
│   ├── ble_ftms.cpp            # Implementación BLE FTMS y control bidireccional desde apps
│   └── main.cpp                # Firmware principal (Puente CSAFE <-> BLE FTMS + USB CLI)
├── csafe_esp32_treadmill/
│   └── csafe_esp32_treadmill.ino # Sketch autocontenido para compilación directa en Arduino IDE
├── test/
│   ├── test_csafe.py           # Pruebas unitarias del protocolo CSAFE (100% Passed)
│   └── test_ftms.py            # Pruebas unitarias de paquetes binarios BLE FTMS (100% Passed)
├── platformio.ini              # Archivo de configuración para PlatformIO / VS Code
└── README.md                   # Esta guía
```

---

## ⚡ Conexión Rápida de Hardware

```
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
> **Seguridad Eléctrica:** El Pin 5 del conector RJ45 de la caminadora está limitado a **85 mA**. El ESP32 consume picos de más de 200 mA al encender o transmitir. **Alimente el ESP32 siempre por su puerto USB** y una únicamente la masa (**GND**) con el Pin 7 del RJ45.

---

## 📱 Conexión con Zwift / Kinomap

1. Enciende la caminadora y conecta el ESP32 por USB.
2. Abre **Zwift** (en PC, Mac, iPad o Android).
3. Ve a la pantalla de **Dispositivos Emparejados (Paired Devices)** $\rightarrow$ **Run (Correr)**.
4. Selecciona **Treadmill / Footpod** $\rightarrow$ Verás el dispositivo **`LifeFitness-CLST`**.
5. ¡Listo! La velocidad, inclinación, cadencia, distancia y ritmo cardíaco de tu Life Fitness se transmitirán en tiempo real a tu avatar en el juego.

---

## 🚀 Cómo Cargar el Firmware

### Opción 1: Con PlatformIO (VS Code)
1. Abre esta carpeta en **VS Code**.
2. Conecta el ESP32 por USB.
3. Haz clic en **Build** y luego en **Upload**.
4. Abre el Serial Monitor a **115200 baudios**.

### Opción 2: Con Arduino IDE
1. Abre [`csafe_esp32_treadmill/csafe_esp32_treadmill.ino`](file:///c:/Users/ieyo/Documents/antigravity/valiant-carson/csafe_esp32_treadmill/csafe_esp32_treadmill.ino) en Arduino IDE.
2. Selecciona la placa **ESP32 Dev Module**.
3. Carga el programa y abre el Monitor Serie a **115200 baudios**.
