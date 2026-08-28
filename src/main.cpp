#include <Arduino.h>
#include "csafe_master.h"
#include "ble_ftms.h"

// =============================================================================
// Configuración de Pines y Parámetros
// =============================================================================
#define ESP32_RX2_PIN         16    // Conectar a MAX3232 TXD (Salida TTL R1OUT)
#define ESP32_TX2_PIN         17    // Conectar a MAX3232 RXD (Entrada TTL T1IN)
#define CSAFE_BAUDRATE        9600  // Baudrate estándar FitLinxx CSAFE
#define USB_SERIAL_BAUD       115200

#define POLLING_INTERVAL_MS   500   // Sondeo a la caminadora (2 Hz)
#define BLE_NOTIFY_INTERVAL   500   // Notificación Bluetooth FTMS (2 Hz)
#define JSON_LOG_INTERVAL     1000  // Log USB Serial (1 Hz)

#define BLE_DEVICE_NAME       "LifeFitness-CLST" // Nombre visible en Zwift / Kinomap

// Instancias del controlador CSAFE y servidor BLE FTMS
CSAFEMaster csafe;
BLE_FTMS_Server ftmsServer;

// Temporizadores no bloqueantes
unsigned long lastPollTime = 0;
unsigned long lastBleNotifyTime = 0;
unsigned long lastJsonLogTime = 0;
unsigned long lastHandshakeAttempt = 0;

// Prototipos de funciones
void processUserCLI();
void printHelpMenu();
void setupFtmsCallbacks();

// =============================================================================
// Setup
// =============================================================================
void setup() {
    Serial.begin(USB_SERIAL_BAUD);
    delay(1000);

    Serial.println("\n============================================================");
    Serial.println("   PUENTE CSAFE a BLE FTMS - CAMINADORA CLST-DMHXX-01");
    Serial.println("============================================================");
    Serial.printf("[INIT] Configurando UART2 (RX: GPIO%d, TX: GPIO%d) a %d bps...\n",
                  ESP32_RX2_PIN, ESP32_TX2_PIN, CSAFE_BAUDRATE);

    // 1. Inicializa UART2 hacia el módulo MAX3232
    csafe.begin(&Serial2, ESP32_RX2_PIN, ESP32_TX2_PIN, CSAFE_BAUDRATE);

    // 2. Configura los callbacks de control bidireccional desde la app (Zwift)
    setupFtmsCallbacks();

    // 3. Inicializa el Servidor BLE FTMS estándar (Fitness Machine Service 0x1826)
    ftmsServer.begin(BLE_DEVICE_NAME);

    Serial.println("[INIT] Sistema listo. Iniciando sincronizacion CSAFE con la caminadora...");
    printHelpMenu();
}

// =============================================================================
// Configuración de Callbacks de Control Bidireccional
// =============================================================================
void setupFtmsCallbacks() {
    // La app solicita cambio de velocidad
    ftmsServer.onSetSpeed([](float speed_kmh) -> bool {
        Serial.printf("[PUENTE] Ajustando velocidad en caminadora a %.2f km/h vía CSAFE...\n", speed_kmh);
        return csafe.setTargetSpeed(speed_kmh);
    });

    // La app solicita cambio de inclinación
    ftmsServer.onSetIncline([](float incline_pct) -> bool {
        Serial.printf("[PUENTE] Ajustando inclinacion en caminadora a %.1f %% vía CSAFE...\n", incline_pct);
        return csafe.setTargetIncline(incline_pct);
    });

    // La app solicita Iniciar / Reanudar
    ftmsServer.onStartResume([]() -> bool {
        Serial.println("[PUENTE] Iniciando sesion vía CSAFE (GO_IN_USE)...");
        return csafe.goInUse();
    });

    // La app solicita Pausar / Detener
    ftmsServer.onStopPause([](bool pause) -> bool {
        Serial.printf("[PUENTE] Orden de %s enviada vía CSAFE...\n", pause ? "PAUSA" : "DETENCION");
        return pause ? csafe.queryStatus() : csafe.goIdle();
    });

    // La app solicita Reset
    ftmsServer.onReset([]() -> bool {
        Serial.println("[PUENTE] Reseteando consola vía CSAFE...");
        return csafe.reset();
    });
}

