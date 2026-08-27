# Diagrama de Conexión y Guía de Cableado

**Proyecto:** Pasarela CSAFE para Caminadora Life Fitness CLST-DMHXX-01  
**Hardware:** ESP32 WROOM-32 + Módulo MAX3232 (RS-232 a TTL)  
**Puertos:** RJ45 P9 o P10 de la caminadora  
**Fecha:** 2026-08-26  

---

## 1. Resumen de Conexiones entre Módulos

El sistema se compone de tres bloques interconectados:
1. **ESP32 WROOM-32** (Microcontrolador, niveles TTL 3.3V)
2. **Módulo MAX3232** (Transceptor bidireccional TTL 3.3V $\leftrightarrow$ RS-232 $\pm 5.5\text{V}$)
3. **Puerto RJ45 (P9 / P10)** de la caminadora (Niveles RS-232)

```
+---------------+         +---------------+         +---------------------+
|               |  TTL    |               | RS-232  |      Caminadora     |
|  ESP32-WROOM  |<------->|    MAX3232    |<------->|     CLST-DMHXX-01   |
|   (DevKit)    |  3.3V   |   Mini Board  |         | Puerto RJ45 P9 / P10|
+---------------+         +---------------+         +---------------------+
       ^                                                       |
       | Alimentación USB Externa (5V 1A)                      | (Pin 5 NO conectar)
     [ USB ]                                                [ RJ45 ]
```

---

## 2. Tabla Detallada de Asignación de Pines

### Bloque A: ESP32 $\longleftrightarrow$ Módulo MAX3232 (Lado TTL 3.3V)

| Pin ESP32 | Función ESP32 | Pin en MAX3232 (Lado TTL) | Descripción |
| :--- | :--- | :--- | :--- |
| **3V3** | Salida 3.3V DC | **VCC** | Alimenta el MAX3232 a 3.3V (Garantiza salidas TTL seguras a 3.3V) |
| **GND** | Masa de Referencia | **GND** | Masa común |
| **GPIO16** | UART2 RX (`RX2`) | **TXD / R1OUT** | Salida TTL del receptor RS-232 hacia el ESP32 |
| **GPIO17** | UART2 TX (`TX2`) | **RXD / T1IN** | Entrada TTL desde el ESP32 hacia el transmisor RS-232 |

> [!NOTE]
> En la serigrafía de muchos módulos comerciales chinos de MAX3232, los pines TTL vienen rotulados como:
> - `TXD` = Transmit Data TTL (que internamente va a `R1OUT` del chip para salir al ESP32).
> - `RXD` = Receive Data TTL (que internamente va a `T1IN` del chip para entrar desde el ESP32).  
> **Regla nemotécnica:** `ESP32 GPIO16 (RX2)` va a `MAX3232 TXD (TTL Out)`, y `ESP32 GPIO17 (TX2)` va a `MAX3232 RXD (TTL In)`.

---

### Bloque B: Módulo MAX3232 $\longleftrightarrow$ Puerto RJ45 P9/P10 (Lado RS-232)

| Pin MAX3232 (Lado RS-232 / DB9) | Pin RJ45 Caminadora | Nombre Señal CSAFE | Función |
| :--- | :---: | :--- | :--- |
| **TXD (T1OUT / RS232 TX)** | **Pin 3** | **RXD (Treadmill RX)** | Datos del ESP32 que entran a la caminadora |
| **RXD (R1IN / RS232 RX)** | **Pin 4** | **TXD (Treadmill TX)** | Datos de la caminadora que van al ESP32 |
| **GND** | **Pin 7** | **GND (Signal Ground)** | Masa común de señal entre caminadora y ESP32 |
| *(Opcional)* **GND / NC** | **Pin 6** | **CTS (Flow Control)** | En Life Fitness suele dejarse flotante o a GND |
| **NO CONECTAR** | **Pin 5** | **VCC (4.75V-10V @ 85mA)** | **¡PELIGRO! NO CONECTAR para evitar quemar la consola.** |
| **NO CONECTAR** | **Pin 1** | Audio Left | No usado en telemetría de datos |
| **NO CONECTAR** | **Pin 2** | Audio Right | No usado en telemetría de datos |
| **NO CONECTAR** | **Pin 8** | Shield | Opcional a masa metálica |

---

## 3. Diagrama Esquemático en ASCII

