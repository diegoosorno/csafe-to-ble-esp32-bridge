# Lista de Materiales y Componentes (BOM)

**Proyecto:** Pasarela CSAFE para Caminadora Life Fitness CLST-DMHXX-01  
**Fecha:** 2026-08-26  
**Versión:** 1.0.0  

---

## 1. Estado de Componentes

### 1.1 Componentes con los que ya cuentas:
1. **ESP32 WROOM-32** (Placa de desarrollo DevKit de 30 o 38 pines con microUSB/Type-C).
2. **Módulo MAX3232** (Placa transceptora RS-232 a TTL de 3.3V/5V).

---

## 2. Componentes Adicionales Necesarios (Faltantes)

Para completar el montaje físico y la puesta en marcha segura del proyecto, necesitarás los siguientes elementos:

| Ítem | Componente | Cantidad | Descripción y Especificaciones Recomendadas | Propósito en el Proyecto |
| :---: | :--- | :---: | :--- | :--- |
| **1** | **Cable Patch Cord RJ45 (Ethernet Cat5e / Cat6)** | 1 unidad | Longitud de 1 a 2 metros. Un extremo con conector RJ45 macho y el otro extremo cortado/pelado, o cable patch normal. | Conectar al puerto P9 o P10 de la consola de la caminadora. |
| **2** | **Adaptador / Breakout Board RJ45 a Bornera (Opcional pero muy recomendado)** | 1 unidad | Módulo con conector hembra RJ45 a 8 bornes con tornillos (Screw Terminal Breakout). | Facilita la conexión sin necesidad de pelar cables finos y evita errores de conexionado o falsos contactos. |
| **3** | **Fuente de Alimentación USB (5V 1A o 2A)** | 1 unidad | Cargador de pared USB estándar o puerto USB de la PC / Laptop. | Alimentar de forma estable el ESP32 y MAX3232 sin sobrecargar el puerto de la caminadora. |
| **4** | **Cable USB a MicroUSB / USB-C** | 1 unidad | Cable de datos y alimentación para programar y monitorear el ESP32 desde la PC. | Programación y depuración Serial a 115200 baudios. |
| **5** | **Cables Jumper Dupont** | 6 a 8 unidades | Cables hembra-hembra o macho-hembra según los conectores de tu ESP32 y placa MAX3232. | Interconexión entre ESP32 y MAX3232 (VCC, GND, GPIO16, GPIO17). |
| **6** | **Protoboard / Placa de pruebas pequeña (Opcional)** | 1 unidad | Mini breadboard de 170 o 400 puntos. | Para organizar el montaje en banco de pruebas antes de instalarlo permanentemente. |
| **7** | **Tubo termocontraíble o Cinta Aislante** | 1 tramo | Aislante eléctrico. | Aislar el cable del Pin 5 (Blanco/Azul) para garantizar que jamás toque ninguna pista activa. |

---

## 3. Justificación Técnica de Componentes Críticos

### ¿Por qué es indispensable el módulo MAX3232?
- La norma RS-232 transmite señales eléctricas con voltajes oscilantes entre $+5\text{V}/+12\text{V}$ (0 lógico) y $-5\text{V}/-12\text{V}$ (1 lógico).
- Los microcontroladores modernos como el ESP32 operan a **$3.3\text{V}$ TTL** y cualquier voltaje negativo o superior a $3.6\text{V}$ quemará de inmediato los pines de entrada/salida (GPIO).
- El **MAX3232** contiene bombas de carga internas con capacitores que convierten de manera segura y bidireccional los niveles de $-12\text{V}\dots+12\text{V}$ a $0\text{V}\dots3.3\text{V}$.

### ¿Por qué se requiere fuente USB externa y NO usar el Pin 5 del RJ45?
- El manual de Life Fitness establece explícitamente:
  > *"These ports comply with the Fitlinxx CSAFE specification dated August 4, 2004 stating: 4.75VDC to 10VDC; maximum current of 85mA. Any Product damage caused by a load exceeding this FitLinxx CSAFE specification is not covered by warranty."*
- El ESP32 consume en reposo unos 30-50 mA, pero durante la inicialización o transmisión de radio (Wi-Fi o BLE) genera pulsos transitorios de corriente de **hasta 280 mA**.
- Si se conectara al Pin 5:
  1. Se sobrepasaría el límite de 85 mA de la consola.
  2. Provocaría caídas de tensión (Brownouts) que reiniciarían continuamente el ESP32.
  3. Podría dañar la placa principal de la caminadora.
- Por tanto, la solución más segura y profesional es usar la alimentación USB externa de 5V y unir únicamente la línea de masa común (**GND**, Pin 7).
