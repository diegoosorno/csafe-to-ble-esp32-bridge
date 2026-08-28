/**
 * ============================================================================
 * Proyecto: Pasarela CSAFE a BLE FTMS para Caminadora Life Fitness CLST-DMHXX-01
 * Archivo:  csafe_esp32_treadmill.ino (Version 2.2.0)
 * Hardware: ESP32 WROOM-32 + MAX3232 (RS-232 a TTL 3.3V)
 * ============================================================================
 *
 * NOTA IMPORTANTE (Caminadoras Life Fitness Comerciales):
 *   La caminadora requiere que el usuario presione "Start" fisicamente en la
 *   consola antes de que BLE/CSAFE pueda controlar velocidad o inclinacion.
 *   Una vez que el tapiz esta en movimiento, los comandos de Kinni/Zwift
 *   funcionaran correctamente.
 *
 * CHANGELOG v2.2.0:
 *   - CORREGIDO: std::string -> String en ControlPointCallbacks::onWrite
 *   - CORREGIDO: BLE NOTIFY bloqueado cuando CSAFE no responde (return en loop)
 *   - Las notificaciones BLE se envian SIEMPRE (con datos reales o ceros)
 *   - Timeout de CSAFE aumentado a 5 segundos para mayor tolerancia
 *
 * Conexion fisica:
 *   ESP32 3V3       <--> MAX3232 VCC
 *   ESP32 GND       <--> MAX3232 GND <--> RJ45 Pin 7 (Signal Ground)
 *   ESP32 GPIO16    <--> MAX3232 TXD (R1OUT TTL)
 *   ESP32 GPIO17    <--> MAX3232 RXD (T1IN TTL)
 *   MAX3232 RS232TX <--> RJ45 Pin 3 (Treadmill In)
 *   MAX3232 RS232RX <--> RJ45 Pin 4 (Treadmill Out)
 *   RJ45 Pin 5 (10V)<--> NO CONECTAR (Alimentar ESP32 por USB)
 */

#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

// =============================================================================
// UUIDs BLE FTMS y Device Information
// =============================================================================
#define BLE_UUID_FTMS_SERVICE           "00001826-0000-1000-8000-00805F9B34FB"
#define BLE_UUID_FTMS_FEATURE           "00002ACC-0000-1000-8000-00805F9B34FB"
#define BLE_UUID_FTMS_TREADMILL_DATA    "00002ACD-0000-1000-8000-00805F9B34FB"
#define BLE_UUID_FTMS_SPEED_RANGE       "00002AD4-0000-1000-8000-00805F9B34FB"
#define BLE_UUID_FTMS_INCLINE_RANGE     "00002AD5-0000-1000-8000-00805F9B34FB"
#define BLE_UUID_FTMS_CONTROL_POINT     "00002AD9-0000-1000-8000-00805F9B34FB"
#define BLE_UUID_FTMS_STATUS            "00002ADA-0000-1000-8000-00805F9B34FB"
#define BLE_UUID_DEVINFO_SERVICE        "0000180A-0000-1000-8000-00805F9B34FB"
#define BLE_UUID_DEVINFO_MANUFACTURER   "00002A29-0000-1000-8000-00805F9B34FB"
#define BLE_UUID_DEVINFO_MODEL          "00002A24-0000-1000-8000-00805F9B34FB"
#define BLE_UUID_DEVINFO_FIRMWARE       "00002A26-0000-1000-8000-00805F9B34FB"

// Opcodes Control Point (0x2AD9)
#define FTMS_CP_OP_REQUEST_CONTROL      0x00
#define FTMS_CP_OP_RESET                0x01
#define FTMS_CP_OP_SET_TARGET_SPEED     0x02
#define FTMS_CP_OP_SET_TARGET_INCLINE   0x03
#define FTMS_CP_OP_START_OR_RESUME      0x07
#define FTMS_CP_OP_STOP_OR_PAUSE        0x08
#define FTMS_CP_OP_RESPONSE_CODE        0x80

#define FTMS_CP_RES_SUCCESS             0x01
#define FTMS_CP_RES_NOT_SUPPORTED       0x02
#define FTMS_CP_RES_INVALID_PARAMETER   0x03
#define FTMS_CP_RES_OPERATION_FAILED    0x04

// FTMS Status opcodes (0x2ADA)
#define FTMS_STATUS_RESET               0x01
#define FTMS_STATUS_STOPPED_BY_USER     0x02
#define FTMS_STATUS_SPEED_CHANGED       0x03
#define FTMS_STATUS_INCLINE_CHANGED     0x04

