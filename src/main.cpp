#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include "csafe_master.h"
#include "ble_ftms.h"
#include "bridge_commands.h"
#include "treadmill_simulator.h"
#include "debug_log.h"
#include "wifi_debug.h"

// =============================================================================
// Configuracion de Pines y Parametros
// =============================================================================
#define ESP32_RX2_PIN         16    // Conectar a MAX3232 TXD (Salida TTL R1OUT)
#define ESP32_TX2_PIN         17    // Conectar a MAX3232 RXD (Entrada TTL T1IN)
#define CSAFE_BAUDRATE        9600  // Baudrate estandar FitLinxx CSAFE
#define USB_SERIAL_BAUD       115200

#define POLLING_INTERVAL_MS   500   // Sondeo a la caminadora (2 Hz)
#define HANDSHAKE_INTERVAL_MS 2000  // Reintento ligero GETSTATUS si esta desconectada
#define BLE_NOTIFY_INTERVAL   500   // Notificacion Bluetooth FTMS (2 Hz)
#define LOG_INTERVAL_MS       2000  // Log de estado periodico (0.5 Hz)
#define CMD_QUEUE_LENGTH      8

#define BLE_DEVICE_NAME       "LifeFitness-CLST"
#define WIFI_MDNS_HOSTNAME    "lifefitness-bridge"

// Instancias principales
CSAFEMaster        csafe;
BLE_FTMS_Server    ftmsServer;
TreadmillSimulator simulator;
WiFiDebugServer    wifiDebug;
QueueHandle_t      bleCmdQueue = nullptr;

// Temporizadores no bloqueantes
unsigned long lastPollTime         = 0;
unsigned long lastBleNotifyTime    = 0;
unsigned long lastLogTime          = 0;
unsigned long lastHandshakeAttempt = 0;

// Prototipos
void processBleCommandQueue();
bool executeBridgeCommand(const BridgeCommand& cmd);
void processUsbSerialCLI();
void executeCLICommand(const String& rawInput);
void printHelpMenu();
void printSystemInfo();
String buildWebTelemetryJSON();
bool parseTwoArgs(const String& rest, String& arg1, String& arg2);

static const TreadmillTelemetry_t& getActiveTelemetry() {
    return simulator.isEnabled() ? simulator.getTelemetry() : csafe.getTelemetry();
}

// =============================================================================
// Setup
// =============================================================================
void setup() {
    Serial.begin(USB_SERIAL_BAUD);
    delay(600);

    DebugLog::println("============================================================");
    DebugLog::printf("   PUENTE CSAFE <-> BLE FTMS (%s)", FIRMWARE_VERSION);
    DebugLog::println("   Equipo Destino: Life Fitness CLST-DMHXX-01");
    DebugLog::println("============================================================");
    DebugLog::printf("[INIT] UART2 (RX: GPIO%d, TX: GPIO%d) @ %d bps 8N1",
                     ESP32_RX2_PIN, ESP32_TX2_PIN, CSAFE_BAUDRATE);

    // 1. Cola FreeRTOS para desacoplar Core 0 (NimBLE) de Core 1 (UART2 / loop)
    bleCmdQueue = xQueueCreate(CMD_QUEUE_LENGTH, sizeof(BridgeCommand));
    if (bleCmdQueue == nullptr) {
        DebugLog::println("[FATAL] No se pudo crear la cola de comandos FreeRTOS.");
    }

    // 2. Inicializa driver CSAFE sobre UART2
    csafe.begin(&Serial2, ESP32_RX2_PIN, ESP32_TX2_PIN, CSAFE_BAUDRATE);

    // 3. Inicializa servidor NimBLE FTMS
    ftmsServer.begin(bleCmdQueue, BLE_DEVICE_NAME);

    // 4. Inicializa servicio Wi-Fi Debug (Web UI + Telnet + mDNS + OTA) sin bloquear
    wifiDebug.begin(
        [](const String& cmd) { executeCLICommand(cmd); },
        []() -> String { return buildWebTelemetryJSON(); },
        WIFI_MDNS_HOSTNAME
    );

    DebugLog::println("[INIT] Sistema listo. Escribe 'help' por USB, Telnet o Consola Web.");
    printHelpMenu();
}

