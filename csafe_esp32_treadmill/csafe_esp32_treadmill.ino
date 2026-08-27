/**
 * ============================================================================
 * Proyecto: Pasarela CSAFE a BLE FTMS para Caminadora Life Fitness CLST-DMHXX-01
 * Archivo:  csafe_esp32_treadmill.ino (Versión Completa para Arduino IDE)
 * Hardware: ESP32 WROOM-32 + MAX3232 (RS-232 a TTL 3.3V)
 * ============================================================================
 * 
 * Permite conectar la caminadora Life Fitness a aplicaciones como:
 *   - Zwift
 *   - Kinomap
 *   - Rouvy / FulGaz / Peloton
 *   - Garmin / Wahoo Fitness
 * 
 * Conexión física:
 *   ESP32 3V3       <--> MAX3232 VCC
 *   ESP32 GND       <--> MAX3232 GND <--> RJ45 Pin 7 (Signal Ground)
 *   ESP32 GPIO16    <--> MAX3232 TXD (R1OUT TTL)
 *   ESP32 GPIO17    <--> MAX3232 RXD (T1IN TTL)
 *   MAX3232 RS232TX <--> RJ45 Pin 3 (Treadmill In)
 *   MAX3232 RS232RX <--> RJ45 Pin 4 (Treadmill Out)
 *   RJ45 Pin 5 (10V)<--> ¡NO CONECTAR! (Alimentar ESP32 por USB)
 */

#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

// =============================================================================
// UUIDs Estándar BLE FTMS y Device Information
// =============================================================================
#define BLE_UUID_FTMS_SERVICE           "00001826-0000-1000-8000-00805F9B34FB"
#define BLE_UUID_FTMS_FEATURE           "00002ACC-0000-1000-8000-00805F9B34FB"
#define BLE_UUID_FTMS_TREADMILL_DATA    "00002ACD-0000-1000-8000-00805F9B34FB"
#define BLE_UUID_FTMS_CONTROL_POINT     "00002AD9-0000-1000-8000-00805F9B34FB"
#define BLE_UUID_FTMS_STATUS            "00002ADA-0000-1000-8000-00805F9B34FB"

#define BLE_UUID_DEVINFO_SERVICE        "0000180A-0000-1000-8000-00805F9B34FB"
#define BLE_UUID_DEVINFO_MANUFACTURER   "00002A29-0000-1000-8000-00805F9B34FB"
#define BLE_UUID_DEVINFO_MODEL          "00002A24-0000-1000-8000-00805F9B34FB"
#define BLE_UUID_DEVINFO_FIRMWARE       "00002A26-0000-1000-8000-00805F9B34FB"

// Opcodes Control Point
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

// =============================================================================
// Constantes y Comandos del Protocolo CSAFE
// =============================================================================
#define CSAFE_EXT_FRAME_START_FLAG      0xF0
#define CSAFE_FRAME_START_FLAG          0xF1
#define CSAFE_FRAME_END_FLAG            0xF2
#define CSAFE_BYTE_STUFFING_FLAG        0xF3

#define CSAFE_GETSTATUS_CMD             0x80
#define CSAFE_RESET_CMD                 0x81
#define CSAFE_GOIDLE_CMD                0x82
#define CSAFE_GOINUSE_CMD               0x85
#define CSAFE_GETTTIME_CMD              0xA0
#define CSAFE_GETHORIZONTAL_CMD         0xA1
#define CSAFE_GETCALORIES_CMD           0xA3
#define CSAFE_GETSPEED_CMD              0xA5
#define CSAFE_GETCADENCE_CMD            0xA7
#define CSAFE_GETGRADE_CMD              0xA8
#define CSAFE_GETHRCUR_CMD              0xB0
#define CSAFE_GETPOWER_CMD              0xB4

#define CSAFE_SETGRADE_CMD              0x23
#define CSAFE_SETSPEED_CMD              0x24

// Pines UART2
#define PIN_RX2 16
#define PIN_TX2 17

