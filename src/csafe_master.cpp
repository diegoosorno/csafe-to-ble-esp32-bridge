#include "csafe_master.h"

CSAFEMaster::CSAFEMaster() : _serial(nullptr), _rxPin(16), _txPin(17), _baud(9600) {
    memset(&_telemetry, 0, sizeof(TreadmillTelemetry_t));
    _telemetry.state = CSAFE_STATE_OFFLINE;
    _telemetry.state_str = csafe_state_to_string(CSAFE_STATE_OFFLINE);
    _telemetry.is_connected = false;
}

CSAFEMaster::~CSAFEMaster() {
}

void CSAFEMaster::begin(HardwareSerial* serial_port, int rx_pin, int tx_pin, unsigned long baud) {
    _serial = serial_port;
    _rxPin = rx_pin;
    _txPin = tx_pin;
    _baud = baud;

    if (_serial != nullptr) {
        // Inicializa UART con 8 bits de datos, sin paridad, 1 bit de stop (8N1)
        _serial->begin(_baud, SERIAL_8N1, _rxPin, _txPin);
        _serial->setTimeout(100);
        // Limpia cualquier residuo en el buffer serie
        while (_serial->available()) {
            _serial->read();
        }
    }
}

uint8_t CSAFEMaster::calculateChecksum(const uint8_t* buffer, size_t length) {
    uint8_t checksum = 0x00;
    for (size_t i = 0; i < length; ++i) {
        checksum ^= buffer[i];
    }
    return checksum;
}

size_t CSAFEMaster::encodeFrame(const uint8_t* raw_payload, size_t raw_len, uint8_t* out_frame, size_t max_out_len) {
    if (raw_payload == nullptr || out_frame == nullptr || raw_len == 0 || max_out_len < 4) {
        return 0;
    }

    size_t out_idx = 0;

    // 1. Delimitador de inicio de trama estándar
    out_frame[out_idx++] = CSAFE_FRAME_START_FLAG;

    // 2. Byte Stuffing sobre la carga útil y cálculo de Checksum
    uint8_t checksum = 0x00;
    for (size_t i = 0; i < raw_len; ++i) {
        uint8_t b = raw_payload[i];
        checksum ^= b;

        if (b >= 0xF0 && b <= 0xF3) {
            if (out_idx + 2 >= max_out_len) return 0;
            out_frame[out_idx++] = CSAFE_BYTE_STUFFING_FLAG;
            out_frame[out_idx++] = (b - 0xF0);
        } else {
            if (out_idx + 1 >= max_out_len) return 0;
            out_frame[out_idx++] = b;
        }
    }

    // 3. Byte Stuffing sobre el Checksum si coincide con banderas
    if (checksum >= 0xF0 && checksum <= 0xF3) {
        if (out_idx + 2 >= max_out_len) return 0;
        out_frame[out_idx++] = CSAFE_BYTE_STUFFING_FLAG;
        out_frame[out_idx++] = (checksum - 0xF0);
    } else {
        if (out_idx + 1 >= max_out_len) return 0;
        out_frame[out_idx++] = checksum;
    }

    // 4. Delimitador de fin de trama
    if (out_idx + 1 >= max_out_len) return 0;
    out_frame[out_idx++] = CSAFE_FRAME_END_FLAG;

    return out_idx;
}

