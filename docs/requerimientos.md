# Documento de Requerimientos: Pasarela CSAFE para Caminadora CLST-DMHXX-01

**Proyecto:** Interfaz de Telemetría y Control CSAFE con ESP32 WROOM-32 y MAX3232  
**Equipo Destino:** Caminadora Life Fitness CLST-DMHXX-01 (Club Series Treadmill)  
**Puertos:** RJ45 P9 y P10 (Estándar FitLinxx CSAFE)  
**Fecha:** 2026-08-26  
**Versión:** 1.0.0  

---

## 1. Introducción y Propósito

El objetivo de este proyecto es diseñar, desarrollar e implementar un sistema embebido basado en el microcontrolador **ESP32 WROOM-32** y el transceptor **MAX3232** para comunicarse bidireccionalmente con la caminadora **Life Fitness CLST-DMHXX-01** a través de sus puertos RJ45 **P9** o **P10**.

El sistema actuará como Maestro CSAFE (Host), consultando en tiempo real las métricas de entrenamiento (velocidad, inclinación, distancia, tiempo, calorías quemadas, ritmo cardíaco) y exponiendo estos datos a través de una interfaz serial (USB-UART), Bluetooth Low Energy (BLE) y/o Wi-Fi para aplicaciones de fitness, registro de entrenamientos o domótica.

---

## 2. Requerimientos Funcionales (RF)

### RF-01: Comunicación Física e Interfaz Serial
- **RF-01.1:** El ESP32 debe comunicarse mediante un puerto UART de hardware (`UART2` / `Serial2`) configurado a 9600 baudios, 8 bits de datos, sin paridad y 1 bit de parada (8N1).
- **RF-01.2:** Los niveles lógicos TTL de 3.3V del ESP32 deben ser transformados a niveles de voltaje RS-232 ($\pm 5\text{V}$ a $\pm 12\text{V}$) mediante el integrado MAX3232 antes de entrar al puerto RJ45 de la caminadora.

### RF-02: Implementación del Protocolo CSAFE
- **RF-02.1:** El sistema debe construir tramas válidas según el estándar CSAFE (Start Flag `0xF1`, Data Payload, Checksum XOR, Stop Flag `0xF2`).
- **RF-02.2:** Debe soportar **Byte Stuffing / Des-stuffing** utilizando la bandera de escape `0xF3` para los bytes de control (`0xF0`, `0xF1`, `0xF2`, `0xF3`).
- **RF-02.3:** Debe calcular y verificar el Checksum XOR de 8 bits para cada trama transmitida y recibida.
- **RF-02.4:** Debe interpretar el byte de estado del esclavo (Status Byte) en cada respuesta para monitorear el estado operativo de la caminadora (Ready, Idle, In Use, Pause, Finished, etc.) y la validez de la trama anterior (Ok, Reject, Bad, Not Ready).

### RF-03: Consulta Periódica de Telemetría (Polling)
- **RF-03.1:** El firmware debe solicitar y decodificar periódicamente (cada 250 ms a 1000 ms) las siguientes métricas:
  - **Velocidad actual:** Comando `GETSPEED (0xA5)`.
  - **Inclinación / Grado:** Comando `GETGRADE (0xA8)`.
  - **Distancia acumulada:** Comando `GETHORIZONTAL (0xA1)`.
  - **Tiempo transcurrido:** Comando `GETTTIME (0xA0)`.
  - **Calorías totales quemadas:** Comando `GETCALORIES (0xA3)`.
  - **Frecuencia cardíaca (PPM / BPM):** Comando `GETHRCUR (0xB0)`.
  - **Cadencia / Pasos por minuto:** Comando `GETCADENCE (0xA7)`.
  - **Estado de la máquina:** Comando `GETSTATUS (0x80)`.