// =============================================================================
// Protocolo CSAFE
// =============================================================================
#define CSAFE_EXT_FRAME_START_FLAG      0xF0
#define CSAFE_FRAME_START_FLAG          0xF1
#define CSAFE_FRAME_END_FLAG            0xF2
#define CSAFE_BYTE_STUFFING_FLAG        0xF3

#define CSAFE_GETSTATUS_CMD             0x80
#define CSAFE_RESET_CMD                 0x81
#define CSAFE_GOIDLE_CMD                0x82
#define CSAFE_GOINUSE_CMD               0x85
#define CSAFE_GOPAUSE_CMD               0x87
#define CSAFE_START_CMD                 0x88
#define CSAFE_STOP_CMD                  0x8A

#define CSAFE_GETTTIME_CMD              0xA0
#define CSAFE_GETHORIZONTAL_CMD         0xA1
#define CSAFE_GETCALORIES_CMD           0xA3
#define CSAFE_GETSPEED_CMD              0xA5
#define CSAFE_GETCADENCE_CMD            0xA7
#define CSAFE_GETGRADE_CMD              0xA8
#define CSAFE_GETHRCUR_CMD              0xB0
#define CSAFE_GETPOWER_CMD              0xB4

#define CSAFE_SETSPEED_CMD              0x25
#define CSAFE_SETGRADE_CMD              0x28

enum CSAFE_State {
    STATE_ERROR   = 0x00,
    STATE_READY   = 0x01,
    STATE_IDLE    = 0x02,
    STATE_HAVE_ID = 0x03,
    STATE_IN_USE  = 0x05,
    STATE_PAUSE   = 0x06,
    STATE_FINISH  = 0x07,
    STATE_MANUAL  = 0x08,
    STATE_OFFLINE = 0x09
};

#define PIN_RX2 16
#define PIN_TX2 17

// =============================================================================
// Telemetria global
// =============================================================================
struct TreadmillData {
    float    speed_kmh;
    float    incline_percent;
    float    distance_km;
    uint32_t distance_meters;
    uint8_t  hours, minutes, seconds;
    uint32_t total_seconds;
    uint16_t calories;
    uint8_t  heart_rate;
    uint16_t cadence;
    uint16_t power_watts;
    uint8_t  state;
    bool     csafe_connected;
    uint32_t last_rx_ms;
} g_treadmill;

uint8_t tx_frame_buf[128];
uint8_t rx_frame_buf[128];
uint8_t rx_payload_buf[64];

BLEServer*         pServer            = nullptr;
BLECharacteristic* pTreadmillDataChar = nullptr;
BLECharacteristic* pControlPointChar  = nullptr;
BLECharacteristic* pStatusChar        = nullptr;
BLECharacteristic* pSpeedRangeChar    = nullptr;
BLECharacteristic* pInclineRangeChar  = nullptr;
bool bleClientConnected = false;

unsigned long lastPollMs      = 0;
unsigned long lastBleNotifyMs = 0;
unsigned long lastLogMs       = 0;
unsigned long lastHandshakeMs = 0;

bool sendCsafePayload(const uint8_t* payload, size_t len);
bool setCsafeSpeed(float speed_kmh);
bool setCsafeIncline(float incline_pct);

// =============================================================================
// Helper: notificacion de estado (0x2ADA)
// =============================================================================
void sendStatusNotif(uint8_t code, uint8_t p1 = 0, uint8_t p2 = 0, bool hasP = false) {
    if (!pStatusChar || !bleClientConnected) return;
    if (hasP) {
        uint8_t b[3] = { code, p1, p2 };
        pStatusChar->setValue(b, 3);
    } else {
        pStatusChar->setValue(&code, 1);
    }
    pStatusChar->notify();
}

// =============================================================================
// BLE Server callbacks
// =============================================================================
class MyServerCallbacks : public BLEServerCallbacks {
    void onConnect(BLEServer* s) override {
        bleClientConnected = true;
        Serial.println("\n[BLE] >>> Cliente conectado (Kinni/Zwift)");
    }
    void onDisconnect(BLEServer* s) override {
        bleClientConnected = false;
        Serial.println("\n[BLE] <<< Cliente desconectado. Reinicinado publicidad...");
        s->getAdvertising()->start();
    }
};