// =============================================================================
// Procesamiento seguro en Core 1 de ordenes encoladas desde BLE Control Point
// =============================================================================
void processBleCommandQueue() {
    if (bleCmdQueue == nullptr) return;

    BridgeCommand cmd;
    while (xQueueReceive(bleCmdQueue, &cmd, 0) == pdTRUE) {
        bool ok = executeBridgeCommand(cmd);
        ftmsServer.completeControlCommand(cmd, ok);
    }
}

bool executeBridgeCommand(const BridgeCommand& cmd) {
    if (simulator.isEnabled()) {
        switch (cmd.type) {
            case BridgeCommandType::RESET:
                DebugLog::println("[SIM-BRIDGE] Reset");
                return simulator.reset();
            case BridgeCommandType::SET_SPEED:
                DebugLog::printf("[SIM-BRIDGE] SetSpeed -> %.2f km/h", cmd.value);
                return simulator.setTargetSpeed(cmd.value);
            case BridgeCommandType::SET_INCLINE:
                DebugLog::printf("[SIM-BRIDGE] SetIncline -> %.1f %%", cmd.value);
                return simulator.setTargetIncline(cmd.value);
            case BridgeCommandType::START_RESUME:
                DebugLog::println("[SIM-BRIDGE] Start/Resume");
                return simulator.startOrResume();
            case BridgeCommandType::PAUSE:
                DebugLog::println("[SIM-BRIDGE] Pause");
                return simulator.pause();
            case BridgeCommandType::STOP:
                DebugLog::println("[SIM-BRIDGE] Stop");
                return simulator.stop();
            default:
                return false;
        }
    }

    // Modo real CSAFE (UART2)
    switch (cmd.type) {
        case BridgeCommandType::RESET:
            DebugLog::println("[PUENTE] Reset -> CSAFE_RESET");
            return csafe.reset();

        case BridgeCommandType::SET_SPEED: {
            DebugLog::printf("[PUENTE] SetSpeed -> %.2f km/h via CSAFE", cmd.value);
            const TreadmillTelemetry_t& t = csafe.getTelemetry();
            if (t.state != CSAFE_STATE_IN_USE && t.state != CSAFE_STATE_MANUAL && cmd.value > 0.05f) {
                csafe.goInUse();
                vTaskDelay(pdMS_TO_TICKS(40));
            }
            return csafe.setTargetSpeed(cmd.value);
        }

        case BridgeCommandType::SET_INCLINE:
            DebugLog::printf("[PUENTE] SetIncline -> %.1f %% via CSAFE", cmd.value);
            return csafe.setTargetIncline(cmd.value);

        case BridgeCommandType::START_RESUME:
            DebugLog::println("[PUENTE] Start/Resume -> CSAFE_GOINUSE");
            csafe.goInUse();
            return true;

        case BridgeCommandType::PAUSE:
            DebugLog::println("[PUENTE] Pause -> Velocidad 0 + CSAFE_GOREADY");
            csafe.setTargetSpeed(0.0f);
            vTaskDelay(pdMS_TO_TICKS(30));
            return csafe.goReady() || true;

        case BridgeCommandType::STOP:
            DebugLog::println("[PUENTE] Stop -> Detencion completa del tapiz");
            csafe.stopBelt();
            return true;

        default:
            return false;
    }
}

// =============================================================================
// Loop Principal (Core 1)
// =============================================================================
void loop() {
    unsigned long now = millis();

    // 1. Atender Wi-Fi Debug (HTTP + Telnet + OTA)
    wifiDebug.update();
    if (wifiDebug.isOtaInProgress()) {
        return; // Priorizar escritura flash limpia durante OTA
    }

    // 2. Procesar comandos escritos por USB Serial
    processUsbSerialCLI();

    // 3. Ejecutar comandos BLE pendientes (acceso exclusivo a UART2)
    processBleCommandQueue();

    // 4. Actualizar fuente de telemetria (Simulador o CSAFE real)
    if (simulator.isEnabled()) {
        simulator.update(now);
    } else {
        csafe.checkConnectionTimeout(5000);
        const TreadmillTelemetry_t& telem = csafe.getTelemetry();

        if (!telem.is_connected) {
            if (now - lastHandshakeAttempt >= HANDSHAKE_INTERVAL_MS) {
                lastHandshakeAttempt = now;
                if (csafe.ping()) {
                    DebugLog::printf("[CSAFE] Caminadora detectada (Estado: %s)",
                                     csafe.getTelemetry().state_str);
                }
            }
        } else if (now - lastPollTime >= POLLING_INTERVAL_MS) {
            lastPollTime = now;
            csafe.pollAllMetrics();
        }
    }

    // 5. Notificacion BLE FTMS (0x2ACD) siempre activa a 2 Hz
    if (now - lastBleNotifyTime >= BLE_NOTIFY_INTERVAL) {
        lastBleNotifyTime = now;
        if (ftmsServer.isClientConnected()) {
            ftmsServer.notifyTreadmillData(getActiveTelemetry());
        }
    }

    // 6. Log periodico resumido (visible en USB, Web UI y Telnet)
    if (now - lastLogTime >= LOG_INTERVAL_MS) {
        lastLogTime = now;
        const TreadmillTelemetry_t& t = getActiveTelemetry();
        DebugLog::printf("[%s] St:%s Link:%s BLE:%s | Vel:%.2f km/h Inc:%.1f%% Dist:%.2fkm T:%02u:%02u:%02u Cal:%u FC:%u",
                         t.is_simulated ? "SIM" : "CSAFE",
                         t.state_str ? t.state_str : "UNKNOWN",
                         t.is_connected ? "ON" : "OFF",
                         ftmsServer.isClientConnected() ? "ON" : "off",
                         t.speed_kmh, t.incline_percent, t.distance_km,
                         t.time_hours, t.time_minutes, t.time_seconds,
                         t.calories, t.heart_rate_bpm);
    }
}