// =============================================================================
// Loop Principal
// =============================================================================
void loop() {
    unsigned long currentMillis = millis();

    // 1. Procesar comandos introducidos por el usuario en el Monitor Serie USB
    processUserCLI();

    const TreadmillTelemetry_t& telem = csafe.getTelemetry();

    // 2. Sincronización Inicial (Handshake) si la caminadora está desconectada
    //    CORRECCIÓN v2.2: ya NO hay 'return' aquí para no bloquear las notificaciones BLE.
    //    Kinni FTMS Checker necesita recibir paquetes incluso cuando CSAFE no responde.
    if (!telem.is_connected) {
        if (currentMillis - lastHandshakeAttempt >= 1500) {
            lastHandshakeAttempt = currentMillis;
            Serial.println("[CSAFE] Intentando handshake con la caminadora...");
            csafe.reset();
            delay(80);
            if (csafe.ping()) {
                Serial.println("[CSAFE] ¡Caminadora detectada y sincronizada!");
                csafe.goIdle();
            } else {
                Serial.println("[CSAFE] Sin respuesta. Verifique cables RJ45.");
            }
        }
        // Sin 'return' — el loop continúa hacia las notificaciones BLE
    }

    // 3. Sondeo Periódico de Métricas CSAFE (solo si hay conexión)
    if (telem.is_connected && (currentMillis - lastPollTime >= POLLING_INTERVAL_MS)) {
        lastPollTime = currentMillis;
        csafe.pollAllMetrics();
    }

    // 4. Notificación BLE FTMS (0x2ACD) — SE ENVÍA SIEMPRE aunque CSAFE no responda.
    //    Con CSAFE desconectado, se notifican ceros (velocidad=0, inclinación=0, etc.)
    //    Esto es lo que el FTMS Checker de Kinni necesita para contar paquetes en reposo.
    if (currentMillis - lastBleNotifyTime >= BLE_NOTIFY_INTERVAL) {
        lastBleNotifyTime = currentMillis;
        if (ftmsServer.isClientConnected()) {
            ftmsServer.notifyTreadmillData(telem);
        }
    }

    // 5. Emisión de Logs y JSON por Serial USB
    if (currentMillis - lastJsonLogTime >= JSON_LOG_INTERVAL) {
        lastJsonLogTime = currentMillis;
        csafe.printTelemetry(Serial);
        Serial.printf("[JSON] %s\n", csafe.getTelemetryJSON().c_str());
    }
}

// =============================================================================
// Consola de Comandos USB (CLI)
// =============================================================================
void processUserCLI() {
    if (!Serial.available()) return;

    String input = Serial.readStringUntil('\n');
    input.trim();
    if (input.length() == 0) return;

    Serial.printf("\n[CLI] Comando recibido: '%s'\n", input.c_str());

    if (input.equalsIgnoreCase("help") || input.equalsIgnoreCase("?")) {
        printHelpMenu();
    } else if (input.equalsIgnoreCase("ping") || input.equalsIgnoreCase("status")) {
        if (csafe.ping()) {
            Serial.println("[CLI] Ping OK. Caminadora respondiendo.");
        } else {
            Serial.println("[CLI] Error: Sin respuesta de la caminadora.");
        }
    } else if (input.equalsIgnoreCase("poll")) {
        csafe.pollAllMetrics();
        csafe.printTelemetry(Serial);
    } else if (input.equalsIgnoreCase("json")) {
        Serial.println(csafe.getTelemetryJSON());
    } else if (input.equalsIgnoreCase("reset")) {
        csafe.reset();
        Serial.println("[CLI] Enviado RESET a la caminadora.");
    } else if (input.equalsIgnoreCase("idle")) {
        csafe.goIdle();
        Serial.println("[CLI] Enviado GO_IDLE.");
    } else if (input.equalsIgnoreCase("inuse")) {
        csafe.goInUse();
        Serial.println("[CLI] Enviado GO_IN_USE.");
    } else if (input.startsWith("speed ") || input.startsWith("vel ")) {
        float speed = input.substring(input.indexOf(' ') + 1).toFloat();
        Serial.printf("[CLI] Fijando velocidad objetivo a: %.2f km/h\n", speed);
        csafe.setTargetSpeed(speed);
    } else if (input.startsWith("incline ") || input.startsWith("inc ")) {
        float inc = input.substring(input.indexOf(' ') + 1).toFloat();
        Serial.printf("[CLI] Fijando inclinacion objetivo a: %.1f %%\n", inc);
        csafe.setTargetIncline(inc);
    } else {
        Serial.printf("[CLI] Comando no reconocido: '%s'. Escriba 'help' para ver opciones.\n", input.c_str());
    }
}

void printHelpMenu() {
    Serial.println("\n------------------------------------------------------------");
    Serial.println(" Comandos Disponibles por USB Serial (115200 bps):");
    Serial.println("  help / ?          - Muestra este menu de ayuda");
    Serial.println("  ping / status     - Envia GETSTATUS a la caminadora");
    Serial.println("  poll              - Fuerza una consulta completa de metricas");
    Serial.println("  json              - Imprime la telemetria actual en formato JSON");
    Serial.println("  reset             - Envia orden de RESET a la consola");
    Serial.println("  idle              - Pasa la caminadora a estado IDLE");
    Serial.println("  inuse             - Pasa la caminadora a estado IN_USE");
    Serial.println("  speed <kmh>       - Establece velocidad objetivo (ej: speed 8.5)");
    Serial.println("  incline <porc>    - Establece inclinacion objetivo (ej: incline 3.0)");
    Serial.println("------------------------------------------------------------\n");
}