// =============================================================================
// Control Point callbacks
// CORRECCION CRITICA: usar String (Arduino), NO std::string
// getValue() en ESP32 Core 3.x devuelve Arduino::String, no std::string
// =============================================================================
class ControlPointCallbacks : public BLECharacteristicCallbacks {
    void onWrite(BLECharacteristic* pChar) override {
        String val = pChar->getValue();          // <-- String, nunca std::string
        if (val.length() == 0) return;

        uint8_t op = (uint8_t)val[0];
        Serial.printf("[CP] op=0x%02X len=%d\n", op, (int)val.length());

        // Lambda para enviar respuesta de Control Point
        auto respond = [&](uint8_t result) {
            uint8_t r[3] = { FTMS_CP_OP_RESPONSE_CODE, op, result };
            pChar->setValue(r, 3);
            pChar->indicate();
        };

        switch (op) {

            case FTMS_CP_OP_REQUEST_CONTROL:
                respond(FTMS_CP_RES_SUCCESS);
                Serial.println("[CP] Request Control: OK");
                break;

            case FTMS_CP_OP_RESET: {
                uint8_t c = CSAFE_RESET_CMD;
                sendCsafePayload(&c, 1);
                respond(FTMS_CP_RES_SUCCESS);
                break;
            }

            case FTMS_CP_OP_SET_TARGET_SPEED: {
                if (val.length() < 3) { respond(FTMS_CP_RES_INVALID_PARAMETER); break; }
                uint16_t raw = (uint8_t)val[1] | ((uint8_t)val[2] << 8);
                float spd = raw / 100.0f;
                Serial.printf("[CP] SetSpeed: %.2f km/h\n", spd);
                if (g_treadmill.state != STATE_IN_USE && spd > 0.05f) {
                    uint8_t c = CSAFE_GOINUSE_CMD; sendCsafePayload(&c, 1); delay(50);
                }
                bool ok = setCsafeSpeed(spd);
                respond(ok ? FTMS_CP_RES_SUCCESS : FTMS_CP_RES_OPERATION_FAILED);
                sendStatusNotif(FTMS_STATUS_SPEED_CHANGED, (uint8_t)val[1], (uint8_t)val[2], true);
                break;
            }

            case FTMS_CP_OP_SET_TARGET_INCLINE: {
                if (val.length() < 3) { respond(FTMS_CP_RES_INVALID_PARAMETER); break; }
                int16_t raw = (int16_t)((uint8_t)val[1] | ((uint8_t)val[2] << 8));
                float inc = raw / 10.0f;
                Serial.printf("[CP] SetIncline: %.1f%%\n", inc);
                bool ok = setCsafeIncline(inc);
                respond(ok ? FTMS_CP_RES_SUCCESS : FTMS_CP_RES_OPERATION_FAILED);
                sendStatusNotif(FTMS_STATUS_INCLINE_CHANGED, (uint8_t)val[1], (uint8_t)val[2], true);
                break;
            }

            case FTMS_CP_OP_START_OR_RESUME: {
                Serial.println("[CP] Start/Resume -> GOINUSE + START");
                uint8_t c1 = CSAFE_GOINUSE_CMD; sendCsafePayload(&c1, 1); delay(50);
                uint8_t c2 = CSAFE_START_CMD;   sendCsafePayload(&c2, 1);
                // Siempre SUCCESS; el usuario debe presionar Start en la consola
                respond(FTMS_CP_RES_SUCCESS);
                break;
            }

            case FTMS_CP_OP_STOP_OR_PAUSE: {
                uint8_t flag = (val.length() >= 2) ? (uint8_t)val[1] : 0x01;
                if (flag == 0x02) {
                    Serial.println("[CP] Pause");
                    uint8_t c = CSAFE_GOPAUSE_CMD; sendCsafePayload(&c, 1);
                } else {
                    Serial.println("[CP] Stop");
                    setCsafeSpeed(0.0f); delay(30);
                    uint8_t c1 = CSAFE_STOP_CMD;  sendCsafePayload(&c1, 1); delay(30);
                    uint8_t c2 = CSAFE_GOIDLE_CMD; sendCsafePayload(&c2, 1);
                    g_treadmill.speed_kmh = 0.0f;
                }
                respond(FTMS_CP_RES_SUCCESS);
                sendStatusNotif(FTMS_STATUS_STOPPED_BY_USER);
                break;
            }

            default:
                respond(FTMS_CP_RES_NOT_SUPPORTED);
                break;
        }
    }
};