bool CSAFEMaster::decodeFrame(const uint8_t* in_frame, size_t in_len, uint8_t* out_payload, size_t* out_len) {
    if (in_frame == nullptr || out_payload == nullptr || out_len == nullptr || in_len < 3) {
        return false;
    }

    // Encuentra inicio de trama (0xF1 estándar o 0xF0 extendido)
    size_t start_idx = 0;
    bool start_found = false;
    for (size_t i = 0; i < in_len; ++i) {
        if (in_frame[i] == CSAFE_FRAME_START_FLAG || in_frame[i] == CSAFE_EXT_FRAME_START_FLAG) {
            start_idx = i;
            start_found = true;
            break;
        }
    }

    if (!start_found) return false;

    // Encuentra fin de trama (0xF2)
    size_t end_idx = 0;
    bool end_found = false;
    for (size_t i = start_idx + 1; i < in_len; ++i) {
        if (in_frame[i] == CSAFE_FRAME_END_FLAG) {
            end_idx = i;
            end_found = true;
            break;
        }
    }

    if (!end_found || end_idx <= start_idx + 1) return false;

    // Desentrelazado (Destuffing) de bytes entre start y end
    size_t payload_idx = 0;
    for (size_t i = start_idx + 1; i < end_idx; ++i) {
        uint8_t b = in_frame[i];
        if (b == CSAFE_BYTE_STUFFING_FLAG) {
            if (i + 1 >= end_idx) return false; // Error de escape incompleto
            i++;
            uint8_t escaped_val = in_frame[i];
            if (escaped_val > 0x03) return false;
            out_payload[payload_idx++] = 0xF0 + escaped_val;
        } else {
            out_payload[payload_idx++] = b;
        }
    }

    if (payload_idx < 2) return false; // Mínimo: 1 byte Status + 1 byte Checksum

    // Verificación de Checksum XOR
    // El último byte desentrelazado es el Checksum transmitido
    size_t data_len = payload_idx - 1;
    uint8_t received_checksum = out_payload[data_len];
    uint8_t computed_checksum = calculateChecksum(out_payload, data_len);

    if (received_checksum != computed_checksum) {
        return false;
    }

    *out_len = data_len; // Longitud del payload útil (sin el byte de checksum)
    return true;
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
                }

                if (b == CSAFE_FRAME_END_FLAG) {
                    *out_len = rx_count;
                    return true;
                }
            }
        }
        delay(1);
    }

    return false; // Timeout
}

bool CSAFEMaster::sendRawPayload(const uint8_t* payload, size_t len, uint32_t timeout_ms) {
    if (_serial == nullptr || payload == nullptr || len == 0) return false;

    // Limpia buffer de entrada antes de transmitir
    while (_serial->available()) {
        _serial->read();
    }

    size_t frame_len = encodeFrame(payload, len, _txFrameBuffer, MAX_FRAME_SIZE);
    if (frame_len == 0) return false;

    _serial->write(_txFrameBuffer, frame_len);
    _serial->flush();
    _telemetry.frames_sent++;

    size_t rx_frame_len = 0;
    if (!receiveFrame(_rxFrameBuffer, &rx_frame_len, timeout_ms)) {
        _telemetry.timeouts++;
        updateConnectionStatus(false);
        return false;
    }

    size_t rx_payload_len = 0;
    if (!decodeFrame(_rxFrameBuffer, rx_frame_len, _rxPayloadBuffer, &rx_payload_len)) {
        _telemetry.checksum_errors++;
        updateConnectionStatus(false);
        return false;
    }

    _telemetry.frames_received++;
    _telemetry.last_packet_time_ms = millis();
    updateConnectionStatus(true);

    return parsePayload(_rxPayloadBuffer, rx_payload_len);
}

