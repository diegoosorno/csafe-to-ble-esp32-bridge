#include "ftms_packet.h"
#include <math.h>

namespace ftms_packet {

namespace {

inline void writeU16LE(uint8_t* buf, size_t& idx, uint16_t v) {
    buf[idx++] = (uint8_t)(v & 0xFF);
    buf[idx++] = (uint8_t)((v >> 8) & 0xFF);
}

inline void writeS16LE(uint8_t* buf, size_t& idx, int16_t v) {
    writeU16LE(buf, idx, (uint16_t)v);
}

inline void writeU24LE(uint8_t* buf, size_t& idx, uint32_t v) {
    buf[idx++] = (uint8_t)(v & 0xFF);
    buf[idx++] = (uint8_t)((v >> 8) & 0xFF);
    buf[idx++] = (uint8_t)((v >> 16) & 0xFF);
}

inline void writeU32LE(uint8_t* buf, size_t& idx, uint32_t v) {
    buf[idx++] = (uint8_t)(v & 0xFF);
    buf[idx++] = (uint8_t)((v >> 8) & 0xFF);
    buf[idx++] = (uint8_t)((v >> 16) & 0xFF);
    buf[idx++] = (uint8_t)((v >> 24) & 0xFF);
}

} // namespace

size_t buildFeaturePacket(uint8_t* outBuf, size_t maxLen, FtmsControlMode mode) {
    if (outBuf == nullptr || maxLen < 8) return 0;
    uint32_t targetMask = TARGET_FEATURES_NONE;
    if (mode == FtmsControlMode::INCLINE_ONLY) {
        targetMask = TARGET_FEATURES_INCLINE;
    } else if (mode == FtmsControlMode::FULL) {
        targetMask = TARGET_FEATURES_MASK;
    }
    size_t idx = 0;
    writeU32LE(outBuf, idx, MACHINE_FEATURES_MASK);
    writeU32LE(outBuf, idx, targetMask);
    return idx;
}

size_t buildFeaturePacket(uint8_t* outBuf, size_t maxLen, bool controlEnabled) {
    return buildFeaturePacket(outBuf, maxLen,
                              controlEnabled ? FtmsControlMode::FULL : FtmsControlMode::READ_ONLY);
}

size_t buildSpeedRangePacket(uint8_t* outBuf, size_t maxLen) {
    if (outBuf == nullptr || maxLen < 6) return 0;
    size_t idx = 0;
    writeU16LE(outBuf, idx, SPEED_MIN_RAW);
    writeU16LE(outBuf, idx, SPEED_MAX_RAW);
    writeU16LE(outBuf, idx, SPEED_STEP_RAW);
    return idx;
}

size_t buildInclineRangePacket(uint8_t* outBuf, size_t maxLen) {
    if (outBuf == nullptr || maxLen < 6) return 0;
    size_t idx = 0;
    writeS16LE(outBuf, idx, INCLINE_MIN_RAW);
    writeS16LE(outBuf, idx, INCLINE_MAX_RAW);
    writeU16LE(outBuf, idx, INCLINE_STEP_RAW);
    return idx;
}

size_t buildAdvertisingServiceData(uint8_t* outBuf, size_t maxLen) {
    // Bluetooth SIG FTMS v1.0 Section 3.1.1:
    // Octet 0: Flags (0x01 = Fitness Machine Available)
    // Octets 1-2: Fitness Machine Type uint16 LE (0x0001 = Treadmill)
    if (outBuf == nullptr || maxLen < 3) return 0;
    outBuf[0] = 0x01;
    outBuf[1] = 0x01;
    outBuf[2] = 0x00;
    return 3;
}

bool isTreadmillMoving(const TreadmillTelemetry_t& telem) {
    if (telem.speed_kmh < 0.05f) return false;
    if (telem.state == CSAFE_STATE_MANUAL || telem.state == CSAFE_STATE_OFFLINE) {
        return true;
    }
    if (telem.state == CSAFE_STATE_IN_USE) {
        // En Life Fitness CLST real, IN_USE antes de pulsar Intro reporta 0.80 km/h
        // con tiempo=0 y distancia=0 aunque el tapiz este detenido.
        return telem.is_simulated || telem.total_time_seconds > 0 || telem.distance_meters > 0;
    }
    return false;
}

uint8_t deriveTrainingStatus(const TreadmillTelemetry_t& telem) {
    if (isTreadmillMoving(telem)) {
        return FTMS_TRAIN_STATUS_MANUAL;
    }
    if (telem.state == CSAFE_STATE_IN_USE && !telem.is_simulated) {
        return FTMS_TRAIN_STATUS_PRE_WORKOUT;
    }
    if (telem.state == CSAFE_STATE_FINISH) {
        return FTMS_TRAIN_STATUS_POST_WORKOUT;
    }
    return FTMS_TRAIN_STATUS_IDLE;
}

size_t buildTrainingStatusPacket(uint8_t statusCode, uint8_t* outBuf, size_t maxLen) {
    // Bluetooth SIG FTMS v1.0 Sec. 4.10: [Flags=0x00 (sin string), Training Status]
    if (outBuf == nullptr || maxLen < 2) return 0;
    outBuf[0] = 0x00;
    outBuf[1] = statusCode;
    return 2;
}

size_t buildTreadmillDataPacket(const TreadmillTelemetry_t& telem, uint8_t* outBuf, size_t maxLen) {
    if (outBuf == nullptr || maxLen < TREADMILL_DATA_LEN) return 0;

    size_t idx = 0;

    // Estados de reposo donde la consola puede reportar tiempos objetivo (ej. 00:30:00 en IDLE)
    // o metricas residuales que NO deben filtrarse como telemetria de sesion activa.
    const bool is_rest_zero = (telem.state == CSAFE_STATE_IDLE ||
                               telem.state == CSAFE_STATE_READY ||
                               telem.state == CSAFE_STATE_HAVE_ID ||
                               telem.state == CSAFE_STATE_ERROR);
    const bool is_moving = isTreadmillMoving(telem);

    // 1. Flags (2 bytes) = 0x058C (MORE_DATA=0 -> Instantaneous Speed presente)
    writeU16LE(outBuf, idx, TREADMILL_DATA_FLAGS);

    // 2. Instantaneous Speed (2 bytes, uint16 LE, 0.01 km/h)
    float effective_speed = is_moving ? telem.speed_kmh : 0.0f;
    uint16_t speed_raw = (uint16_t)lroundf(effective_speed * 100.0f);
    writeU16LE(outBuf, idx, speed_raw);

    // 3. Total Distance (3 bytes, uint24 LE, metros)
    uint32_t effective_dist = is_rest_zero ? 0U : telem.distance_meters;
    writeU24LE(outBuf, idx, effective_dist);

    // 4. Inclination (sint16 LE, 0.1 %) + Ramp Angle Setting (sint16 LE, 0.1 deg, FTMS Sec. 4.3.1.5)
    int16_t inc_raw = (int16_t)lroundf(telem.incline_percent * 10.0f);
    float ramp_deg = atanf(telem.incline_percent / 100.0f) * 57.2957795f;
    int16_t ramp_raw = (int16_t)lroundf(ramp_deg * 10.0f);
    writeS16LE(outBuf, idx, inc_raw);
    writeS16LE(outBuf, idx, ramp_raw);

    // 5. Elapsed Time efectivo (evita filtrar el objetivo 00:30:00 en IDLE/READY)
    uint32_t effective_time_s = is_rest_zero ? 0U : telem.total_time_seconds;
    uint16_t elapsed_s = (effective_time_s > 65535U) ? 65535U : (uint16_t)effective_time_s;

    // 6. Expended Energy: Total (uint16 kcal), Per Hour (uint16 kcal/h), Per Minute (uint8 kcal/min)
    //    FTMS v1.0 Sec. 4.3.1.9: 0xFFFF / 0xFF = Data Not Available cuando no hay tasa valida.
    uint16_t total_cal = is_rest_zero ? 0U : telem.calories;
    uint16_t cal_per_hour = 0xFFFFU;
    uint8_t  cal_per_min  = 0xFFU;
    if (!is_rest_zero && effective_time_s >= 30U && total_cal > 0U) {
        float hours = (float)effective_time_s / 3600.0f;
        float rate = (float)total_cal / hours;
        cal_per_hour = (rate > 65534.0f) ? 65534U : (uint16_t)lroundf(rate);
        uint32_t cpm = cal_per_hour / 60U;
        cal_per_min = (cpm > 254U) ? 254U : (uint8_t)cpm;
    }

    writeU16LE(outBuf, idx, total_cal);
    writeU16LE(outBuf, idx, cal_per_hour);
    outBuf[idx++] = cal_per_min;

    // 7. Heart Rate (1 byte, uint8 BPM)
    outBuf[idx++] = telem.heart_rate_bpm;

    // 8. Elapsed Time (2 bytes, uint16 LE, segundos)
    writeU16LE(outBuf, idx, elapsed_s);

    return idx; // Exactamente 19 bytes
}

bool isSpeedRawValid(uint16_t raw_speed_0_01_kmh) {
    if (raw_speed_0_01_kmh == 0U) return true;
    return (raw_speed_0_01_kmh >= SPEED_MIN_RAW && raw_speed_0_01_kmh <= SPEED_MAX_RAW);
}

bool isInclineRawValid(int16_t raw_incline_0_1_pct) {
    return (raw_incline_0_1_pct >= INCLINE_MIN_RAW && raw_incline_0_1_pct <= INCLINE_MAX_RAW);
}

bool isSpeedTargetValid(float speed_kmh) {
    if (speed_kmh < -0.001f || speed_kmh > (SPEED_MAX_KMH + 0.01f)) return false;
    uint16_t raw = (uint16_t)lroundf(speed_kmh * 100.0f);
    return isSpeedRawValid(raw);
}

bool isInclineTargetValid(float incline_pct) {
    if (incline_pct < (INCLINE_MIN_PCT - 0.05f) || incline_pct > (INCLINE_MAX_PCT + 0.05f)) return false;
    int16_t raw = (int16_t)lroundf(incline_pct * 10.0f);
    return isInclineRawValid(raw);
}

} // namespace ftms_packet