// =============================================================================
// CSAFE framing
// =============================================================================
uint8_t calcXor(const uint8_t* buf, size_t len) {
    uint8_t x = 0;
    for (size_t i = 0; i < len; i++) x ^= buf[i];
    return x;
}

size_t buildFrame(const uint8_t* payload, size_t len, uint8_t* out, size_t maxOut) {
    if (!payload || !out || len == 0 || maxOut < 4) return 0;
    size_t i = 0;
    out[i++] = CSAFE_FRAME_START_FLAG;
    uint8_t chk = 0;
    for (size_t j = 0; j < len && i < maxOut - 3; j++) {
        uint8_t b = payload[j]; chk ^= b;
        if (b >= 0xF0 && b <= 0xF3) { out[i++] = CSAFE_BYTE_STUFFING_FLAG; out[i++] = b - 0xF0; }
        else                         { out[i++] = b; }
    }
    if (chk >= 0xF0 && chk <= 0xF3) { out[i++] = CSAFE_BYTE_STUFFING_FLAG; out[i++] = chk - 0xF0; }
    else                              { out[i++] = chk; }
    out[i++] = CSAFE_FRAME_END_FLAG;
    return i;
}

bool parseFrame(const uint8_t* in, size_t in_len, uint8_t* out, size_t* out_len) {
    if (!in || !out || !out_len || in_len < 3) return false;
    size_t s = 0; bool fs = false;
    for (size_t i = 0; i < in_len; i++) {
        if (in[i] == CSAFE_FRAME_START_FLAG || in[i] == CSAFE_EXT_FRAME_START_FLAG)
            { s = i; fs = true; break; }
    }
    if (!fs) return false;
    size_t e = 0; bool fe = false;
    for (size_t i = s + 1; i < in_len; i++) {
        if (in[i] == CSAFE_FRAME_END_FLAG) { e = i; fe = true; break; }
    }
    if (!fe || e <= s + 1) return false;
    size_t pi = 0;
    for (size_t i = s + 1; i < e; i++) {
        uint8_t b = in[i];
        if (b == CSAFE_BYTE_STUFFING_FLAG) {
            if (i + 1 >= e) return false;
            out[pi++] = 0xF0 + in[++i];
        } else { out[pi++] = b; }
    }
    if (pi < 2) return false;
    size_t dlen = pi - 1;
    if (out[dlen] != calcXor(out, dlen)) return false;
    *out_len = dlen;
    return true;
}