// =============================================================================
// JSON enriquecido para el Dashboard Web (/api/telemetry)
// =============================================================================
String buildWebTelemetryJSON() {
    String base = CSAFEMaster::telemetryToJSON(getActiveTelemetry());
    if (base.endsWith("}")) {
        base.remove(base.length() - 1);
    }
    char extra[192];
    snprintf(extra, sizeof(extra),
             ",\"ble_connected\":%s,\"wifi_connected\":%s,\"wifi_rssi\":%ld,"
             "\"free_heap\":%u,\"debug_hex\":%s,\"fw\":\"%s\"}",
             ftmsServer.isClientConnected() ? "true" : "false",
             wifiDebug.isConnected() ? "true" : "false",
             (long)wifiDebug.getRSSI(),
             (unsigned int)ESP.getFreeHeap(),
             csafe.isDebugHexEnabled() ? "true" : "false",
             FIRMWARE_VERSION);
    base += extra;
    return base;
}

// =============================================================================
// Parser de argumentos con soporte de comillas: wifi set "Mi Red" "Mi Clave"
// =============================================================================
bool parseTwoArgs(const String& rest, String& arg1, String& arg2) {
    String s = rest;
    s.trim();
    if (s.length() == 0) return false;

    auto extractNext = [&](int& pos, String& out) -> bool {
        while (pos < (int)s.length() && s[pos] == ' ') ++pos;
        if (pos >= (int)s.length()) return false;

        if (s[pos] == '"') {
            ++pos;
            int start = pos;
            while (pos < (int)s.length() && s[pos] != '"') ++pos;
            out = s.substring(start, pos);
            if (pos < (int)s.length() && s[pos] == '"') ++pos;
            return true;
        } else {
            int start = pos;
            while (pos < (int)s.length() && s[pos] != ' ') ++pos;
            out = s.substring(start, pos);
            return true;
        }
    };

    int idx = 0;
    if (!extractNext(idx, arg1)) return false;
    // El password puede ser vacio (red abierta)
    if (!extractNext(idx, arg2)) {
        arg2 = "";
    }
    return arg1.length() > 0;
}

// =============================================================================
// Consola Unificada (USB Serial + Web UI + Telnet)
// =============================================================================
void processUsbSerialCLI() {
    if (!Serial.available()) return;

    String input = Serial.readStringUntil('\n');
    input.trim();
    if (input.length() == 0) return;

    executeCLICommand(input);
}