```
                                  ================================
                                   ALIMENTACIÓN SEGURA DEL ESP32
                                  ================================
                                         +------------------+
                                         | Fuente USB 5V 1A |
                                         +--------+---------+
                                                  | (Cable USB)
                                                  v
   +-------------------------------------------------------------------------------+
   |                                ESP32 WROOM-32                                 |
   |                                                                               |
   |  [3V3] --------------------+                                                  |
   |  [GND] -------------+      |                                                  |
   |                     |      |                                                  |
   |  [GPIO16] (RX2) <---+------+-------------+                                    |
   |  [GPIO17] (TX2) <---+------+------+      |                                    |
   +---------------------|------|------|------|------------------------------------+
                         |      |      |      |
                         |      |      |      | Lado TTL (3.3V)
                         v      v      v      v
                      +--------------------------+
                      |   GND   VCC   RXD    TXD |
                      |       MODULO MAX3232     |
                      |   GND    -    TXD    RXD |
                      +--------------------------+
                         |             |      |
                         |             |      | Lado RS-232 (±5.5V)
                         |             v      v
                         |            (TX)   (RX)
                         |             |      |
                         v             v      v
   +-------------------------------------------------------------------------------+
   |                      CONECTOR RJ45 (Puerto P9 o P10)                          |
   |                                                                               |
   |   Pin 1: Audio L  (Sin Conectar)                                              |
   |   Pin 2: Audio R  (Sin Conectar)                                              |
   |   Pin 3: RXD <------------------------------------+ (Desde MAX3232 TXD)       |
   |   Pin 4: TXD -------------------------------------+ (Hacia MAX3232 RXD)       |
   |   Pin 5: +10V DC  (¡¡¡NO CONECTAR - PELIGRO DE DAÑO A CONSOLA!!!)             |
   |   Pin 6: CTS      (Dejar libre o a GND)                                       |
   |   Pin 7: GND <------------------------------------+ (Masa Común con MAX3232)  |
   |   Pin 8: Shield   (Sin Conectar)                                              |
   +-------------------------------------------------------------------------------+
```

---

## 4. Identificación de Pines en Cables Ethernet Patch Cord (T568A vs T568B)

Si decides cortar un cable Ethernet estándar RJ45 para soldarlo o conectarlo con bornes al MAX3232, utiliza esta tabla de correspondencia de colores según la norma con la que esté armado tu cable:

```
Vista frontal del conector RJ45 (Pestaña de plástico hacia abajo, contactos hacia arriba):
   +------------------------------------------------+
   |   1    2    3    4    5    6    7    8         |
   |  [ ]  [ ]  [ ]  [ ]  [ ]  [ ]  [ ]  [ ]        |
   +------------------------------------------------+
```

| Pin | Norma T-568B (Más común) | Norma T-568A | Función CSAFE | Conexión en Proyecto |
| :---: | :--- | :--- | :--- | :--- |
| **1** | Blanco / Naranja | Blanco / Verde | Audio L | Cortar / Aislar |
| **2** | Naranja | Verde | Audio R | Cortar / Aislar |
| **3** | **Blanco / Verde** | **Blanco / Naranja** | **RXD (Treadmill In)** | **Al pin RS232 TX del MAX3232** |
| **4** | **Azul** | **Azul** | **TXD (Treadmill Out)** | **Al pin RS232 RX del MAX3232** |
| **5** | **Blanco / Azul** | **Blanco / Azul** | **VCC (+5V a 10V)** | **AISLAR CON TERMOENCOGIBLE / CINTA (NO CONECTAR)** |
| **6** | Verde | Naranja | CTS | Aislar o a GND |
| **7** | **Blanco / Marrón** | **Blanco / Marrón** | **GND (Masa)** | **A GND del MAX3232 y GND ESP32** |
| **8** | Marrón | Marrón | Shield | Cortar / Aislar |

---

## 5. Procedimiento de Verificación de Conexión en Frío (Paso a Paso)

Antes de encender la caminadora:
1. **Comprobar Aislamiento del Pin 5:** Con un multímetro en modo continuidad, verifica que el Pin 5 (cable Blanco/Azul) no tenga contacto con ningún pin del ESP32 ni del MAX3232.
2. **Comprobar Continuidad de Masa:** Verifica continuidad ($0\,\Omega$) entre el Pin 7 (Blanco/Marrón) del RJ45, el pin `GND` del MAX3232 y el pin `GND` del ESP32.
3. **Encendido:**
   - Conecta el ESP32 a la PC mediante el cable USB.
   - Conecta el cable RJ45 al puerto **P9** o **P10** de la caminadora.
   - Enciende la caminadora.
   - Abre el monitor serie a 115200 baudios para observar el handshake CSAFE inicial.