bool CSAFEMaster::parsePayload(const uint8_t* payload, size_t length) {
    if (payload == nullptr || length < 1) return false;

    // 1. Extraer Byte de Estado del Esclavo (Primer byte obligatorio)
    uint8_t status_byte = payload[0];
    _telemetry.state = (CSAFE_MachineState_t)(status_byte & CSAFE_STATUS_STATE_MASK);
    _telemetry.prev_status = (CSAFE_PrevFrameStatus_t)((status_byte & CSAFE_STATUS_PREV_MASK) >> 4);
    _telemetry.frame_toggle = (status_byte & CSAFE_STATUS_TOGGLE_MASK) != 0;
    _telemetry.state_str = csafe_state_to_string(_telemetry.state);

    // 2. Procesar datos de comandos subsiguientes si existen
    size_t idx = 1;
    while (idx < length) {
        uint8_t cmd = payload[idx++];
        
        // En respuestas CSAFE con datos, el formato es [CMD] [LEN] [DATA...]
        if (idx >= length) break;
        uint8_t data_len = payload[idx++];

        if (idx + data_len > length) break; // Trama truncada

        switch (cmd) {
            case CSAFE_GETSPEED_CMD: {
                if (data_len >= 2) {
                    uint16_t raw_speed = payload[idx] | (payload[idx + 1] << 8);
                    uint8_t unit_code = (data_len >= 3) ? payload[idx + 2] : 0x01; // default km/h o 0.01

                    // La mayoría de caminadoras reportan centésimas (ej. 850 = 8.50 km/h o mph)
                    float speed_val = (float)raw_speed / 100.0f;
                    if (_telemetry.state != CSAFE_STATE_IN_USE && _telemetry.state != CSAFE_STATE_MANUAL) {
                        speed_val = 0.0f; // En reposo / pausa el tapiz está detenido
                    }
                    if (unit_code == CSAFE_UNIT_MILE || unit_code == 0) {
                        _telemetry.speed_mph = speed_val;
                        _telemetry.speed_kmh = speed_val * 1.60934f;
                    } else {
                        _telemetry.speed_kmh = speed_val;
                        _telemetry.speed_mph = speed_val / 1.60934f;
                    }
                }
                break;
            }

            case CSAFE_GETGRADE_CMD: {
                if (data_len >= 2) {
                    int16_t raw_grade = (int16_t)(payload[idx] | (payload[idx + 1] << 8));
                    // Reportado en centésimas o décimas de % (ej. 50 = 5.0% o 500 = 5.00%)
                    if (raw_grade > 100) {
                        _telemetry.incline_percent = (float)raw_grade / 100.0f;
                    } else {
                        _telemetry.incline_percent = (float)raw_grade / 10.0f;
                    }
                }
                break;
            }

            case CSAFE_GETTTIME_CMD: {
                if (data_len >= 3) {
                    _telemetry.time_hours = payload[idx];
                    _telemetry.time_minutes = payload[idx + 1];
                    _telemetry.time_seconds = payload[idx + 2];
                    _telemetry.total_time_seconds = ((uint32_t)_telemetry.time_hours * 3600) +
                                                    ((uint32_t)_telemetry.time_minutes * 60) +
                                                    _telemetry.time_seconds;
                }
                break;
            }

            case CSAFE_GETHORIZONTAL_CMD: {
                if (data_len >= 2) {
                    uint16_t raw_dist = payload[idx] | (payload[idx + 1] << 8);
                    uint8_t unit_code = (data_len >= 3) ? payload[idx + 2] : 0x01;

                    if (unit_code == CSAFE_UNIT_METER || unit_code == 2) {
                        _telemetry.distance_meters = raw_dist;
                        _telemetry.distance_km = (float)raw_dist / 1000.0f;
                        _telemetry.distance_miles = _telemetry.distance_km * 0.621371f;
                    } else if (unit_code == CSAFE_UNIT_KM || unit_code == 1) {
                        _telemetry.distance_km = (float)raw_dist / 100.0f;
                        _telemetry.distance_meters = (uint32_t)(_telemetry.distance_km * 1000.0f);
                        _telemetry.distance_miles = _telemetry.distance_km * 0.621371f;
                    } else { // Millas
                        _telemetry.distance_miles = (float)raw_dist / 100.0f;
                        _telemetry.distance_km = _telemetry.distance_miles * 1.60934f;
                        _telemetry.distance_meters = (uint32_t)(_telemetry.distance_km * 1000.0f);
                    }
                }
                break;
            }

            case CSAFE_GETCALORIES_CMD: {
                if (data_len >= 2) {
                    _telemetry.calories = payload[idx] | (payload[idx + 1] << 8);
                }
                break;
            }

            case CSAFE_GETHRCUR_CMD: {
                if (data_len >= 1) {
                    _telemetry.heart_rate_bpm = payload[idx];
                }
                break;
            }

            case CSAFE_GETCADENCE_CMD: {
                if (data_len >= 2) {
                    _telemetry.cadence_spm = payload[idx] | (payload[idx + 1] << 8);
                }
                break;
            }

            case CSAFE_GETPOWER_CMD: {
                if (data_len >= 2) {
                    _telemetry.power_watts = payload[idx] | (payload[idx + 1] << 8);
                }
                break;
            }

            case CSAFE_GETPROGRAM_CMD: {
                if (data_len >= 1) {
                    _telemetry.program_id = payload[idx];
                }
                break;
            }

            default:
                // Comando no manejado directamente o propietario
                break;
        }

        idx += data_len;
    }

    return true;
}

void CSAFEMaster::updateConnectionStatus(bool success) {
    if (success) {
        _telemetry.is_connected = true;
    } else {
        if (millis() - _telemetry.last_packet_time_ms > 2500) {
            _telemetry.is_connected = false;
            _telemetry.state = CSAFE_STATE_OFFLINE;
            _telemetry.state_str = csafe_state_to_string(CSAFE_STATE_OFFLINE);
        }
    }
}

bool CSAFEMaster::ping() {
    uint8_t cmd = CSAFE_GETSTATUS_CMD;
    return sendRawPayload(&cmd, 1, 300);
}

