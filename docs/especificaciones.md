# Documento de Especificaciones Técnicas: Protocolo CSAFE y Puente BLE FTMS

**Proyecto:** Pasarela CSAFE a BLE FTMS para Caminadora Life Fitness CLST-DMHXX-01  
**Hardware:** ESP32 WROOM-32 + Transceptor MAX3232  
**Fecha:** 2026-12-04  
**Versión:** 3.0.0 (PlatformIO + NimBLE-Arduino 2.x)  

---

## 1. Especificaciones Eléctricas y Pinout de los Puertos RJ45 (P9 / P10)

La caminadora cuenta con dos puertos RJ45 intercambiables (P9 y P10) bajo la especificación **FitLinxx CSAFE (Agosto 4, 2004)**.

### 1.1 Pinout Estándar del Conector RJ45 (8P8C)

| Pin RJ45 | Nombre de Señal | Tipo / Dirección (Desde la Caminadora) | Descripción Técnica | Conexión en Proyecto |
| :---: | :---: | :---: | :--- | :--- |
| **1** | Audio Left | Salida / Entrada Analógica | Señal de audio canal izquierdo (Fitness Entertainment) | No Conectado (NC) |
| **2** | Audio Right | Salida / Entrada Analógica | Señal de audio canal derecho (Fitness Entertainment) | No Conectado (NC) |
| **3** | **RXD (Receive Data)** | **Entrada Digital (RS-232)** | Datos serie entrantes hacia la caminadora | **MAX3232 T1OUT (Pin RS232 TX)** |
| **4** | **TXD (Transmit Data)** | **Salida Digital (RS-232)** | Datos serie salientes desde la caminadora | **MAX3232 R1IN (Pin RS232 RX)** |
| **5** | VCC / PWR | Salida de Potencia | 4.75V a 10V DC (Máximo 85 mA) | **NO CONECTAR (Dejar desconectado por seguridad)** |
| **6** | CTS / RTS | Entrada / Salida (Control) | Hardware Flow Control (Clear to Send) | Conectado a GND o libre según consola |
| **7** | **GND (Signal Ground)** | **Masa / Referencia** | Referencia común de señal de 0V | **MAX3232 GND y ESP32 GND** |
| **8** | Shield / Earth | Chasis | Blindaje / Tierra de protección | Opcional a chasis / carcasa |

> [!CAUTION]
> **Advertencia de Alimentación (Pin 5):**
> La especificación de Life Fitness establece un límite de corriente estricto de **85 mA**. El ESP32 demanda picos de hasta **240–300 mA** al inicializar la radio BLE/Wi-Fi. Conectar el ESP32 directamente al Pin 5 provocará la caída del riel de la consola o el disparo del fusible térmico interno, anulando la garantía. El ESP32 **debe alimentarse mediante su puerto USB independiente**.

---

## 2. Niveles de Tensión y Adaptación con MAX3232

- **Lado Caminadora (RS-232):**
  - Espacio (Lógico '0'): $+5\text{V}$ a $+12\text{V}$
  - Marca (Lógico '1'): $-5\text{V}$ a $-12\text{V}$
- **Lado ESP32 (TTL 3.3V):**
  - Nivel Alto (Lógico '1'): $3.3\text{V}$
  - Nivel Bajo (Lógico '0'): $0\text{V}$
- **El CI MAX3232:**
  - Se alimenta con **$3.3\text{V}$** tomados del pin `3V3` del ESP32.
  - Convierte los niveles RS-232 recibidos en el Pin 4 del RJ45 a $3.3\text{V}$ TTL seguros para el pin `GPIO16` (RX2) del ESP32.
  - Convierte la señal de salida $3.3\text{V}$ TTL de `GPIO17` (TX2) a voltajes RS-232 hacia el Pin 3 del RJ45.

---

## 3. Especificación del Protocolo CSAFE

### 3.1 Parámetros de la Capa Física
- **Baudrate:** 9600 bps | **Datos:** 8 bits | **Paridad:** None | **Stop Bits:** 1 (8N1).

### 3.2 Estructura de la Trama CSAFE (Framing)

$$\text{Trama} = \left[ \text{Start Flag (0xF1)} \right] + \left[ \text{Payload (Comandos)} \right] + \left[ \text{Checksum XOR} \right] + \left[ \text{Stop Flag (0xF2)} \right]$$