bool sendCsafePayload(const uint8_t* payload, size_t len) {
    while (Serial2.available()) Serial2.read();
    size_t fl = buildFrame(payload, len, tx_frame_buf, sizeof(tx_frame_buf));
    if (fl == 0) return false;
    Serial2.write(tx_frame_buf, fl);
    Serial2.flush();

    unsigned long t0 = millis();
    size_t ri = 0; bool rx = false;

    while (millis() - t0 < 400) {
        while (Serial2.available()) {
            uint8_t b = Serial2.read();
            if (!rx) {
                if (b == CSAFE_FRAME_START_FLAG || b == CSAFE_EXT_FRAME_START_FLAG)
                    { rx = true; ri = 0; rx_frame_buf[ri++] = b; }
            } else {
                if (ri < sizeof(rx_frame_buf)) rx_frame_buf[ri++] = b;
                if (b == CSAFE_FRAME_END_FLAG) {
                    size_t plen = 0;
                    if (parseFrame(rx_frame_buf, ri, rx_payload_buf, &plen)) {
                        g_treadmill.state           = rx_payload_buf[0] & 0x0F;
                        g_treadmill.csafe_connected = true;
                        g_treadmill.last_rx_ms      = millis();

                        size_t idx = 1;
                        while (idx < plen) {
                            uint8_t cmd  = rx_payload_buf[idx++]; if (idx >= plen) break;
                            uint8_t dlen = rx_payload_buf[idx++]; if (idx + dlen > plen) break;

                            if (cmd == CSAFE_GETSPEED_CMD && dlen >= 2) {
                                uint16_t raw = rx_payload_buf[idx] | (rx_payload_buf[idx+1] << 8);
                                uint8_t  u   = (dlen >= 3) ? rx_payload_buf[idx+2] : 0x01;
                                float spd = raw / 100.0f;
                                if (g_treadmill.state != STATE_IN_USE && g_treadmill.state != STATE_MANUAL)
                                    spd = 0.0f;
                                g_treadmill.speed_kmh = (u == 0x00) ? spd * 1.60934f : spd;

                            } else if (cmd == CSAFE_GETGRADE_CMD && dlen >= 2) {
                                int16_t raw = (int16_t)(rx_payload_buf[idx] | (rx_payload_buf[idx+1] << 8));
                                g_treadmill.incline_percent = (raw > 100) ? raw / 100.0f : raw / 10.0f;

                            } else if (cmd == CSAFE_GETTTIME_CMD && dlen >= 3) {
                                g_treadmill.hours   = rx_payload_buf[idx];
                                g_treadmill.minutes = rx_payload_buf[idx+1];
                                g_treadmill.seconds = rx_payload_buf[idx+2];
                                g_treadmill.total_seconds = (uint32_t)g_treadmill.hours * 3600
                                                          + (uint32_t)g_treadmill.minutes * 60
                                                          + g_treadmill.seconds;

                            } else if (cmd == CSAFE_GETHORIZONTAL_CMD && dlen >= 2) {
                                uint16_t raw = rx_payload_buf[idx] | (rx_payload_buf[idx+1] << 8);
                                uint8_t  u   = (dlen >= 3) ? rx_payload_buf[idx+2] : 0x01;
                                if (u == 0x01) {
                                    g_treadmill.distance_km     = raw / 100.0f;
                                    g_treadmill.distance_meters = (uint32_t)(g_treadmill.distance_km * 1000);
                                } else {
                                    g_treadmill.distance_meters = raw;
                                    g_treadmill.distance_km     = raw / 1000.0f;
                                }

                            } else if (cmd == CSAFE_GETCALORIES_CMD && dlen >= 2) {
                                g_treadmill.calories = rx_payload_buf[idx] | (rx_payload_buf[idx+1] << 8);
                            } else if (cmd == CSAFE_GETHRCUR_CMD && dlen >= 1) {
                                g_treadmill.heart_rate = rx_payload_buf[idx];
                            } else if (cmd == CSAFE_GETCADENCE_CMD && dlen >= 2) {
                                g_treadmill.cadence = rx_payload_buf[idx] | (rx_payload_buf[idx+1] << 8);
                            } else if (cmd == CSAFE_GETPOWER_CMD && dlen >= 2) {
                                g_treadmill.power_watts = rx_payload_buf[idx] | (rx_payload_buf[idx+1] << 8);
                            }
                            idx += dlen;
                        }
                        return true;
                    }
                    rx = false; ri = 0;
                }
            }
        }
        delay(1);
    }
    return false;
}

bool setCsafeSpeed(float spd) {
    uint16_t raw = (uint16_t)(spd * 100.0f);
    uint8_t p[] = { CSAFE_SETSPEED_CMD, 0x03, (uint8_t)(raw & 0xFF), (uint8_t)(raw >> 8), 0x01 };
    return sendCsafePayload(p, sizeof(p));
}

bool setCsafeIncline(float inc) {
    int16_t raw = (int16_t)(inc * 100.0f);
    uint8_t p[] = { CSAFE_SETGRADE_CMD, 0x03, (uint8_t)(raw & 0xFF), (uint8_t)(raw >> 8), 0x01 };
    return sendCsafePayload(p, sizeof(p));
}