void executeCLICommand(const String& rawInput) {
    String input = rawInput;
    input.trim();
    if (input.length() == 0) return;

    // No exponer la contrasena Wi-Fi en los logs compartidos
    if (input.startsWith("wifi set ") || input.startsWith("WIFI SET ")) {
        DebugLog::println("[CLI] > wifi set <SSID> ********");
    } else {
        DebugLog::printf("[CLI] > %s", input.c_str());
    }

    if (input.equalsIgnoreCase("help") || input.equalsIgnoreCase("?")) {
        printHelpMenu();
    } else if (input.equalsIgnoreCase("info")) {
        printSystemInfo();
    } else if (input.equalsIgnoreCase("ping") || input.equalsIgnoreCase("status")) {
        if (csafe.ping()) {
            DebugLog::printf("[CLI] Ping OK. Estado=%s (prev=%s)",
                             csafe.getTelemetry().state_str,
                             csafe_prev_status_to_string(csafe.getTelemetry().prev_status));
        } else {
            DebugLog::println("[CLI] Sin respuesta CSAFE en UART2.");
        }
    } else if (input.equalsIgnoreCase("poll")) {
        bool ok = csafe.pollAllMetrics();
        DebugLog::printf("[CLI] Poll %s -> %s", ok ? "OK" : "TIMEOUT",
                         csafe.getTelemetryJSON().c_str());
    } else if (input.equalsIgnoreCase("json")) {
        DebugLog::println(buildWebTelemetryJSON());
    } else if (input.equalsIgnoreCase("reset")) {
        if (simulator.isEnabled()) simulator.reset(); else csafe.reset();
        DebugLog::println("[CLI] RESET ejecutado.");
    } else if (input.equalsIgnoreCase("idle")) {
        if (simulator.isEnabled()) simulator.stop(); else csafe.goIdle();
        DebugLog::println("[CLI] GO_IDLE enviado.");
    } else if (input.equalsIgnoreCase("ready")) {
        csafe.goReady();
        DebugLog::println("[CLI] GO_READY enviado.");
    } else if (input.equalsIgnoreCase("inuse")) {
        if (simulator.isEnabled()) simulator.startOrResume(); else csafe.goInUse();
        DebugLog::println("[CLI] GO_IN_USE enviado.");
    } else if (input.equalsIgnoreCase("stop")) {
        if (simulator.isEnabled()) simulator.stop(); else csafe.stopBelt();
        DebugLog::println("[CLI] STOP ejecutado.");
    } else if (input.startsWith("speed ") || input.startsWith("vel ")) {
        float speed = input.substring(input.indexOf(' ') + 1).toFloat();
        if (!ftms_packet::isSpeedTargetValid(speed)) {
            DebugLog::printf("[CLI] Velocidad fuera de rango (0.0 o %.1f-%.1f km/h).",
                             ftms_packet::SPEED_MIN_KMH, ftms_packet::SPEED_MAX_KMH);
        } else {
            bool ok = simulator.isEnabled() ? simulator.setTargetSpeed(speed) : csafe.setTargetSpeed(speed);
            DebugLog::printf("[CLI] Velocidad %.2f km/h -> %s", speed, ok ? "OK" : "ERROR");
        }
    } else if (input.startsWith("incline ") || input.startsWith("inc ")) {
        float inc = input.substring(input.indexOf(' ') + 1).toFloat();
        if (!ftms_packet::isInclineTargetValid(inc)) {
            DebugLog::printf("[CLI] Inclinacion fuera de rango (%.1f-%.1f %%).",
                             ftms_packet::INCLINE_MIN_PCT, ftms_packet::INCLINE_MAX_PCT);
        } else {
            bool ok = simulator.isEnabled() ? simulator.setTargetIncline(inc) : csafe.setTargetIncline(inc);
            DebugLog::printf("[CLI] Inclinacion %.1f %% -> %s", inc, ok ? "OK" : "ERROR");
        }
    } else if (input.equalsIgnoreCase("debug hex on")) {
        csafe.setDebugHex(true);
        DebugLog::println("[CLI] Sniffer CSAFE HEX activado.");
    } else if (input.equalsIgnoreCase("debug hex off")) {
        csafe.setDebugHex(false);
        DebugLog::println("[CLI] Sniffer CSAFE HEX desactivado.");
    } else if (input.equalsIgnoreCase("sim on")) {
        simulator.setEnabled(true);
        DebugLog::println("[CLI] Modo SIMULADOR activado. Puedes probar Zwift/Kinni sin caminadora.");
    } else if (input.equalsIgnoreCase("sim off")) {
        simulator.setEnabled(false);
        DebugLog::println("[CLI] Modo SIMULADOR desactivado. Volviendo a enlace CSAFE real.");
    } else if (input.startsWith("sim hr ")) {
        int bpm = input.substring(7).toInt();
        if (bpm < 0) bpm = 0;
        if (bpm > 240) bpm = 240;
        simulator.setHeartRate((uint8_t)bpm);
        DebugLog::printf("[CLI] FC simulada ajustada a %d bpm.", bpm);
    } else if (input.equalsIgnoreCase("strict on")) {
        ftmsServer.setStrictControlCheck(true);
        DebugLog::println("[CLI] Verificacion estricta de Request Control FTMS activada.");
    } else if (input.equalsIgnoreCase("strict off")) {
        ftmsServer.setStrictControlCheck(false);
        DebugLog::println("[CLI] Verificacion estricta de Request Control FTMS desactivada.");
    } else if (input.equalsIgnoreCase("wifi status")) {
        wifiDebug.printStatus();
    } else if (input.equalsIgnoreCase("wifi on")) {
        wifiDebug.setEnabled(true);
    } else if (input.equalsIgnoreCase("wifi off")) {
        wifiDebug.setEnabled(false);
    } else if (input.equalsIgnoreCase("wifi clear")) {
        wifiDebug.clearCredentials();
    } else if (input.startsWith("wifi set ") || input.startsWith("WIFI SET ")) {
        String ssid, pass;
        if (parseTwoArgs(input.substring(9), ssid, pass)) {
            wifiDebug.setCredentials(ssid, pass);
        } else {
            DebugLog::println("[CLI] Uso: wifi set \"MiSSID\" \"MiClave\"");
        }
    } else {
        DebugLog::printf("[CLI] Comando no reconocido: '%s'. Escribe 'help'.", input.c_str());
    }
}

