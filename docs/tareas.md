# Hoja de Ruta y Lista de Tareas (Tasks Roadmap)

**Proyecto:** Pasarela de Comunicación CSAFE a BLE FTMS para Caminadora CLST-DMHXX-01  
**Dispositivo:** ESP32 WROOM-32 + Transceptor MAX3232  
**Última Actualización:** 2026-08-26 (Versión 2.0.0 - Soporte Completo BLE FTMS)  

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