// =============================================================================
// Estructura de Telemetría Global
// =============================================================================
struct TreadmillData {
    float speed_kmh;
    float incline_percent;
    float distance_km;
    uint32_t distance_meters;
    uint8_t hours, minutes, seconds;
    uint32_t total_seconds;
    uint16_t calories;
    uint8_t heart_rate;
    uint16_t cadence;
    uint16_t power_watts;
    uint8_t state;
    bool connected;
    uint32_t last_rx_ms;
} g_treadmill;

// Buffers de tramas
uint8_t tx_frame_buf[128];
uint8_t rx_frame_buf[128];
uint8_t rx_payload_buf[64];

// Punteros BLE
BLEServer* pServer = nullptr;
BLECharacteristic* pTreadmillDataChar = nullptr;
BLECharacteristic* pControlPointChar = nullptr;
BLECharacteristic* pStatusChar = nullptr;
bool bleClientConnected = false;

unsigned long lastPollMs = 0;
unsigned long lastBleNotifyMs = 0;
unsigned long lastLogMs = 0;
unsigned long lastHandshakeMs = 0;

// Prototipos
bool sendCsafePayload(const uint8_t* payload, size_t len);
bool setCsafeSpeed(float speed_kmh);
bool setCsafeIncline(float incline_pct);

// =============================================================================
// Servidor BLE Callbacks
// =============================================================================
class MyServerCallbacks : public BLEServerCallbacks {
    void onConnect(BLEServer* pServer) override {
        bleClientConnected = true;
        Serial.println("\n[BLE-FTMS] >>> ¡Cliente BLE Conectado! (Zwift / App)");
    }
    void onDisconnect(BLEServer* pServer) override {
        bleClientConnected = false;
        Serial.println("\n[BLE-FTMS] <<< Cliente BLE Desconectado. Reiniciando publicidad...");
        pServer->getAdvertising()->start();
    }
};

class ControlPointCallbacks : public BLECharacteristicCallbacks {
    void onWrite(BLECharacteristic* pChar) override {
        String val = pChar->getValue();
        if (val.length() == 0) return;

        uint8_t op = (uint8_t)val[0];
        Serial.printf("[BLE-FTMS] Control Point Comando: 0x%02X\n", op);

        if (op == FTMS_CP_OP_REQUEST_CONTROL) {
            uint8_t resp[3] = { FTMS_CP_OP_RESPONSE_CODE, op, FTMS_CP_RES_SUCCESS };
            pChar->setValue(resp, 3);
            pChar->indicate();
        } else if (op == FTMS_CP_OP_SET_TARGET_SPEED && val.length() >= 3) {
            uint16_t raw_spd = (uint8_t)val[1] | ((uint8_t)val[2] << 8);
            float spd_kmh = raw_spd / 100.0f;
            Serial.printf("[BLE-FTMS] Velocidad solicitada: %.2f km/h\n", spd_kmh);
            bool ok = setCsafeSpeed(spd_kmh);
            uint8_t resp[3] = { FTMS_CP_OP_RESPONSE_CODE, op, (uint8_t)(ok ? FTMS_CP_RES_SUCCESS : FTMS_CP_RES_OPERATION_FAILED) };
            pChar->setValue(resp, 3);
            pChar->indicate();
        } else if (op == FTMS_CP_OP_SET_TARGET_INCLINE && val.length() >= 3) {
            int16_t raw_inc = (int16_t)((uint8_t)val[1] | ((uint8_t)val[2] << 8));
            float inc_pct = raw_inc / 10.0f;
            Serial.printf("[BLE-FTMS] Inclinacion solicitada: %.1f %%\n", inc_pct);
            bool ok = setCsafeIncline(inc_pct);
            uint8_t resp[3] = { FTMS_CP_OP_RESPONSE_CODE, op, (uint8_t)(ok ? FTMS_CP_RES_SUCCESS : FTMS_CP_RES_OPERATION_FAILED) };
            pChar->setValue(resp, 3);
            pChar->indicate();
        } else if (op == FTMS_CP_OP_START_OR_RESUME) {
            uint8_t inuse_cmd = CSAFE_GOINUSE_CMD;
            sendCsafePayload(&inuse_cmd, 1);
            uint8_t resp[3] = { FTMS_CP_OP_RESPONSE_CODE, op, FTMS_CP_RES_SUCCESS };
            pChar->setValue(resp, 3);
            pChar->indicate();
        } else if (op == FTMS_CP_OP_STOP_OR_PAUSE) {
            uint8_t idle_cmd = CSAFE_GOIDLE_CMD;
            sendCsafePayload(&idle_cmd, 1);
            uint8_t resp[3] = { FTMS_CP_OP_RESPONSE_CODE, op, FTMS_CP_RES_SUCCESS };
            pChar->setValue(resp, 3);
            pChar->indicate();
        } else {
            uint8_t resp[3] = { FTMS_CP_OP_RESPONSE_CODE, op, FTMS_CP_RES_NOT_SUPPORTED };
            pChar->setValue(resp, 3);
            pChar->indicate();
        }
    }
};