// =============================================================================
// Notificacion BLE Treadmill Data (0x2ACD) — exactamente 19 bytes
// Flags 0x058C: Speed + Distance + Inclination+Ramp + Energy(3) + HR + Time
// =============================================================================
void notifyFtmsTreadmillData() {
    if (!bleClientConnected || !pTreadmillDataChar) return;

    uint8_t b[20]; size_t i = 0;

    b[i++] = 0x8C; b[i++] = 0x05;  // flags = 0x058C

    // Speed (uint16 LE, 0.01 km/h) — 0 si no esta en uso
    float spd = (g_treadmill.state == STATE_IN_USE || g_treadmill.state == STATE_MANUAL)
                ? g_treadmill.speed_kmh : 0.0f;
    uint16_t sr = (uint16_t)(spd * 100.0f);
    b[i++] = sr & 0xFF; b[i++] = (sr >> 8) & 0xFF;

    // Total Distance (uint24 LE, metros)
    uint32_t dm = g_treadmill.distance_meters;
    b[i++] = dm & 0xFF; b[i++] = (dm >> 8) & 0xFF; b[i++] = (dm >> 16) & 0xFF;

    // Inclination (sint16 LE, 0.1%) + Ramp (sint16 LE) = 0
    int16_t inc = (int16_t)(g_treadmill.incline_percent * 10.0f);
    b[i++] = inc & 0xFF; b[i++] = (inc >> 8) & 0xFF;
    b[i++] = 0x00; b[i++] = 0x00;  // ramp = 0

    // Expended Energy: Total(uint16) + PerHour(uint16) + PerMin(uint8)
    uint16_t cal = g_treadmill.calories;
    float hrs = (g_treadmill.total_seconds > 0) ? g_treadmill.total_seconds / 3600.0f : 0.0f;
    uint16_t calh = (hrs > 0.05f) ? (uint16_t)(cal / hrs) : 0;
    b[i++] = cal & 0xFF;  b[i++] = (cal >> 8) & 0xFF;
    b[i++] = calh & 0xFF; b[i++] = (calh >> 8) & 0xFF;
    b[i++] = (uint8_t)(calh / 60);

    // Heart Rate (uint8, BPM)
    b[i++] = g_treadmill.heart_rate;

    // Elapsed Time (uint16 LE, segundos)
    uint16_t et = (uint16_t)g_treadmill.total_seconds;
    b[i++] = et & 0xFF; b[i++] = (et >> 8) & 0xFF;

    // Total: 19 bytes
    pTreadmillDataChar->setValue(b, i);
    pTreadmillDataChar->notify();
}

// =============================================================================
// Setup
// =============================================================================
void setup() {
    Serial.begin(115200);
    delay(600);
    Serial.println("\n=====================================================");
    Serial.println("  CSAFE-BLE FTMS Bridge  Life Fitness CLST v2.2.0");
    Serial.println("=====================================================");

    Serial2.begin(9600, SERIAL_8N1, PIN_RX2, PIN_TX2);

    BLEDevice::init("LifeFitness-CLST");
    pServer = BLEDevice::createServer();
    pServer->setCallbacks(new MyServerCallbacks());

    // Servicio FTMS 0x1826
    BLEService* pFtms = pServer->createService(BLE_UUID_FTMS_SERVICE);

    // Feature 0x2ACC
    BLECharacteristic* pFeat = pFtms->createCharacteristic(BLE_UUID_FTMS_FEATURE, BLECharacteristic::PROPERTY_READ);
    uint8_t feat[8] = { 0x0E, 0x56, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00 };
    pFeat->setValue(feat, 8);

    // Speed Range 0x2AD4
    pSpeedRangeChar = pFtms->createCharacteristic(BLE_UUID_FTMS_SPEED_RANGE, BLECharacteristic::PROPERTY_READ);
    uint8_t spdR[6] = { 0x50, 0x00, 0xD0, 0x07, 0x0A, 0x00 };
    pSpeedRangeChar->setValue(spdR, 6);

    // Incline Range 0x2AD5
    pInclineRangeChar = pFtms->createCharacteristic(BLE_UUID_FTMS_INCLINE_RANGE, BLECharacteristic::PROPERTY_READ);
    uint8_t incR[6] = { 0x00, 0x00, 0x96, 0x00, 0x05, 0x00 };
    pInclineRangeChar->setValue(incR, 6);

    // Treadmill Data 0x2ACD
    pTreadmillDataChar = pFtms->createCharacteristic(BLE_UUID_FTMS_TREADMILL_DATA, BLECharacteristic::PROPERTY_NOTIFY);
    pTreadmillDataChar->addDescriptor(new BLE2902());

    // Control Point 0x2AD9
    pControlPointChar = pFtms->createCharacteristic(BLE_UUID_FTMS_CONTROL_POINT,
        BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_INDICATE);
    pControlPointChar->addDescriptor(new BLE2902());
    pControlPointChar->setCallbacks(new ControlPointCallbacks());

    // Status 0x2ADA
    pStatusChar = pFtms->createCharacteristic(BLE_UUID_FTMS_STATUS, BLECharacteristic::PROPERTY_NOTIFY);
    pStatusChar->addDescriptor(new BLE2902());

    pFtms->start();

    // Device Info 0x180A
    BLEService* pDev = pServer->createService(BLE_UUID_DEVINFO_SERVICE);
    BLECharacteristic* pMfr = pDev->createCharacteristic(BLE_UUID_DEVINFO_MANUFACTURER, BLECharacteristic::PROPERTY_READ);
    pMfr->setValue("Life Fitness / ESP32 Bridge");
    BLECharacteristic* pMdl = pDev->createCharacteristic(BLE_UUID_DEVINFO_MODEL, BLECharacteristic::PROPERTY_READ);
    pMdl->setValue("CLST-DMHXX-01");
    BLECharacteristic* pFw = pDev->createCharacteristic(BLE_UUID_DEVINFO_FIRMWARE, BLECharacteristic::PROPERTY_READ);
    pFw->setValue("2.2.0-CSAFE-FTMS");
    pDev->start();

    // Advertising
    BLEAdvertising* pAdv = BLEDevice::getAdvertising();
    pAdv->addServiceUUID(BLE_UUID_FTMS_SERVICE);
    pAdv->setScanResponse(true);
    BLEDevice::startAdvertising();

    memset(&g_treadmill, 0, sizeof(g_treadmill));
    g_treadmill.state = STATE_OFFLINE;
    Serial.println("[INIT] BLE FTMS v2.2.0 activo. Esperando cliente...");
    Serial.println("[NOTA] Si la caminadora no responde CSAFE, las notif. BLE");
    Serial.println("       se enviaran igual con valores en 0 (normal).");
}