void printSystemInfo() {
    const TreadmillTelemetry_t& t = getActiveTelemetry();
    DebugLog::println("-------------------- DIAGNOSTICO SISTEMA --------------------");
    DebugLog::printf(" Firmware       : %s", FIRMWARE_VERSION);
    DebugLog::printf(" Modo activo    : %s", simulator.isEnabled() ? "SIMULADOR" : "CSAFE REAL (UART2)");
    DebugLog::printf(" BLE Cliente    : %s (Control: %s)",
                     ftmsServer.isClientConnected() ? "CONECTADO" : "Desconectado",
                     ftmsServer.isControlGranted() ? "SI" : "NO");
    DebugLog::printf(" Wi-Fi Debug    : %s (IP: %s | http://%s.local | RSSI: %ld dBm)",
                     wifiDebug.isConnected() ? "CONECTADO" : "Desconectado",
                     wifiDebug.getIP().c_str(),
                     wifiDebug.getHostname().c_str(),
                     (long)wifiDebug.getRSSI());
    DebugLog::printf(" Debug HEX      : %s", csafe.isDebugHexEnabled() ? "ON" : "OFF");
    DebugLog::printf(" CSAFE Link     : %s (Estado=%s, Prev=%s)",
                     t.is_connected ? "ON" : "OFF",
                     t.state_str, csafe_prev_status_to_string(t.prev_status));
    DebugLog::printf(" Unidades CSAFE : speed=0x%02X grade=0x%02X dist=0x%02X",
                     t.last_speed_unit, t.last_grade_unit, t.last_distance_unit);
    DebugLog::printf(" Contadores     : TX=%lu RX=%lu CHK_ERR=%lu TIMEOUT=%lu",
                     (unsigned long)t.frames_sent, (unsigned long)t.frames_received,
                     (unsigned long)t.checksum_errors, (unsigned long)t.timeouts);
    DebugLog::printf(" Heap libre     : %u bytes", ESP.getFreeHeap());
    DebugLog::println("-------------------------------------------------------------");
}

void printHelpMenu() {
    DebugLog::println("------------------------------------------------------------");
    DebugLog::println(" Comandos CLI (USB Serial / Consola Web / Telnet):");
    DebugLog::println("  help / ?                 - Muestra este menu");
    DebugLog::println("  info                     - Diagnostico BLE, Wi-Fi, CSAFE y RAM");
    DebugLog::println("  ping / status / poll     - Pruebas de enlace CSAFE");
    DebugLog::println("  json                     - Telemetria completa en JSON");
    DebugLog::println("  reset / idle / ready / inuse / stop");
    DebugLog::println("  speed <kmh> / incline <%>- Control manual");
    DebugLog::println("  debug hex on|off         - Sniffer crudo TX/RX en hexadecimal");
    DebugLog::println("  sim on|off / sim hr <bpm>- Simulador interno para Zwift/Kinni");
    DebugLog::println("  wifi set \"SSID\" \"PASS\"   - Guarda Wi-Fi en NVS y conecta");
    DebugLog::println("  wifi status|on|off|clear - Gestion de Wi-Fi Debug y OTA");
    DebugLog::println("------------------------------------------------------------");
}