// =============================================================================
// Funciones de Protocolo CSAFE
// =============================================================================
uint8_t calcXorChecksum(const uint8_t* buf, size_t len) {
    uint8_t chk = 0;
    for (size_t i = 0; i < len; i++) chk ^= buf[i];
    return chk;
}

size_t buildCsafeFrame(const uint8_t* payload, size_t len, uint8_t* out_buf, size_t max_out) {
    if (!payload || !out_buf || len == 0 || max_out < 4) return 0;
    size_t idx = 0;
    out_buf[idx++] = CSAFE_FRAME_START_FLAG;
    uint8_t chk = 0;

    for (size_t i = 0; i < len; i++) {
        uint8_t b = payload[i];
        chk ^= b;
        if (b >= 0xF0 && b <= 0xF3) {
            out_buf[idx++] = CSAFE_BYTE_STUFFING_FLAG;
            out_buf[idx++] = (b - 0xF0);
        } else {
            out_buf[idx++] = b;
        }
    }

    if (chk >= 0xF0 && chk <= 0xF3) {
        out_buf[idx++] = CSAFE_BYTE_STUFFING_FLAG;
        out_buf[idx++] = (chk - 0xF0);
    } else {
        out_buf[idx++] = chk;
    }
    out_buf[idx++] = CSAFE_FRAME_END_FLAG;
    return idx;
}

bool parseCsafeFrame(const uint8_t* in_frame, size_t in_len, uint8_t* out_payload, size_t* out_len) {
    if (!in_frame || !out_payload || !out_len || in_len < 3) return false;
    
    size_t s = 0; bool found_s = false;
    for (size_t i = 0; i < in_len; i++) {
        if (in_frame[i] == CSAFE_FRAME_START_FLAG || in_frame[i] == CSAFE_EXT_FRAME_START_FLAG) {
            s = i; found_s = true; break;
        }
    }
    if (!found_s) return false;

    size_t e = 0; bool found_e = false;
    for (size_t i = s + 1; i < in_len; i++) {
        if (in_frame[i] == CSAFE_FRAME_END_FLAG) {
            e = i; found_e = true; break;
        }
    }
    if (!found_e || e <= s + 1) return false;

    size_t p_idx = 0;
    for (size_t i = s + 1; i < e; i++) {
        uint8_t b = in_frame[i];
        if (b == CSAFE_BYTE_STUFFING_FLAG) {
            if (i + 1 >= e) return false;
            i++;
            out_payload[p_idx++] = 0xF0 + in_frame[i];
        } else {
            out_payload[p_idx++] = b;
        }
    }

    if (p_idx < 2) return false;
    size_t data_len = p_idx - 1;
    if (out_payload[data_len] != calcXorChecksum(out_payload, data_len)) return false;

    *out_len = data_len;
    return true;
}

