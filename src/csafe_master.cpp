#include "csafe_master.h"
#include "debug_log.h"

CSAFEMaster::CSAFEMaster()
    : _serial(nullptr), _rxPin(16), _txPin(17), _baud(9600), _debugHex(false) {
    csafe_codec::initTelemetry(_telemetry);
}

CSAFEMaster::~CSAFEMaster() {
}

void CSAFEMaster::begin(HardwareSerial* serial_port, int rx_pin, int tx_pin, unsigned long baud) {
    _serial = serial_port;
    _rxPin = rx_pin;
    _txPin = tx_pin;
    _baud = baud;

    if (_serial != nullptr) {
        _serial->begin(_baud, SERIAL_8N1, _rxPin, _txPin);
        _serial->setTimeout(100);
        while (_serial->available()) {
            _serial->read();
        }
    }
}

void CSAFEMaster::logHexFrame(const char* dir, const uint8_t* buf, size_t len) {
    if (!_debugHex || buf == nullptr) return;
    char line[DebugLog::MAX_LINE_LEN];
    int pos = snprintf(line, sizeof(line), "[CSAFE-HEX %s (%uB)]", dir, (unsigned int)len);
    for (size_t i = 0; i < len && pos > 0 && (size_t)pos + 4 < sizeof(line); ++i) {
        pos += snprintf(line + pos, sizeof(line) - (size_t)pos, " %02X", buf[i]);
    }
    DebugLog::println(line);
}

void CSAFEMaster::checkConnectionTimeout(uint32_t timeout_ms) {
    if (_telemetry.is_connected && (millis() - _telemetry.last_packet_time_ms > timeout_ms)) {
        _telemetry.is_connected = false;
        _telemetry.state = CSAFE_STATE_OFFLINE;
        _telemetry.state_str = csafe_state_to_string(CSAFE_STATE_OFFLINE);
        _telemetry.speed_kmh = 0.0f;
        _telemetry.speed_mph = 0.0f;
        DebugLog::println("[CSAFE] Timeout de enlace: caminadora desconectada.");
    }
}