// =============================================================================
// Loop — CORRECCION CRITICA: notificaciones BLE se envian SIEMPRE
// Ya NO hay 'return' que bloquee el notify cuando CSAFE no responde
// =============================================================================
void loop() {
    unsigned long now = millis();

    // 1. Detectar timeout CSAFE (5 segundos sin respuesta)
    if (g_treadmill.csafe_connected && (now - g_treadmill.last_rx_ms > 5000)) {
        g_treadmill.csafe_connected = false;
        g_treadmill.state           = STATE_OFFLINE;
        g_treadmill.speed_kmh       = 0.0f;
        Serial.println("[CSAFE] Timeout de conexion.");
    }

    // 2. Handshake CSAFE cada 1.5 s si no hay conexion
    //    NOTA: ya NO se hace 'return' aqui, el loop sigue ejecutandose
    if (!g_treadmill.csafe_connected && (now - lastHandshakeMs > 1500)) {
        lastHandshakeMs = now;
        uint8_t ping = CSAFE_GETSTATUS_CMD;
        if (sendCsafePayload(&ping, 1)) {
            Serial.printf("[CSAFE] Conectado. Estado=0x%02X\n", g_treadmill.state);
        }
        // Sin 'return' — el loop continua hacia los pasos 3 y 4
    }

    // 3. Sondeo de metricas CSAFE cada 500 ms (solo si hay conexion)
    if (g_treadmill.csafe_connected && (now - lastPollMs >= 500)) {
        lastPollMs = now;
        uint8_t batch[] = {
            CSAFE_GETSTATUS_CMD, CSAFE_GETSPEED_CMD, CSAFE_GETGRADE_CMD,
            CSAFE_GETTTIME_CMD,  CSAFE_GETHORIZONTAL_CMD, CSAFE_GETCALORIES_CMD,
            CSAFE_GETHRCUR_CMD,  CSAFE_GETCADENCE_CMD,    CSAFE_GETPOWER_CMD
        };
        sendCsafePayload(batch, sizeof(batch));
    }

    // 4. NOTIFICACION BLE FTMS cada 500 ms — SIEMPRE, independiente de CSAFE
    //    Esto es lo que Kinni FTMS Checker espera para contar paquetes en reposo
    if (now - lastBleNotifyMs >= 500) {
        lastBleNotifyMs = now;
        notifyFtmsTreadmillData();
    }

    // 5. Log serial cada 1000 ms
    if (now - lastLogMs >= 1000) {
        lastLogMs = now;
        Serial.printf(
            "[LOG] BLE:%s CSAFE:%s St:0x%02X Vel:%.2f Inc:%.1f%% Dist:%.2fkm"
            " T:%02d:%02d:%02d Cal:%d FC:%d\n",
            bleClientConnected        ? "ON" : "off",
            g_treadmill.csafe_connected ? "ON" : "off",
            g_treadmill.state,
            g_treadmill.speed_kmh,
            g_treadmill.incline_percent,
            g_treadmill.distance_km,
            g_treadmill.hours, g_treadmill.minutes, g_treadmill.seconds,
            g_treadmill.calories, g_treadmill.heart_rate
        );
    }
}
