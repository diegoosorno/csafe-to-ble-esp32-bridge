#include <Arduino.h>
#include <Preferences.h>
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
#define BLE_NOTIFY_INTERVAL   500   // Notificacion Bluetooth FTMS + RSC (2 Hz)
#define LOG_INTERVAL_MS       2000  // Log de estado periodico (0.5 Hz)
#define ODOMETER_INTERVAL_MS  60000 // Refresco periodico del odometro de fabrica (1 min)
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
unsigned long lastOdometerRefresh  = 0;
bool          hwInfoQueriedOnce    = false;

// Prototipos
ftms_packet::FtmsControlMode loadFtmsControlMode();
void saveFtmsControlMode(ftms_packet::FtmsControlMode mode);
void loadUserProfile(uint16_t& weight_kg, uint8_t& age, uint8_t& gender);
void saveUserProfile(uint16_t weight_kg, uint8_t age, uint8_t gender);
void processBleCommandQueue();
bool executeBridgeCommand(const BridgeCommand& cmd);
void processUsbSerialCLI();
void executeCLICommand(const String& rawInput);
void printHelpMenu();
void printSystemInfo();
void printHardwareInfo();
String buildWebTelemetryJSON();
String buildWebHardwareJSON();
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

    // 2. Inicializa driver CSAFE sobre UART2 + carga perfil de usuario NVS (default 70 kg, 35 anos, M)
    csafe.begin(&Serial2, ESP32_RX2_PIN, ESP32_TX2_PIN, CSAFE_BAUDRATE);
    uint16_t uWeight = 70;
    uint8_t uAge = 35, uGender = 1;
    loadUserProfile(uWeight, uAge, uGender);
    csafe.setUserProfile(uWeight, uAge, uGender);
    DebugLog::printf("[INIT] Perfil usuario CSAFE: %u kg, %u anos, %s",
                     (unsigned int)uWeight, (unsigned int)uAge, (uGender == 2) ? "F" : "M");

    // 3. Inicializa servidor NimBLE FTMS (modos NVS: off | incline | full)
    ftms_packet::FtmsControlMode ftmsMode = loadFtmsControlMode();
    ftmsServer.begin(bleCmdQueue, BLE_DEVICE_NAME, ftmsMode);

    // 4. Inicializa servicio Wi-Fi Debug (Web UI + Telnet + mDNS + OTA) sin bloquear
    wifiDebug.setHardwareBuilder([]() -> String { return buildWebHardwareJSON(); });
    wifiDebug.setOtaStateHandler([](bool active) {
        ftmsServer.setAdvertisingPaused(active);
    });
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
        ftmsServer.completeControlCommand(cmd, ok, getActiveTelemetry());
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
                return simulator.setTargetSpeed(cmd.value, false);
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
            if (t.state != CSAFE_STATE_IN_USE && t.state != CSAFE_STATE_MANUAL &&
                t.state != CSAFE_STATE_OFFLINE && cmd.value > 0.05f) {
                csafe.goInUse();
                vTaskDelay(pdMS_TO_TICKS(40));
            }
            return csafe.setTargetSpeed(cmd.value);
        }

        case BridgeCommandType::SET_INCLINE: {
            const TreadmillTelemetry_t& t = csafe.getTelemetry();
            DebugLog::printf("[PUENTE] SetIncline -> %.1f %% via CSAFE (St:%s)",
                             cmd.value, t.state_str ? t.state_str : "?");
            if (t.state == CSAFE_STATE_MANUAL || t.state == CSAFE_STATE_OFFLINE) {
                DebugLog::println("[PUENTE] Aviso: en MANUAL/OFFLINE (Quick Start) la CLST ignora elevacion; usa Start+Intro (IN_USE).");
            }
            return csafe.setTargetIncline(cmd.value);
        }

        case BridgeCommandType::START_RESUME:
            DebugLog::println("[PUENTE] Start/Resume -> Secuencia CSAFE GOINUSE");
            return csafe.goInUse();

        case BridgeCommandType::PAUSE:
            DebugLog::println("[PUENTE] Pause -> CSAFE_GOREADY");
            return csafe.goReady();

        case BridgeCommandType::STOP:
            DebugLog::println("[PUENTE] Stop -> Detencion completa del tapiz");
            return csafe.stopBelt();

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
                    if (!hwInfoQueriedOnce) {
                        hwInfoQueriedOnce = true;
                        csafe.queryHardwareInfo();
                        lastOdometerRefresh = now;
                    }
                }
            }
        } else {
            if (!hwInfoQueriedOnce) {
                hwInfoQueriedOnce = true;
                csafe.queryHardwareInfo();
                lastOdometerRefresh = now;
            }
            if (now - lastPollTime >= POLLING_INTERVAL_MS) {
                lastPollTime = now;
                csafe.pollAllMetrics();
            }
            if (now - lastOdometerRefresh >= ODOMETER_INTERVAL_MS) {
                lastOdometerRefresh = now;
                csafe.queryOdometer();
            }
        }
    }

    // 5. Notificacion BLE FTMS (0x2ACD + 0x2AD3 + 0x2ADA) y RSC (0x2A53) a 2 Hz
    if (now - lastBleNotifyTime >= BLE_NOTIFY_INTERVAL) {
        lastBleNotifyTime = now;
        ftmsServer.notifyTreadmillData(getActiveTelemetry());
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
    char extra[288];
    snprintf(extra, sizeof(extra),
             ",\"ble_connected\":%s,\"ble_clients\":%u,\"ftms_control\":%s,\"ftms_mode\":\"%s\",\"rsc_enabled\":%s,"
             "\"wifi_connected\":%s,\"wifi_rssi\":%ld,"
             "\"free_heap\":%u,\"debug_hex\":%s,\"fw\":\"%s\"}",
             ftmsServer.isClientConnected() ? "true" : "false",
             (unsigned int)ftmsServer.getConnectedCount(),
             ftmsServer.isControlEnabled() ? "true" : "false",
             ftms_packet::ftmsControlModeToString(ftmsServer.getControlMode()),
             ftmsServer.isRscEnabled() ? "true" : "false",
             wifiDebug.isConnected() ? "true" : "false",
             (long)wifiDebug.getRSSI(),
             (unsigned int)ESP.getFreeHeap(),
             csafe.isDebugHexEnabled() ? "true" : "false",
             FIRMWARE_VERSION);
    base += extra;
    return base;
}