bool CSAFEMaster::receiveFrame(uint8_t* out_frame, size_t* out_len, uint32_t timeout_ms) {
    if (_serial == nullptr || out_frame == nullptr || out_len == nullptr) return false;

    uint32_t start_time = millis();
    size_t rx_count = 0;
    bool receiving_frame = false;

    while (millis() - start_time < timeout_ms) {
        while (_serial->available() > 0) {
            uint8_t b = (uint8_t)_serial->read();

            if (!receiving_frame) {
                if (b == CSAFE_FRAME_START_FLAG || b == CSAFE_EXT_FRAME_START_FLAG) {
                    receiving_frame = true;
                    rx_count = 0;
                    out_frame[rx_count++] = b;
                }
            } else {
                if (rx_count < MAX_FRAME_SIZE) {
                    out_frame[rx_count++] = b;
                } else {
                    // Trama excede el buffer maximo; reiniciar busqueda
                    receiving_frame = false;
                    rx_count = 0;
                    continue;
                }

                if (b == CSAFE_FRAME_END_FLAG) {
                    *out_len = rx_count;
                    return true;
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }

    return false;
}

bool CSAFEMaster::sendRawPayload(const uint8_t* payload, size_t len, uint32_t timeout_ms) {
    if (_serial == nullptr || payload == nullptr || len == 0) return false;

    while (_serial->available()) {
        _serial->read();
    }

    size_t frame_len = csafe_codec::encodeFrame(payload, len, _txFrameBuffer, MAX_FRAME_SIZE);
    if (frame_len == 0) return false;

    logHexFrame("TX", _txFrameBuffer, frame_len);

    _serial->write(_txFrameBuffer, frame_len);
    _serial->flush();
    _telemetry.frames_sent++;

    size_t rx_frame_len = 0;
    if (!receiveFrame(_rxFrameBuffer, &rx_frame_len, timeout_ms)) {
        _telemetry.timeouts++;
        checkConnectionTimeout(5000);
        return false;
    }

    logHexFrame("RX", _rxFrameBuffer, rx_frame_len);

    size_t rx_payload_len = 0;
    if (!csafe_codec::decodeFrame(_rxFrameBuffer, rx_frame_len,
                                  _rxPayloadBuffer, MAX_PAYLOAD_SIZE, &rx_payload_len)) {
        _telemetry.checksum_errors++;
        return false;
    }

    _telemetry.frames_received++;
    _telemetry.last_packet_time_ms = millis();
    _telemetry.is_connected = true;

    return csafe_codec::parsePayload(_rxPayloadBuffer, rx_payload_len, _telemetry);
}

bool CSAFEMaster::ping() {
    uint8_t cmd = CSAFE_GETSTATUS_CMD;
    return sendRawPayload(&cmd, 1, 220);
}

bool CSAFEMaster::reset() {
    uint8_t cmd = CSAFE_RESET_CMD;
    return sendRawPayload(&cmd, 1, 350);
}

bool CSAFEMaster::goIdle() {
    uint8_t cmd = CSAFE_GOIDLE_CMD;
    return sendRawPayload(&cmd, 1, 300);
}

bool CSAFEMaster::goReady() {
    uint8_t cmd = CSAFE_GOREADY_CMD;
    return sendRawPayload(&cmd, 1, 300);
}

bool CSAFEMaster::goInUse() {
    uint8_t cmd = CSAFE_GOINUSE_CMD;
    return sendRawPayload(&cmd, 1, 300);
}

bool CSAFEMaster::goFinished() {
    uint8_t cmd = CSAFE_GOFINISHED_CMD;
    return sendRawPayload(&cmd, 1, 300);
}

bool CSAFEMaster::stopBelt() {
    bool ok1 = setTargetSpeed(0.0f);
    vTaskDelay(pdMS_TO_TICKS(30));
    bool ok2 = goFinished();
    vTaskDelay(pdMS_TO_TICKS(30));
    bool ok3 = goIdle();
    _telemetry.speed_kmh = 0.0f;
    _telemetry.speed_mph = 0.0f;
    return ok1 || ok2 || ok3;
}

bool CSAFEMaster::queryStatus() {
    uint8_t cmd = CSAFE_GETSTATUS_CMD;
    return sendRawPayload(&cmd, 1, 250);
}

bool CSAFEMaster::querySpeed() {
    uint8_t cmd = CSAFE_GETSPEED_CMD;
    return sendRawPayload(&cmd, 1, 250);
}

bool CSAFEMaster::queryIncline() {
    uint8_t cmd = CSAFE_GETGRADE_CMD;
    return sendRawPayload(&cmd, 1, 250);
}

bool CSAFEMaster::queryDistance() {
    uint8_t cmd = CSAFE_GETHORIZONTAL_CMD;
    return sendRawPayload(&cmd, 1, 250);
}

bool CSAFEMaster::queryTime() {
    uint8_t cmd = CSAFE_GETTTIME_CMD;
    return sendRawPayload(&cmd, 1, 250);
}

bool CSAFEMaster::queryCalories() {
    uint8_t cmd = CSAFE_GETCALORIES_CMD;
    return sendRawPayload(&cmd, 1, 250);
}

bool CSAFEMaster::queryHeartRate() {
    uint8_t cmd = CSAFE_GETHRCUR_CMD;
    return sendRawPayload(&cmd, 1, 250);
}

bool CSAFEMaster::queryCadence() {
    uint8_t cmd = CSAFE_GETCADENCE_CMD;
    return sendRawPayload(&cmd, 1, 250);
}

bool CSAFEMaster::queryPower() {
    uint8_t cmd = CSAFE_GETPOWER_CMD;
    return sendRawPayload(&cmd, 1, 250);
}

bool CSAFEMaster::pollAllMetrics() {
    uint8_t cmd_batch[] = {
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

    return sendRawPayload(cmd_batch, sizeof(cmd_batch), 350);
}

bool CSAFEMaster::setTargetSpeed(float speed_kmh) {
    uint8_t payload[5];
    size_t len = csafe_codec::buildSetSpeedPayload(
        speed_kmh, _telemetry.last_speed_unit, payload, sizeof(payload));
    if (len == 0) return false;
    return sendRawPayload(payload, len, 350);
}

bool CSAFEMaster::setTargetIncline(float incline_percent) {
    uint8_t payload[5];
    size_t len = csafe_codec::buildSetInclinePayload(
        incline_percent, _telemetry.last_grade_unit, payload, sizeof(payload));
    if (len == 0) return false;
    return sendRawPayload(payload, len, 350);
}

void CSAFEMaster::printTelemetry(const TreadmillTelemetry_t& telem, Stream& out) {
    out.printf("[%s] Estado:%s | Link:%s | Vel:%.2f km/h (%.2f mph) | Inc:%.1f%% | Dist:%.2f km | T:%02u:%02u:%02u | Cal:%u | FC:%u bpm | W:%u\n",
        telem.is_simulated ? "SIM" : "CSAFE",
        telem.state_str ? telem.state_str : "UNKNOWN",
        telem.is_connected ? "ON" : "OFF",
        telem.speed_kmh,
        telem.speed_mph,
        telem.incline_percent,
        telem.distance_km,
        telem.time_hours,
        telem.time_minutes,
        telem.time_seconds,
        telem.calories,
        telem.heart_rate_bpm,
        telem.power_watts
    );
}

String CSAFEMaster::telemetryToJSON(const TreadmillTelemetry_t& telem) {
    char json_buf[384];
    snprintf(json_buf, sizeof(json_buf),
        "{\"mode\":\"%s\",\"connected\":%s,\"state\":\"%s\",\"prev\":\"%s\","
        "\"speed_kmh\":%.2f,\"speed_mph\":%.2f,\"incline_pct\":%.1f,"
        "\"distance_km\":%.3f,\"distance_m\":%lu,\"time\":\"%02u:%02u:%02u\",\"time_sec\":%lu,"
        "\"calories\":%u,\"heart_rate\":%u,\"cadence\":%u,\"power_w\":%u,"
        "\"units\":{\"spd\":\"0x%02X\",\"grd\":\"0x%02X\",\"dst\":\"0x%02X\"},"
        "\"rx_pkts\":%lu,\"chk_errs\":%lu,\"timeouts\":%lu}",
        telem.is_simulated ? "sim" : "csafe",
        telem.is_connected ? "true" : "false",
        telem.state_str ? telem.state_str : "UNKNOWN",
        csafe_prev_status_to_string(telem.prev_status),
        telem.speed_kmh,
        telem.speed_mph,
        telem.incline_percent,
        telem.distance_km,
        (unsigned long)telem.distance_meters,
        telem.time_hours,
        telem.time_minutes,
        telem.time_seconds,
        (unsigned long)telem.total_time_seconds,
        telem.calories,
        telem.heart_rate_bpm,
        telem.cadence_spm,
        telem.power_watts,
        telem.last_speed_unit,
        telem.last_grade_unit,
        telem.last_distance_unit,
        (unsigned long)telem.frames_received,
        (unsigned long)telem.checksum_errors,
        (unsigned long)telem.timeouts
    );
    return String(json_buf);
}
