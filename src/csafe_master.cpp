#include "csafe_master.h"
#include "debug_log.h"

CSAFEMaster::CSAFEMaster()
    : _serial(nullptr),
      _rxPin(16),
      _txPin(17),
      _baud(9600),
      _debugHex(false),
      _userWeightKg(70),
      _userAge(35),
      _userGender(1),
      _smoothDistanceMeters(0.0f),
      _lastRawDistanceMeters(0),
      _lastDistanceUpdateMs(0) {
    csafe_codec::initTelemetry(_telemetry);
    csafe_codec::initHardwareInfo(_hwInfo);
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

    csafe_codec::parseHardwarePayload(_rxPayloadBuffer, rx_payload_len, _hwInfo);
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

bool CSAFEMaster::goHaveId() {
    uint8_t cmd = CSAFE_GOHAVEID_CMD;
    return sendRawPayload(&cmd, 1, 300);
}

bool CSAFEMaster::goInUse() {
    // Secuencia atomica FitLinxx verificada en Life Fitness CLST (<300 ms en UART2):
    // READY -> GOIDLE (0x82) -> GOHAVEID (0x83) -> SETUSERINFO (0x2B+0x80) -> GOINUSE (0x85)
    if (_telemetry.state == CSAFE_STATE_READY) {
        goIdle();
        vTaskDelay(pdMS_TO_TICKS(60));
    }
    if (_telemetry.state == CSAFE_STATE_IDLE) {
        goHaveId();
        vTaskDelay(pdMS_TO_TICKS(80));
    }
    if (_telemetry.state == CSAFE_STATE_HAVE_ID) {
        setUserInfo(_userWeightKg, _userAge, _userGender);
        vTaskDelay(pdMS_TO_TICKS(80));
    }
    uint8_t cmd = CSAFE_GOINUSE_CMD;
    return sendRawPayload(&cmd, 1, 350);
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
    bool ok4 = false;
    if (!ok1 && !ok2 && !ok3) {
        // Fallback: CSAFE_RESET (0x81) cuando la consola bloquea comandos en MANUAL
        ok4 = reset();
    }
    _telemetry.speed_kmh = 0.0f;
    _telemetry.speed_mph = 0.0f;
    return ok1 || ok2 || ok3 || ok4;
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

bool CSAFEMaster::queryOdometer() {
    uint8_t cmd = CSAFE_GETODOMETER_CMD;
    return sendRawPayload(&cmd, 1, 300);
}

bool CSAFEMaster::queryHardwareInfo() {
    // Dividido en 2 tramas cortas para respetar comodamente MAX_PAYLOAD_SIZE (64B)
    uint8_t batch1[] = {
        CSAFE_GETVERSION_CMD,
        CSAFE_GETUNITS_CMD,
        CSAFE_GETSERIAL_CMD
    };
    uint8_t batch2[] = {
        CSAFE_GETODOMETER_CMD,
        CSAFE_GETPROGRAM_CMD,
        CSAFE_GETMETS_CMD
    };

    bool ok1 = sendRawPayload(batch1, sizeof(batch1), 350);
    vTaskDelay(pdMS_TO_TICKS(50));
    bool ok2 = sendRawPayload(batch2, sizeof(batch2), 350);
    if (ok1 || ok2) {
        _hwInfo.cap_probed = true;
    }
    return ok1 || ok2;
}

bool CSAFEMaster::pollAllMetrics() {
    // Comandos verificados en vivo en Life Fitness CLST-DMHXX-01 (v1.90).
    // Se omiten 0x80 (el byte de estado ya viene en toda respuesta) y 0xA7 (cadencia no soportada).
    uint8_t cmd_batch[] = {
        CSAFE_GETSPEED_CMD,
        CSAFE_GETGRADE_CMD,
        CSAFE_GETTTIME_CMD,
        CSAFE_GETHORIZONTAL_CMD,
        CSAFE_GETCALORIES_CMD,
        CSAFE_GETHRCUR_CMD,
        CSAFE_GETPOWER_CMD
    };

    bool ok = sendRawPayload(cmd_batch, sizeof(cmd_batch), 350);
    if (ok) {
        updateSmoothDistance(millis());
    }
    return ok;
}

void CSAFEMaster::updateSmoothDistance(uint32_t now_ms) {
    uint32_t raw_m = _telemetry.distance_meters;
    bool in_rest = (_telemetry.state == CSAFE_STATE_IDLE ||
                    _telemetry.state == CSAFE_STATE_READY ||
                    _telemetry.state == CSAFE_STATE_HAVE_ID ||
                    _telemetry.state == CSAFE_STATE_ERROR);

    if (in_rest || (raw_m == 0 && _telemetry.total_time_seconds == 0 && _telemetry.speed_kmh < 0.05f)) {
        _smoothDistanceMeters = 0.0f;
        _lastRawDistanceMeters = 0;
        _lastDistanceUpdateMs = now_ms;
        return;
    }

    // Detectar reinicio de sesion o nuevo salto del contador CSAFE
    if (raw_m < _lastRawDistanceMeters) {
        _smoothDistanceMeters = (float)raw_m;
        _lastRawDistanceMeters = raw_m;
    } else if (raw_m > _lastRawDistanceMeters) {
        _lastRawDistanceMeters = raw_m;
        if (_smoothDistanceMeters < (float)raw_m) {
            _smoothDistanceMeters = (float)raw_m;
        }
    }

    // Integrar sub-metros segun velocidad instantanea (solo si el reloj de sesion esta corriendo o hay distancia)
    if (_lastDistanceUpdateMs != 0 && _telemetry.speed_kmh >= 0.05f &&
        (_telemetry.total_time_seconds > 0 || raw_m > 0)) {
        float dt = (float)(now_ms - _lastDistanceUpdateMs) / 1000.0f;
        if (dt > 0.0f && dt <= 3.0f) {
            _smoothDistanceMeters += (_telemetry.speed_kmh / 3.6f) * dt;
        }
    }

    // Techo de interpolacion segun la resolucion real reportada por la consola
    float max_ahead = 9.8f; // 0x23 = 0.01 km (10 m) en Life Fitness CLST
    if (_telemetry.last_distance_unit == CSAFE_UNIT_METER ||
        _telemetry.last_distance_unit == CSAFE_UNIT_METER_0_1) {
        max_ahead = 0.9f;
    } else if (_telemetry.last_distance_unit == CSAFE_UNIT_KM_0_1) {
        max_ahead = 99.5f;
    } else if (_telemetry.last_distance_unit == CSAFE_UNIT_MILE_0_01) {
        max_ahead = 15.8f;
    }

    float ceiling = (float)_lastRawDistanceMeters + max_ahead;
    if (_smoothDistanceMeters > ceiling) {
        _smoothDistanceMeters = ceiling;
    }

    _telemetry.distance_meters = (uint32_t)lroundf(_smoothDistanceMeters);
    _telemetry.distance_km     = _smoothDistanceMeters / 1000.0f;
    _telemetry.distance_miles  = _telemetry.distance_km * csafe_codec::KMH_TO_MPH;
    _lastDistanceUpdateMs      = now_ms;
}

void CSAFEMaster::setUserProfile(uint16_t weight_kg, uint8_t age, uint8_t gender) {
    if (weight_kg >= 20 && weight_kg <= 250) _userWeightKg = weight_kg;
    if (age >= 10 && age <= 99) _userAge = age;
    if (gender == 1 || gender == 2) _userGender = gender;
}

bool CSAFEMaster::setUserInfo(uint16_t weight_kg, uint8_t age, uint8_t gender) {
    uint8_t payload[8];
    size_t len = csafe_codec::buildSetUserInfoPayload(weight_kg, age, gender, payload, 7);
    if (len == 0) return false;
    // Anexar GETSTATUS (0x80) para que la consola Life Fitness CLST responda ACK inmediato
    payload[len++] = CSAFE_GETSTATUS_CMD;
    return sendRawPayload(payload, len, 350);
}

bool CSAFEMaster::setTargetSpeed(float speed_kmh) {
    uint8_t payload[6];
    size_t len = csafe_codec::buildSetSpeedPayload(
        speed_kmh, _telemetry.last_speed_unit, payload, 5);
    if (len == 0) return false;
    // Anexar GETSTATUS (0x80) para ACK inmediato en Life Fitness CLST
    payload[len++] = CSAFE_GETSTATUS_CMD;
    return sendRawPayload(payload, len, 350);
}

bool CSAFEMaster::setTargetIncline(float incline_percent) {
    uint8_t payload[6];
    size_t len = csafe_codec::buildSetInclinePayload(
        incline_percent, _telemetry.last_grade_unit, payload, 5);
    if (len == 0) return false;
    // Anexar GETSTATUS (0x80) para ACK inmediato en Life Fitness CLST
    payload[len++] = CSAFE_GETSTATUS_CMD;
    return sendRawPayload(payload, len, 350);
}

bool CSAFEMaster::sendCustomPayload(const uint8_t* payload, size_t len, uint32_t timeout_ms) {
    bool prevHex = _debugHex;
    _debugHex = true;
    bool ok = sendRawPayload(payload, len, timeout_ms);
    _debugHex = prevHex;
    return ok;
}

void CSAFEMaster::probeConsole() {
    struct ProbeCmd {
        uint8_t cmd;
        const char* name;
    };

    static const ProbeCmd PROBE_LIST[] = {
        { CSAFE_GETSTATUS_CMD,     "GETSTATUS"     },
        { CSAFE_GETVERSION_CMD,    "GETVERSION"    },
        { CSAFE_GETUNITS_CMD,      "GETUNITS"      },
        { CSAFE_GETSERIAL_CMD,     "GETSERIAL"     },
        { CSAFE_GETODOMETER_CMD,   "GETODOMETER"   },
        { CSAFE_GETERRORCODE_CMD,  "GETERRORCODE"  },
        { CSAFE_GETPROGRAM_CMD,    "GETPROGRAM"    },
        { CSAFE_GETSPEED_CMD,      "GETSPEED"      },
        { CSAFE_GETPACE_CMD,       "GETPACE"       },
        { CSAFE_GETGRADE_CMD,      "GETGRADE"      },
        { CSAFE_GETTTIME_CMD,      "GETTTIME"      },
        { CSAFE_GETHORIZONTAL_CMD, "GETHORIZONTAL" },
        { CSAFE_GETVERTICAL_CMD,   "GETVERTICAL"   },
        { CSAFE_GETCALORIES_CMD,   "GETCALORIES"   },
        { CSAFE_GETHRCUR_CMD,      "GETHRCUR"      },
        { CSAFE_GETMETS_CMD,       "GETMETS"       },
        { CSAFE_GETPOWER_CMD,      "GETPOWER"      }
    };

    bool prevHex = _debugHex;
    _debugHex = true;
    DebugLog::println("================ CSAFE PROBE CONSOLA ================");
    for (size_t i = 0; i < sizeof(PROBE_LIST) / sizeof(PROBE_LIST[0]); ++i) {
        uint8_t c = PROBE_LIST[i].cmd;
        DebugLog::printf("[PROBE] %s (0x%02X):", PROBE_LIST[i].name, c);
        bool ok = sendRawPayload(&c, 1, 250);
        if (!ok) {
            DebugLog::printf("[PROBE]   -> TIMEOUT / SIN RESPUESTA");
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    DebugLog::println("================ FIN CSAFE PROBE ====================");
    _debugHex = prevHex;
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
