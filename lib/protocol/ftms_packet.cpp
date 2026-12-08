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

size_t buildFeaturePacket(uint8_t* outBuf, size_t maxLen, bool controlEnabled) {
    if (outBuf == nullptr || maxLen < 8) return 0;
    size_t idx = 0;
    writeU32LE(outBuf, idx, MACHINE_FEATURES_MASK);
    writeU32LE(outBuf, idx, controlEnabled ? TARGET_FEATURES_MASK : TARGET_FEATURES_NONE);
    return idx;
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

size_t buildTreadmillDataPacket(const TreadmillTelemetry_t& telem, uint8_t* outBuf, size_t maxLen) {
    if (outBuf == nullptr || maxLen < TREADMILL_DATA_LEN) return 0;

    size_t idx = 0;

    // 1. Flags (2 bytes) = 0x058C
    writeU16LE(outBuf, idx, TREADMILL_DATA_FLAGS);

    // 2. Instantaneous Speed (2 bytes, uint16 LE, 0.01 km/h)
    //    Estrictamente 0.00 km/h en reposo (IDLE/READY/PAUSE/FINISH); permitido en IN_USE, MANUAL u OFFLINE local
    bool is_active = (telem.state == CSAFE_STATE_IN_USE ||
                      telem.state == CSAFE_STATE_MANUAL ||
                      telem.state == CSAFE_STATE_OFFLINE);
    float effective_speed = (is_active && telem.speed_kmh > 0.0f) ? telem.speed_kmh : 0.0f;
    uint16_t speed_raw = (uint16_t)lroundf(effective_speed * 100.0f);
    writeU16LE(outBuf, idx, speed_raw);

    // 3. Total Distance (3 bytes, uint24 LE, metros)
    writeU24LE(outBuf, idx, telem.distance_meters);

    // 4. Inclination (sint16 LE, 0.1 %) + Ramp Angle Setting (sint16 LE, 0.1 deg)
    int16_t inc_raw = (int16_t)lroundf(telem.incline_percent * 10.0f);
    int16_t ramp_raw = 0;
    writeS16LE(outBuf, idx, inc_raw);
    writeS16LE(outBuf, idx, ramp_raw);

    // 5. Expended Energy: Total (uint16 kcal), Per Hour (uint16 kcal/h), Per Minute (uint8 kcal/min)
    uint16_t total_cal = telem.calories;
    uint16_t cal_per_hour = 0;
    if (telem.total_time_seconds >= 30 && total_cal > 0) {
        float hours = (float)telem.total_time_seconds / 3600.0f;
        float rate = (float)total_cal / hours;
        cal_per_hour = (rate > 65534.0f) ? 65534U : (uint16_t)lroundf(rate);
    }
    uint8_t cal_per_min = (cal_per_hour / 60U > 254U) ? 254U : (uint8_t)(cal_per_hour / 60U);

    writeU16LE(outBuf, idx, total_cal);
    writeU16LE(outBuf, idx, cal_per_hour);
    outBuf[idx++] = cal_per_min;

    // 6. Heart Rate (1 byte, uint8 BPM)
    outBuf[idx++] = telem.heart_rate_bpm;

    // 7. Elapsed Time (2 bytes, uint16 LE, segundos)
    uint16_t elapsed_s = (telem.total_time_seconds > 65535U) ? 65535U : (uint16_t)telem.total_time_seconds;
    writeU16LE(outBuf, idx, elapsed_s);

    return idx; // Exactamente 19 bytes
}

bool isSpeedTargetValid(float speed_kmh) {
    // 0.0 km/h permitido para detencion suave; en marcha dentro de [SPEED_MIN_KMH, SPEED_MAX_KMH]
    if (speed_kmh >= -0.001f && speed_kmh <= 0.001f) return true;
    return (speed_kmh >= (SPEED_MIN_KMH - 0.01f) && speed_kmh <= (SPEED_MAX_KMH + 0.01f));
}

bool isInclineTargetValid(float incline_pct) {
    return (incline_pct >= (INCLINE_MIN_PCT - 0.05f) && incline_pct <= (INCLINE_MAX_PCT + 0.05f));
}

} // namespace ftms_packet