bool sendCsafePayload(const uint8_t* payload, size_t len) {
    while (Serial2.available()) Serial2.read();

    size_t f_len = buildCsafeFrame(payload, len, tx_frame_buf, sizeof(tx_frame_buf));
    if (f_len == 0) return false;

    Serial2.write(tx_frame_buf, f_len);
    Serial2.flush();

    unsigned long start = millis();
    size_t rx_idx = 0;
    bool receiving = false;

    while (millis() - start < 350) {
        while (Serial2.available()) {
            uint8_t b = Serial2.read();
            if (!receiving) {
                if (b == CSAFE_FRAME_START_FLAG || b == CSAFE_EXT_FRAME_START_FLAG) {
                    receiving = true;
                    rx_idx = 0;
                    rx_frame_buf[rx_idx++] = b;
                }
            } else {
                if (rx_idx < sizeof(rx_frame_buf)) rx_frame_buf[rx_idx++] = b;
                if (b == CSAFE_FRAME_END_FLAG) {
                    size_t p_len = 0;
                    if (parseCsafeFrame(rx_frame_buf, rx_idx, rx_payload_buf, &p_len)) {
                        g_treadmill.state = rx_payload_buf[0] & 0x0F;
                        g_treadmill.connected = true;
                        g_treadmill.last_rx_ms = millis();

                        size_t idx = 1;
                        while (idx < p_len) {
                            uint8_t cmd = rx_payload_buf[idx++];
                            if (idx >= p_len) break;
                            uint8_t dlen = rx_payload_buf[idx++];
                            if (idx + dlen > p_len) break;

                            if (cmd == CSAFE_GETSPEED_CMD && dlen >= 2) {
                                uint16_t raw = rx_payload_buf[idx] | (rx_payload_buf[idx+1] << 8);
                                g_treadmill.speed_kmh = (float)raw / 100.0f;
                            } else if (cmd == CSAFE_GETGRADE_CMD && dlen >= 2) {
                                int16_t raw = (int16_t)(rx_payload_buf[idx] | (rx_payload_buf[idx+1] << 8));
                                g_treadmill.incline_percent = (raw > 100) ? (raw / 100.0f) : (raw / 10.0f);
                            } else if (cmd == CSAFE_GETTTIME_CMD && dlen >= 3) {
                                g_treadmill.hours = rx_payload_buf[idx];
                                g_treadmill.minutes = rx_payload_buf[idx+1];
                                g_treadmill.seconds = rx_payload_buf[idx+2];
                                g_treadmill.total_seconds = ((uint32_t)g_treadmill.hours * 3600) +
                                                            ((uint32_t)g_treadmill.minutes * 60) +
                                                            g_treadmill.seconds;
                            } else if (cmd == CSAFE_GETHORIZONTAL_CMD && dlen >= 2) {
                                uint16_t raw = rx_payload_buf[idx] | (rx_payload_buf[idx+1] << 8);
                                uint8_t u = (dlen >= 3) ? rx_payload_buf[idx+2] : 0x01;
                                if (u == 0x01) {
                                    g_treadmill.distance_km = raw / 100.0f;
                                    g_treadmill.distance_meters = (uint32_t)(g_treadmill.distance_km * 1000);
                                } else {
                                    g_treadmill.distance_meters = raw;
                                    g_treadmill.distance_km = raw / 1000.0f;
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
                }
            }
        }
        delay(1);
    }
    return false;
}

bool setCsafeSpeed(float speed_kmh) {
    uint16_t raw = (uint16_t)(speed_kmh * 100.0f);
    uint8_t payload[] = { CSAFE_SETSPEED_CMD, 0x03, (uint8_t)(raw & 0xFF), (uint8_t)(raw >> 8), 0x01 };
    return sendCsafePayload(payload, sizeof(payload));
}

bool setCsafeIncline(float incline_pct) {
    int16_t raw = (int16_t)(incline_pct * 100.0f);
    uint8_t payload[] = { CSAFE_SETGRADE_CMD, 0x03, (uint8_t)(raw & 0xFF), (uint8_t)(raw >> 8), 0x01 };
    return sendCsafePayload(payload, sizeof(payload));
}

// =============================================================================
// Notificación BLE FTMS Treadmill Data (0x2ACD)
// =============================================================================
void notifyFtmsTreadmillData() {
    if (!bleClientConnected || pTreadmillDataChar == nullptr) return;

    uint8_t buf[32];
    size_t idx = 0;

    // Flags FTMS: 0x158C
    uint16_t flags = 0x158C;
    buf[idx++] = (uint8_t)(flags & 0xFF);
    buf[idx++] = (uint8_t)((flags >> 8) & 0xFF);

    // Instantaneous Speed (0.01 km/h)
    uint16_t spd_raw = (uint16_t)(g_treadmill.speed_kmh * 100.0f);
    buf[idx++] = (uint8_t)(spd_raw & 0xFF);
    buf[idx++] = (uint8_t)((spd_raw >> 8) & 0xFF);

    // Total Distance (3 bytes, metros)
    uint32_t dist = g_treadmill.distance_meters;
    buf[idx++] = (uint8_t)(dist & 0xFF);
    buf[idx++] = (uint8_t)((dist >> 8) & 0xFF);
    buf[idx++] = (uint8_t)((dist >> 16) & 0xFF);

    // Inclination & Ramp Angle (0.1 %)
    int16_t inc_raw = (int16_t)(g_treadmill.incline_percent * 10.0f);
    buf[idx++] = (uint8_t)(inc_raw & 0xFF);
    buf[idx++] = (uint8_t)((inc_raw >> 8) & 0xFF);
    buf[idx++] = 0x00; // Ramp LSB
    buf[idx++] = 0x00; // Ramp MSB

    // Energy / Calories (Total, Per Hour, Per Min)
    uint16_t cal = g_treadmill.calories;
    buf[idx++] = (uint8_t)(cal & 0xFF);
    buf[idx++] = (uint8_t)((cal >> 8) & 0xFF);
    buf[idx++] = (uint8_t)(cal & 0xFF); // Kcal/h aprox
    buf[idx++] = (uint8_t)((cal >> 8) & 0xFF);
    buf[idx++] = 0x01; // Kcal/min

    // Heart Rate (BPM)
    buf[idx++] = g_treadmill.heart_rate;

    // Elapsed Time (segundos)
    uint16_t el_s = (uint16_t)g_treadmill.total_seconds;
    buf[idx++] = (uint8_t)(el_s & 0xFF);
    buf[idx++] = (uint8_t)((el_s >> 8) & 0xFF);

    // Force on Belt & Power (Watts)
    buf[idx++] = 0x00; buf[idx++] = 0x00; // Force 0 N
    uint16_t pwr = g_treadmill.power_watts;
    buf[idx++] = (uint8_t)(pwr & 0xFF);
    buf[idx++] = (uint8_t)((pwr >> 8) & 0xFF);

    pTreadmillDataChar->setValue(buf, idx);
    pTreadmillDataChar->notify();
}

// =============================================================================
// Setup y Loop
// =============================================================================
void setup() {
    Serial.begin(115200);
    delay(600);
    Serial.println("\n============================================================");
    Serial.println("   PUENTE CSAFE a BLE FTMS - CAMINADORA CLST-DMHXX-01");
    Serial.println("============================================================");

    // 1. Inicializar UART2 para MAX3232 y caminadora
    Serial2.begin(9600, SERIAL_8N1, PIN_RX2, PIN_TX2);

    // 2. Inicializar BLE
    BLEDevice::init("LifeFitness-CLST");
    pServer = BLEDevice::createServer();
    pServer->setCallbacks(new MyServerCallbacks());

    // Servicio FTMS (0x1826)
    BLEService* pFtms = pServer->createService(BLE_UUID_FTMS_SERVICE);

    // Feature (0x2ACC)
    BLECharacteristic* pFeat = pFtms->createCharacteristic(BLE_UUID_FTMS_FEATURE, BLECharacteristic::PROPERTY_READ);
    uint8_t featData[8] = { 0x0E, 0x56, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00 };
    pFeat->setValue(featData, 8);

    // Treadmill Data (0x2ACD)
    pTreadmillDataChar = pFtms->createCharacteristic(BLE_UUID_FTMS_TREADMILL_DATA, BLECharacteristic::PROPERTY_NOTIFY);
    pTreadmillDataChar->addDescriptor(new BLE2902());

    // Control Point (0x2AD9)
    pControlPointChar = pFtms->createCharacteristic(BLE_UUID_FTMS_CONTROL_POINT, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_INDICATE);
    pControlPointChar->addDescriptor(new BLE2902());
    pControlPointChar->setCallbacks(new ControlPointCallbacks());

    // Status (0x2ADA)
    pStatusChar = pFtms->createCharacteristic(BLE_UUID_FTMS_STATUS, BLECharacteristic::PROPERTY_NOTIFY);
    pStatusChar->addDescriptor(new BLE2902());

    pFtms->start();

    // Servicio Device Info (0x180A)
    BLEService* pDevInfo = pServer->createService(BLE_UUID_DEVINFO_SERVICE);
    BLECharacteristic* pModel = pDevInfo->createCharacteristic(BLE_UUID_DEVINFO_MODEL, BLECharacteristic::PROPERTY_READ);
    pModel->setValue("CLST-DMHXX-01");
    pDevInfo->start();

    // Publicidad
    BLEAdvertising* pAdv = BLEDevice::getAdvertising();
    pAdv->addServiceUUID(BLE_UUID_FTMS_SERVICE);
    pAdv->setScanResponse(true);
    BLEDevice::startAdvertising();

    memset(&g_treadmill, 0, sizeof(g_treadmill));
    Serial.println("[INIT] Publicidad BLE FTMS iniciada. Esperando conexion...");
}

void loop() {
    unsigned long now = millis();

    // Timeout de conexión con caminadora
    if (now - g_treadmill.last_rx_ms > 2500) {
        g_treadmill.connected = false;
    }

    // Handshake inicial con caminadora si está desconectada
    if (!g_treadmill.connected) {
        if (now - lastHandshakeMs > 1500) {
            lastHandshakeMs = now;
            Serial.println("[CSAFE] Sincronizando con caminadora (RESET -> GETSTATUS)...");
            uint8_t reset_cmd = CSAFE_RESET_CMD;
            sendCsafePayload(&reset_cmd, 1);
            delay(50);
            uint8_t ping_cmd = CSAFE_GETSTATUS_CMD;
            if (sendCsafePayload(&ping_cmd, 1)) {
                Serial.println("[CSAFE] ¡Caminadora conectada y respondiendo!");
                uint8_t idle_cmd = CSAFE_GOIDLE_CMD;
                sendCsafePayload(&idle_cmd, 1);
            }
        }
        return;
    }

    // Sondeo de métricas cada 500 ms (2 Hz)
    if (now - lastPollMs >= 500) {
        lastPollMs = now;
        uint8_t poll_batch[] = {
            CSAFE_GETSTATUS_CMD,
            CSAFE_GETSPEED_CMD,
            CSAFE_GETGRADE_CMD,
            CSAFE_GETTTIME_CMD,
            CSAFE_GETHORIZONTAL_CMD,
            CSAFE_GETCALORIES_CMD,
            CSAFE_GETHRCUR_CMD,
            CSAFE_GETCADENCE_CMD,
            CSAFE_GETPOWER_CMD
        };
        sendCsafePayload(poll_batch, sizeof(poll_batch));
    }

    // Notificación BLE FTMS cada 500 ms (2 Hz)
    if (now - lastBleNotifyMs >= 500) {
        lastBleNotifyMs = now;
        notifyFtmsTreadmillData();
    }

    // Logs por Serial USB cada 1000 ms
    if (now - lastLogMs >= 1000) {
        lastLogMs = now;
        Serial.printf("[FTMS] BLE: %s | Vel: %.2f km/h | Inc: %.1f %% | Dist: %.2f km | T: %02d:%02d:%02d | Cal: %d kcal | FC: %d bpm | Pwr: %d W\n",
            bleClientConnected ? "CONECTADO" : "ESPERANDO",
            g_treadmill.speed_kmh,
            g_treadmill.incline_percent,
            g_treadmill.distance_km,
            g_treadmill.hours,
            g_treadmill.minutes,
            g_treadmill.seconds,
            g_treadmill.calories,
            g_treadmill.heart_rate,
            g_treadmill.power_watts
        );
    }
}