### 3.3 Mecanismo de Byte Stuffing (Relleno de Bytes con `0xF3`)

| Byte Original en Carga Útil | Secuencia Transmitida (2 bytes) |
| :---: | :---: |
| `0xF0` (Ext Start Flag) | `0xF3` `0x00` |
| `0xF1` (Standard Start Flag) | `0xF3` `0x01` |
| `0xF2` (Stop Frame Flag) | `0xF3` `0x02` |
| `0xF3` (Stuffing Flag) | `0xF3` `0x03` |

### 3.4 Byte de Estado del Esclavo (Slave Status Byte)

- **Bits 0–3 (Estado de la Máquina):** `0x00` Error, `0x01` Ready, `0x02` Idle, `0x03` Have ID, `0x05` In Use, `0x06` Pause, `0x07` Finish, `0x08` Manual, `0x09` Offline.
- **Bits 4–5 (Estado Trama Anterior):** `0x00` OK, `0x10` Reject, `0x20` Bad, `0x30` Not Ready.
- **Bit 7 (Toggle Bit):** Alterna entre 0 y 1 en cada trama.

---

## 4. Especificación Bluetooth Low Energy: Fitness Machine Service (FTMS)

El ESP32 implementa el perfil GATT estándar **FTMS (v1.0)** del Bluetooth SIG para compatibilidad directa con aplicaciones como **Zwift, Kinomap, Rouvy, FulGaz, Peloton, Wahoo Fitness y Garmin**.

### 4.1 Árbol de Servicios y Características GATT

```
+-----------------------------------------------------------------------------------+
| SERVICIO FTMS (Fitness Machine Service) - UUID: 0x1826                            |
|                                                                                   |
|  ├── Fitness Machine Feature (0x2ACC)         [Propiedades: READ]                |
|  ├── Treadmill Data (0x2ACD)                  [Propiedades: NOTIFY] + CCCD 0x2902|
|  ├── Supported Speed Range (0x2AD4)           [Propiedades: READ: 0.8-20.0 km/h] |
|  ├── Supported Inclination Range (0x2AD5)     [Propiedades: READ: 0.0-15.0 %]    |
|  ├── Fitness Machine Control Point (0x2AD9)   [Propiedades: WRITE, INDICATE]     |
|  └── Fitness Machine Status (0x2ADA)          [Propiedades: NOTIFY] + CCCD 0x2902|
+-----------------------------------------------------------------------------------+
| SERVICIO DEVICE INFORMATION - UUID: 0x180A                                        |
|                                                                                   |
|  ├── Manufacturer Name String (0x2A29)        [READ: "Life Fitness / ESP32"]     |
|  ├── Model Number String (0x2A24)             [READ: "CLST-DMHXX-01"]            |
|  └── Firmware Revision String (0x2A26)        [READ: "3.0.0-PIO-NIMBLE"]           |
+-----------------------------------------------------------------------------------+
```

---

### 4.2 Característica: Fitness Machine Feature (`0x2ACC`)

Devuelve un campo de 8 octetos (2 enteros de 32 bits Little-Endian):

1. **Fitness Machine Features Field (Bits 0–31) — Alineado estrictamente con `0x2ACD`:**
   - Bit 2: *Total Distance Supported* = 1 (`0x0004`)
   - Bit 3: *Inclination Supported* = 1 (`0x0008`)
   - Bit 9: *Expended Energy (Calories) Supported* = 1 (`0x0200`)
   - Bit 10: *Heart Rate Measurement Supported* = 1 (`0x0400`)
   - Bit 12: *Elapsed Time Supported* = 1 (`0x1000`)
   - **Valor Hexadecimal:** `0x0000160C`

2. **Target Setting Features Field (Bits 32–63):**
   - Bit 0: *Speed Target Setting Supported* = 1 (Ajuste remoto de velocidad)
   - Bit 1: *Inclination Target Setting Supported* = 1 (Ajuste remoto de inclinación)
   - **Valor Hexadecimal:** `0x00000003`

---

### 4.3 Característica: Treadmill Data (`0x2ACD`)

Se transmite mediante **Notificaciones** cada 500 ms (2 Hz), incluso cuando CSAFE no responde (enviando `0.00 km/h` en reposo para compatibilidad con Kinni FTMS Checker).  
El paquete ocupa exactamente **19 bytes** (compatible con ATT MTU por defecto de 20 bytes sin truncado):