bool CSAFEMaster::reset() {
    uint8_t cmd = CSAFE_RESET_CMD;
    return sendRawPayload(&cmd, 1, 400);
}

bool CSAFEMaster::goIdle() {
    uint8_t cmd = CSAFE_GOIDLE_CMD;
    return sendRawPayload(&cmd, 1, 350);
}

bool CSAFEMaster::goInUse() {
    uint8_t cmd = CSAFE_GOINUSE_CMD;
    return sendRawPayload(&cmd, 1, 350);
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

bool CSAFEMaster::pollAllMetrics() {
    // Concatenamos múltiples comandos cortos en una sola trama CSAFE para máxima velocidad
    uint8_t cmd_batch[] = {
        CSAFE_GETSTATUS_CMD,
        CSAFE_GETSPEED_CMD,
        CSAFE_GETGRADE_CMD,
        CSAFE_GETTTIME_CMD,
        CSAFE_GETHORIZONTAL_CMD,
        CSAFE_GETCALORIES_CMD,
        CSAFE_GETHRCUR_CMD,
        CSAFE_GETCADENCE_CMD
    };

    return sendRawPayload(cmd_batch, sizeof(cmd_batch), 400);
}

bool CSAFEMaster::setTargetSpeed(float speed_kmh) {
    uint16_t raw_speed = (uint16_t)(speed_kmh * 100.0f);
    uint8_t payload[] = {
        CSAFE_SETSPEED_CMD,
        0x03,                           // Data length
        (uint8_t)(raw_speed & 0xFF),    // Speed LSB
        (uint8_t)((raw_speed >> 8) & 0xFF), // Speed MSB
        CSAFE_UNIT_KM                   // Unit (km/h)
    };
    return sendRawPayload(payload, sizeof(payload), 400);
}

bool CSAFEMaster::setTargetIncline(float incline_percent) {
    int16_t raw_grade = (int16_t)(incline_percent * 100.0f);
    uint8_t payload[] = {
        CSAFE_SETGRADE_CMD,
        0x03,                           // Data length
        (uint8_t)(raw_grade & 0xFF),    // Grade LSB
        (uint8_t)((raw_grade >> 8) & 0xFF), // Grade MSB
        0x01                            // Unit (%)
    };
    return sendRawPayload(payload, sizeof(payload), 400);
}

void CSAFEMaster::printTelemetry(Stream& out) {
    out.printf("[CSAFE] Estado: %s | Conectado: %s | Vel: %.2f km/h (%.2f mph) | Inc: %.1f %% | Dist: %.2f km | T: %02d:%02d:%02d | Cal: %d kcal | FC: %d bpm | Cad: %d spm\n",
        _telemetry.state_str,
        _telemetry.is_connected ? "SI" : "NO",
        _telemetry.speed_kmh,
        _telemetry.speed_mph,
        _telemetry.incline_percent,
        _telemetry.distance_km,
        _telemetry.time_hours,
        _telemetry.time_minutes,
        _telemetry.time_seconds,
        _telemetry.calories,
        _telemetry.heart_rate_bpm,
        _telemetry.cadence_spm
    );
}

String CSAFEMaster::getTelemetryJSON() {
    char json_buf[320];
    snprintf(json_buf, sizeof(json_buf),
        "{\"connected\":%s,\"state\":\"%s\",\"speed_kmh\":%.2f,\"speed_mph\":%.2f,\"incline_pct\":%.1f,\"distance_km\":%.3f,\"distance_m\":%u,\"time\":\"%02d:%02d:%02d\",\"time_sec\":%u,\"calories\":%u,\"heart_rate\":%u,\"cadence\":%u,\"power_w\":%u,\"rx_pkts\":%u,\"chk_errs\":%u}",
        _telemetry.is_connected ? "true" : "false",
        _telemetry.state_str,
        _telemetry.speed_kmh,
        _telemetry.speed_mph,
        _telemetry.incline_percent,
        _telemetry.distance_km,
        _telemetry.distance_meters,
        _telemetry.time_hours,
        _telemetry.time_minutes,
        _telemetry.time_seconds,
        _telemetry.total_time_seconds,
        _telemetry.calories,
        _telemetry.heart_rate_bpm,
        _telemetry.cadence_spm,
        _telemetry.power_watts,
        _telemetry.frames_received,
        _telemetry.checksum_errors
    );
    return String(json_buf);
}