### RF-04: Puente Inalámbrico Bluetooth Low Energy (BLE FTMS)
- **RF-04.1 (Servicio Estándar FTMS):** El ESP32 debe actuar como un puente de telemetría y control inalámbrico implementando el estándar Bluetooth SIG **Fitness Machine Service (FTMS)** con UUID de servicio `0x1826`.
- **RF-04.2 (Transmisión de Datos de Caminadora):** Debe implementar la característica **Treadmill Data** (`0x2ACD`) con notificaciones periódicas (1 Hz a 2 Hz) enviando velocidad instantánea (0.01 km/h), inclinación (0.1 %), distancia total (metros), tiempo transcurrido (segundos), calorías quemadas (kcal) y frecuencia cardíaca (BPM).
- **RF-04.3 (Declaración de Capacidades):** Debe exponer la característica **Fitness Machine Feature** (`0x2ACC`) declarando soporte para caminadora (Treadmill), medición de velocidad, inclinación, distancia, ritmo cardíaco, tiempo y calorías.
- **RF-04.4 (Punto de Control Bidireccional - Control Point):** Debe implementar la característica **Fitness Machine Control Point** (`0x2AD9`) para permitir que aplicaciones como **Zwift**, **Kinomap**, **Rouvy** o **Peloton** soliciten control y ajusten la velocidad o inclinación objetivo mediante comandos CSAFE hacia la caminadora.
- **RF-04.5 (Estado de la Máquina):** Debe notificar cambios en la característica **Fitness Machine Status** (`0x2ADA`) al iniciar, pausar, reiniciar o modificar parámetros.
- **RF-04.6 (Servicio de Información de Dispositivo):** Debe exponer el servicio `0x180A` indicando como modelo `CLST-DMHXX-01` y fabricante `Life Fitness / ESP32`.

### RF-05: Transmisión Serial USB y Consola Interactiva (CLI)
- **RF-05.1 (Salida Serial USB):** El ESP32 debe imprimir por el puerto Serial principal (115200 baudios) un flujo de datos legible en formato texto y JSON estructurado.
- **RF-05.2 (Consola CLI):** Debe permitir enviar comandos interactivos (`status`, `poll`, `speed <val>`, `incline <val>`, `reset`, `idle`, `inuse`, `json`, `help`).

---

## 3. Requerimientos No Funcionales (RNF)

### RNF-01: Confiabilidad y Tolerancia a Fallos
- **RNF-01.1:** En caso de pérdida de comunicación o tramas corruptas, el sistema debe reintentar la solicitud tras un timeout (300 ms) sin bloquear el bucle principal (`non-blocking`).
- **RNF-01.2:** Implementación de máquina de estados robusta para reiniciar la sincronización CSAFE si la caminadora se apaga o entra en modo de ahorro de energía.

### RNF-02: Portabilidad del Código
- **RNF-02.1:** El código debe ser modular, desacoplado de la plataforma específica mediante clases en C++ (`CSAFEMaster`), permitiendo su compilación en PlatformIO (VS Code) y Arduino IDE.

---

## 4. Requerimientos Eléctricos y de Seguridad de Hardware

### RE-01: Protección contra Sobrecarga de Corriente
- **RE-01.1:** El manual del fabricante especifica que el puerto P9/P10 entrega entre 4.75V y 10V DC con una corriente máxima de **85 mA**. La garantía no cubre daños por exceso de carga.
- **RE-01.2:** **REQUERIMIENTO CRÍTICO:** El ESP32 consume entre 150 mA y 300 mA con Wi-Fi/BLE activo. Por lo tanto, **el ESP32 NO debe ser alimentado directamente desde el Pin 5 del conector RJ45**.
- **RE-01.3:** El ESP32 y el MAX3232 deben ser alimentados mediante una fuente externa USB de 5V (1A o 2A).
- **RE-01.4:** La masa (GND) del ESP32/MAX3232 debe conectarse a la masa de señal (Pin 7) del conector RJ45 para establecer una referencia de voltaje común.

### RE-02: Adaptación de Niveles de Voltaje
- **RE-02.1:** El MAX3232 debe alimentarse con el riel de 3.3V del ESP32 para que los niveles de salida hacia los GPIOs del ESP32 nunca superen 3.3V, protegiendo las entradas digitales del microcontrolador.