```
+---------------+---------------------+--------------------+--------------------+--------------------+
| Flags (2B)    | Inst. Speed (2B)    | Total Dist (3B)    | Incline & Ramp(4B) | Energy/Cal (5B)    |
| [uint16]      | [uint16: 0.01 km/h] | [uint24: metros]   | [sint16 + sint16]  | [2B+2B+1B]         |
+---------------+---------------------+--------------------+--------------------+--------------------+
| Heart Rate(1B)| Elapsed Time (2B)   |
| [uint8: BPM]  | [uint16: segundos]  |
+---------------+---------------------+
```

#### Definición del Bitmask de Flags (uint16_t):
- **Bit 0 (More Data):** `0` (Instantaneous Speed presente)
- **Bit 2 (Total Distance):** `1` (`0x0004` → 3 octetos en metros)
- **Bit 3 (Inclination):** `1` (`0x0008` → 2 octetos inclinación en `0.1%` + 2 octetos rampa en `0.1°`)
- **Bit 7 (Expended Energy):** `1` (`0x0080` → 2 octetos kcal total + 2 octetos kcal/h + 1 octeto kcal/min)
- **Bit 8 (Heart Rate):** `1` (`0x0100` → 1 octeto BPM)
- **Bit 10 (Elapsed Time):** `1` (`0x0400` → 2 octetos tiempo en segundos)
- **Máscara de Flags Utilizada:** `0x058C` (Total: **19 bytes**)

---

### 4.4 Característica: Fitness Machine Control Point (`0x2AD9`)

Los comandos recibidos en `onWrite()` (Core 0, tarea NimBLE) se validan y se encolan de forma no bloqueante en una **cola FreeRTOS** para ejecutarse secuencialmente en Core 1 (`loop()`), evitando condiciones de carrera sobre `UART2`.

| OpCode | Nombre del Comando | Parámetros | Acción en ESP32 / CSAFE |
| :---: | :--- | :--- | :--- |
| `0x00` | **Request Control** | Ninguno | Adquiere permiso de control. Responde `0x80 0x00 0x01` (Success). |
| `0x01` | **Reset** | Ninguno | Envía `CSAFE_RESET_CMD (0x81)` y notifica Status `0x01`. |
| `0x02` | **Set Target Speed** | `uint16_t` (`0.01 km/h`) | Valida rango (`0.0` o `0.8–20.0 km/h`), envía `CSAFE_SETSPEED_CMD (0x25)` adaptado a la unidad de consola y notifica Status `0x05`. |
| `0x03` | **Set Target Incline** | `sint16_t` (`0.1%`) | Valida rango (`0.0–15.0%`), envía `CSAFE_SETGRADE_CMD (0x28)` y notifica Status `0x06`. |
| `0x07` | **Start / Resume** | Ninguno | Envía `CSAFE_GOINUSE_CMD (0x85)` y notifica Status `0x04`. |
| `0x08` | **Stop / Pause** | `uint8_t` (`0x01`=Stop, `0x02`=Pause) | Stop: `SetSpeed(0)` + `GOFINISHED (0x86)` + `GOIDLE (0x82)`. Pause: `SetSpeed(0)` + `GOREADY (0x87)`. Notifica Status `0x02`. |

#### Formato de Respuesta de Indicación del Control Point:
- `Byte 0`: `0x80` (Response Code)
- `Byte 1`: OpCode del comando recibido (ej. `0x02` para Set Target Speed)
- `Byte 2`: Result Code (`0x01` = Success, `0x02` = OpCode Not Supported, `0x03` = Invalid Parameter, `0x04` = Operation Failed, `0x05` = Control Not Permitted).

---

### 4.5 Publicidad BLE (Advertising — NimBLE-Arduino 2.x)

- **Advertising Packet (≤ 31 B):**
  - Flags LE General Discoverable + BR/EDR Not Supported
  - Complete 16-bit Service UUID: `0x1826` (Fitness Machine Service)
  - Service Data (`0x1826`): `0x01 0x01 0x00` (Flags = Fitness Machine Available, Machine Type = `0x0001` Treadmill)
  - GAP Appearance: `0x0440` (Generic Running/Walking Sensor)
- **Scan Response Packet:**
  - Nombre Local Completo: `LifeFitness-CLST`