// =============================================================================
// JSON de Informacion de Hardware para la Web UI (/api/hardware)
// =============================================================================
String buildWebHardwareJSON() {
    const TreadmillHardwareInfo_t& hw = csafe.getHardwareInfo();
    char buf[1280];
    snprintf(buf, sizeof(buf),
        "{\"treadmill\":{"
        "\"probed\":%s,"
        "\"has_version\":%s,"
        "\"manufacturer\":\"%s\","
        "\"mfg_hex\":\"0x%02X\","
        "\"device_type\":\"%s\","
        "\"cid_hex\":\"0x%02X\","
        "\"model_hex\":\"0x%02X\","
        "\"console_fw\":\"v%u.%02u\","
        "\"has_units\":%s,"
        "\"units_code\":%u,"
        "\"units_str\":\"%s (0x%02X)\","
        "\"has_serial\":%s,"
        "\"serial\":\"%s\","
        "\"has_odometer\":%s,"
        "\"odometer_km\":%.2f,"
        "\"odometer_raw\":%lu,"
        "\"odometer_unit\":\"0x%02X\","
        "\"has_program\":%s,"
        "\"program_id\":%u,"
        "\"program_level\":%u,"
        "\"capabilities\":{"
          "\"version\":%s,\"units\":%s,\"serial\":%s,\"odometer\":%s,"
          "\"program\":%s,\"speed\":%s,\"grade\":%s,\"time\":%s,"
          "\"distance\":%s,\"calories\":%s,\"heart_rate\":%s,\"mets\":%s,"
          "\"power\":%s,\"pace\":%s,\"cadence\":%s,\"vertical\":%s,\"error_code\":%s"
        "}"
        "},\"bridge\":{"
        "\"fw\":\"%s\","
        "\"chip\":\"%s\","
        "\"cpu_mhz\":%u,"
        "\"flash_mb\":%u,"
        "\"free_heap\":%u,"
        "\"uptime_sec\":%lu,"
        "\"wifi_mac\":\"%s\","
        "\"ble_name\":\"%s\","
        "\"ble_clients\":%u,"
        "\"ble_max_clients\":%u,"
        "\"ftms_control\":%s,"
        "\"ftms_mode\":\"%s\","
        "\"rsc_enabled\":%s,"
        "\"ble_services\":[\"FTMS 0x1826 (7/7)\",\"RSC 0x1814\",\"DevInfo 0x180A\"],"
        "\"user_weight_kg\":%u,\"user_age\":%u,\"user_gender\":\"%s\""
        "}}",
        hw.cap_probed ? "true" : "false",
        hw.has_version ? "true" : "false",
        csafe_mfg_to_string(hw.mfg_id),
        hw.mfg_id,
        csafe_cid_to_string(hw.cid),
        hw.cid,
        hw.model,
        (unsigned int)hw.version,
        (unsigned int)hw.release,
        hw.has_units ? "true" : "false",
        (unsigned int)hw.units_code,
        (hw.units_code == 0) ? "Metrico" : "Imperial",
        hw.units_code,
        hw.has_serial ? "true" : "false",
        hw.serial_str,
        hw.has_odometer ? "true" : "false",
        hw.odometer_km,
        (unsigned long)hw.odometer_raw,
        hw.odometer_unit,
        hw.has_program ? "true" : "false",
        (unsigned int)hw.program_id,
        (unsigned int)hw.program_level,
        hw.cap_version ? "true" : "false",
        hw.cap_units ? "true" : "false",
        hw.cap_serial ? "true" : "false",
        hw.cap_odometer ? "true" : "false",
        hw.cap_program ? "true" : "false",
        hw.cap_speed ? "true" : "false",
        hw.cap_grade ? "true" : "false",
        hw.cap_time ? "true" : "false",
        hw.cap_distance ? "true" : "false",
        hw.cap_calories ? "true" : "false",
        hw.cap_heart_rate ? "true" : "false",
        hw.cap_mets ? "true" : "false",
        hw.cap_power ? "true" : "false",
        hw.cap_pace ? "true" : "false",
        hw.cap_cadence ? "true" : "false",
        hw.cap_vertical ? "true" : "false",
        hw.cap_error_code ? "true" : "false",
        FIRMWARE_VERSION,
        ESP.getChipModel(),
        (unsigned int)ESP.getCpuFreqMHz(),
        (unsigned int)(ESP.getFlashChipSize() / (1024U * 1024U)),
        (unsigned int)ESP.getFreeHeap(),
        (unsigned long)(millis() / 1000UL),
        WiFi.macAddress().c_str(),
        BLE_DEVICE_NAME,
        (unsigned int)ftmsServer.getConnectedCount(),
        (unsigned int)CONFIG_BT_NIMBLE_MAX_CONNECTIONS,
        ftmsServer.isControlEnabled() ? "true" : "false",
        ftms_packet::ftmsControlModeToString(ftmsServer.getControlMode()),
        ftmsServer.isRscEnabled() ? "true" : "false",
        (unsigned int)csafe.getUserWeightKg(),
        (unsigned int)csafe.getUserAge(),
        (csafe.getUserGender() == 2) ? "F" : "M"
    );
    return String(buf);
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
    } else if (input.equalsIgnoreCase("hwinfo")) {
        csafe.queryHardwareInfo();
        printHardwareInfo();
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
    } else if (input.equalsIgnoreCase("probe")) {
        csafe.probeConsole();
    } else if (input.startsWith("raw ") || input.startsWith("RAW ")) {
        String hexStr = input.substring(4);
        hexStr.trim();
        uint8_t rawBytes[32];
        size_t count = 0;
        int pos = 0;
        while (pos < (int)hexStr.length() && count < sizeof(rawBytes)) {
            while (pos < (int)hexStr.length() && (hexStr[pos] == ' ' || hexStr[pos] == ',')) ++pos;
            if (pos >= (int)hexStr.length()) break;
            int start = pos;
            while (pos < (int)hexStr.length() && hexStr[pos] != ' ' && hexStr[pos] != ',') ++pos;
            String tok = hexStr.substring(start, pos);
            if (tok.startsWith("0x") || tok.startsWith("0X")) tok = tok.substring(2);
            char* endPtr = nullptr;
            unsigned long val = strtoul(tok.c_str(), &endPtr, 16);
            if (endPtr != tok.c_str() && *endPtr == '\0' && val <= 0xFF) {
                rawBytes[count++] = (uint8_t)val;
            }
        }
        if (count == 0) {
            DebugLog::println("[CLI] Uso: raw <hex...> (ej: raw 91  o  raw A5 A6)");
        } else {
            bool ok = csafe.sendCustomPayload(rawBytes, count, 350);
            DebugLog::printf("[CLI] RAW (%uB) -> %s", (unsigned int)count, ok ? "OK" : "TIMEOUT/ERR");
        }
    } else if (input.equalsIgnoreCase("json")) {
        DebugLog::println(buildWebTelemetryJSON());
    } else if (input.equalsIgnoreCase("reset")) {
        if (simulator.isEnabled()) simulator.reset(); else csafe.reset();
        DebugLog::println("[CLI] RESET ejecutado.");
    } else if (input.equalsIgnoreCase("idle")) {
        if (simulator.isEnabled()) simulator.stop(); else csafe.goIdle();
        DebugLog::println("[CLI] GO_IDLE enviado.");
    } else if (input.equalsIgnoreCase("ready") || input.equalsIgnoreCase("pause")) {
        if (simulator.isEnabled()) simulator.pause(); else csafe.goReady();
        DebugLog::println("[CLI] PAUSE / GO_READY enviado.");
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
            bool ok = simulator.isEnabled() ? simulator.setTargetSpeed(speed, true) : csafe.setTargetSpeed(speed);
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
    } else if (input.equalsIgnoreCase("ftms control") || input.equalsIgnoreCase("ftms status")) {
        DebugLog::printf("[CLI] Modo FTMS activo: %s (uso: ftms control off|incline|on)",
                         ftms_packet::ftmsControlModeToString(ftmsServer.getControlMode()));
    } else if (input.equalsIgnoreCase("ftms control on") || input.equalsIgnoreCase("ftms control full")) {
        saveFtmsControlMode(ftms_packet::FtmsControlMode::FULL);
        DebugLog::println("[CLI] FTMS Control COMPLETO (velocidad+inclinacion) guardado en NVS. Reiniciando ESP32...");
        delay(250);
        ESP.restart();
    } else if (input.equalsIgnoreCase("ftms control incline")) {
        saveFtmsControlMode(ftms_packet::FtmsControlMode::INCLINE_ONLY);
        DebugLog::println("[CLI] FTMS modo SOLO INCLINACION (0x2ACC=0x02, ideal Life Fitness CLST IN_USE) guardado en NVS. Reiniciando ESP32...");
        delay(250);
        ESP.restart();
    } else if (input.equalsIgnoreCase("ftms control off")) {
        saveFtmsControlMode(ftms_packet::FtmsControlMode::READ_ONLY);
        DebugLog::println("[CLI] FTMS modo TELEMETRIA SOLO-LECTURA guardado en NVS. Reiniciando ESP32...");
        delay(250);
        ESP.restart();
    } else if (input.equalsIgnoreCase("user") || input.equalsIgnoreCase("user status")) {
        DebugLog::printf("[CLI] Perfil usuario CSAFE: %u kg, %u anos, %s (uso: user set <kg> [edad] [M|F])",
                         (unsigned int)csafe.getUserWeightKg(),
                         (unsigned int)csafe.getUserAge(),
                         (csafe.getUserGender() == 2) ? "F" : "M");
    } else if (input.startsWith("user set ") || input.startsWith("USER SET ")) {
        String rest = input.substring(9);
        rest.trim();
        int sp1 = rest.indexOf(' ');
        int weight = (sp1 < 0) ? rest.toInt() : rest.substring(0, sp1).toInt();
        int age = (int)csafe.getUserAge();
        uint8_t gender = csafe.getUserGender();
        if (sp1 >= 0) {
            String tail = rest.substring(sp1 + 1);
            tail.trim();
            int sp2 = tail.indexOf(' ');
            String ageTok = (sp2 < 0) ? tail : tail.substring(0, sp2);
            if (ageTok.length() > 0) age = ageTok.toInt();
            if (sp2 >= 0) {
                String gTok = tail.substring(sp2 + 1);
                gTok.trim();
                if (gTok.equalsIgnoreCase("F") || gTok == "2") gender = 2;
                else if (gTok.equalsIgnoreCase("M") || gTok == "1") gender = 1;
            }
        }
        if (weight < 20 || weight > 250 || age < 10 || age > 99) {
            DebugLog::println("[CLI] Valores invalidos. Uso: user set <20-250 kg> [10-99 edad] [M|F]");
        } else {
            saveUserProfile((uint16_t)weight, (uint8_t)age, gender);
            csafe.setUserProfile((uint16_t)weight, (uint8_t)age, gender);
            DebugLog::printf("[CLI] Perfil usuario guardado en NVS: %d kg, %d anos, %s",
                             weight, age, (gender == 2) ? "F" : "M");
        }
    } else if (input.equalsIgnoreCase("reboot")) {
        DebugLog::println("[CLI] Reiniciando ESP32...");
        delay(250);
        ESP.restart();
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
    DebugLog::printf(" BLE Clientes   : %u/%u (FTMS: %s | RSC: %s | Control: %s)",
                     (unsigned int)ftmsServer.getConnectedCount(),
                     (unsigned int)CONFIG_BT_NIMBLE_MAX_CONNECTIONS,
                     ftms_packet::ftmsControlModeToString(ftmsServer.getControlMode()),
                     ftmsServer.isRscEnabled() ? "ON (0x1814)" : "OFF",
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
    DebugLog::println("  info / hwinfo            - Diagnostico de sistema y hardware CSAFE");
    DebugLog::println("  ping / status / poll     - Pruebas de enlace CSAFE");
    DebugLog::println("  probe / raw <hex...>     - Sondeo individual y tramas CSAFE crudas");
    DebugLog::println("  json                     - Telemetria completa en JSON");
    DebugLog::println("  reset / idle / ready / inuse / stop");
    DebugLog::println("  speed <kmh> / incline <%>- Control manual");
    DebugLog::println("  debug hex on|off         - Sniffer crudo TX/RX en hexadecimal");
    DebugLog::println("  sim on|off / sim hr <bpm>- Simulador interno para Zwift/Kinni");
    DebugLog::println("  ftms control off|incline|on - Modo FTMS (Solo-Lectura / Solo Inclinacion / Completo)");
    DebugLog::println("  user set <kg> [edad] [M|F] - Guarda perfil de usuario CSAFE (SETUSERINFO 0x2B)");
    DebugLog::println("  reboot                   - Reinicia el ESP32");
    DebugLog::println("  wifi set \"SSID\" \"PASS\"   - Guarda Wi-Fi en NVS y conecta");
    DebugLog::println("  wifi status|on|off|clear - Gestion de Wi-Fi Debug y OTA");
    DebugLog::println("------------------------------------------------------------");
}

ftms_packet::FtmsControlMode loadFtmsControlMode() {
    Preferences prefs;
    prefs.begin("ftms_cfg", true);
    uint8_t modeVal = 255;
    if (prefs.isKey("mode")) {
        modeVal = prefs.getUChar("mode", (uint8_t)ftms_packet::FtmsControlMode::INCLINE_ONLY);
    } else if (prefs.isKey("ctrl")) {
        bool legacyCtrl = prefs.getBool("ctrl", false);
        modeVal = legacyCtrl ? (uint8_t)ftms_packet::FtmsControlMode::FULL
                             : (uint8_t)ftms_packet::FtmsControlMode::READ_ONLY;
    } else {
        modeVal = (uint8_t)ftms_packet::FtmsControlMode::INCLINE_ONLY;
    }
    prefs.end();

    if (modeVal == (uint8_t)ftms_packet::FtmsControlMode::INCLINE_ONLY) {
        return ftms_packet::FtmsControlMode::INCLINE_ONLY;
    }
    if (modeVal == (uint8_t)ftms_packet::FtmsControlMode::FULL) {
        return ftms_packet::FtmsControlMode::FULL;
    }
    return ftms_packet::FtmsControlMode::READ_ONLY;
}

void saveFtmsControlMode(ftms_packet::FtmsControlMode mode) {
    Preferences prefs;
    prefs.begin("ftms_cfg", false);
    prefs.putUChar("mode", (uint8_t)mode);
    prefs.putBool("ctrl", mode != ftms_packet::FtmsControlMode::READ_ONLY);
    prefs.end();
}

void loadUserProfile(uint16_t& weight_kg, uint8_t& age, uint8_t& gender) {
    Preferences prefs;
    prefs.begin("user_cfg", true);
    weight_kg = prefs.getUShort("weight", 70);
    age       = prefs.getUChar("age", 35);
    gender    = prefs.getUChar("gender", 1);
    prefs.end();
    if (weight_kg < 20 || weight_kg > 250) weight_kg = 70;
    if (age < 10 || age > 99) age = 35;
    if (gender != 1 && gender != 2) gender = 1;
}

void saveUserProfile(uint16_t weight_kg, uint8_t age, uint8_t gender) {
    Preferences prefs;
    prefs.begin("user_cfg", false);
    prefs.putUShort("weight", weight_kg);
    prefs.putUChar("age", age);
    prefs.putUChar("gender", gender);
    prefs.end();
}

void printHardwareInfo() {
    const TreadmillHardwareInfo_t& hw = csafe.getHardwareInfo();
    DebugLog::println("------------------- HARDWARE CAMINADORA ---------------------");
    if (hw.has_version) {
        DebugLog::printf(" Marca / Tipo   : %s (0x%02X) / %s (0x%02X)",
                         csafe_mfg_to_string(hw.mfg_id), hw.mfg_id,
                         csafe_cid_to_string(hw.cid), hw.cid);
        DebugLog::printf(" Modelo / FW    : Model 0x%02X | Consola v%u.%02u",
                         hw.model, (unsigned int)hw.version, (unsigned int)hw.release);
    } else {
        DebugLog::println(" Marca / FW     : (Sin respuesta de GETVERSION 0x91)");
    }
    DebugLog::printf(" N. de Serie    : %s", hw.serial_str);
    if (hw.has_units) {
        DebugLog::printf(" Unidades       : %s (0x%02X)",
                         (hw.units_code == 0) ? "Metrico" : "Imperial", hw.units_code);
    }
    if (hw.has_odometer) {
        DebugLog::printf(" Odometro       : %.2f km (raw=%lu unit=0x%02X)",
                         hw.odometer_km, (unsigned long)hw.odometer_raw, hw.odometer_unit);
    }
    if (hw.has_program) {
        DebugLog::printf(" Programa       : ID=%u Nivel=%u",
                         (unsigned int)hw.program_id, (unsigned int)hw.program_level);
    }
    DebugLog::printf(" ESP32 / BLE    : %s @ %u MHz | FTMS 0x1826 + RSC 0x1814",
                     ESP.getChipModel(), (unsigned int)ESP.getCpuFreqMHz());
    DebugLog::println("-------------------------------------------------------------");
}
