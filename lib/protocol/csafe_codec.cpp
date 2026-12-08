#include "csafe_codec.h"
#include <string.h>
#include <math.h>

namespace csafe_codec {

namespace {

inline uint16_t readU16LE(const uint8_t* ptr) {
    return (uint16_t)ptr[0] | ((uint16_t)ptr[1] << 8);
}

inline int16_t readS16LE(const uint8_t* ptr) {
    return (int16_t)readU16LE(ptr);
}

inline uint32_t readU32LE(const uint8_t* ptr) {
    return (uint32_t)ptr[0] |
           ((uint32_t)ptr[1] << 8) |
           ((uint32_t)ptr[2] << 16) |
           ((uint32_t)ptr[3] << 24);
}

double decodeOdometerKm(uint32_t raw_odo, uint8_t unit_code) {
    switch (unit_code) {
        case CSAFE_UNIT_KM:         return (double)raw_odo;
        case CSAFE_UNIT_KM_0_1:     return (double)raw_odo / 10.0;
        case CSAFE_UNIT_KM_0_01:    return (double)raw_odo / 100.0;
        case CSAFE_UNIT_METER:      return (double)raw_odo / 1000.0;
        case CSAFE_UNIT_METER_0_1:  return (double)raw_odo / 10000.0;
        case CSAFE_UNIT_MILE:       return (double)raw_odo * (double)MPH_TO_KMH;
        case CSAFE_UNIT_MILE_0_1:   return ((double)raw_odo / 10.0) * (double)MPH_TO_KMH;
        case CSAFE_UNIT_MILE_0_01:  return ((double)raw_odo / 100.0) * (double)MPH_TO_KMH;
        case CSAFE_UNIT_MILE_0_001: return ((double)raw_odo / 1000.0) * (double)MPH_TO_KMH;
        case CSAFE_UNIT_FEET:       return ((double)raw_odo * 0.3048) / 1000.0;
        default:                    return (double)raw_odo / 100.0;
    }
}

void decodeSpeedValue(uint16_t raw_speed, uint8_t unit_code,
                      bool is_active, float& out_kmh, float& out_mph) {
    if (!is_active) {
        out_kmh = 0.0f;
        out_mph = 0.0f;
        return;
    }

    switch (unit_code) {
        // FitLinxx Imperial
        case CSAFE_UNIT_MPH:
            out_mph = (float)raw_speed;
            out_kmh = out_mph * MPH_TO_KMH;
            break;
        case CSAFE_UNIT_MPH_0_1:
            out_mph = (float)raw_speed / 10.0f;
            out_kmh = out_mph * MPH_TO_KMH;
            break;
        case CSAFE_UNIT_MPH_0_01:
        case CSAFE_UNIT_LEGACY_MPH_0_01:
            out_mph = (float)raw_speed / 100.0f;
            out_kmh = out_mph * MPH_TO_KMH;
            break;

        // FitLinxx Metrico
        case CSAFE_UNIT_KMH:
            out_kmh = (float)raw_speed;
            out_mph = out_kmh * KMH_TO_MPH;
            break;
        case CSAFE_UNIT_KMH_0_1:
            out_kmh = (float)raw_speed / 10.0f;
            out_mph = out_kmh * KMH_TO_MPH;
            break;
        case CSAFE_UNIT_KMH_0_01:
        case 0x01: // Fallback legacy (0.01 km/h)
        default:
            out_kmh = (float)raw_speed / 100.0f;
            out_mph = out_kmh * KMH_TO_MPH;
            break;
    }
}

float decodeGradeValue(int16_t raw_grade, uint8_t unit_code) {
    switch (unit_code) {
        case CSAFE_UNIT_GRADE_PCT:
            return (float)raw_grade;
        case CSAFE_UNIT_GRADE_PCT_0_1:
        case 0x01: // Fallback legacy (0.1%)
            return (float)raw_grade / 10.0f;
        case CSAFE_UNIT_GRADE_PCT_0_01:
            return (float)raw_grade / 100.0f;
        default:
            // Si la consola envia un codigo no catalogado, asumimos decimas de % (estandar comun)
            return (float)raw_grade / 10.0f;
    }
}

void decodeDistanceValue(uint16_t raw_dist, uint8_t unit_code,
                         uint32_t& out_meters, float& out_km, float& out_miles) {
    switch (unit_code) {
        // FitLinxx Metrico
        case CSAFE_UNIT_KM:
            out_km = (float)raw_dist;
            out_meters = (uint32_t)lroundf(out_km * 1000.0f);
            out_miles = out_km * KMH_TO_MPH;
            break;
        case CSAFE_UNIT_KM_0_1:
            out_km = (float)raw_dist / 10.0f;
            out_meters = (uint32_t)lroundf(out_km * 1000.0f);
            out_miles = out_km * KMH_TO_MPH;
            break;
        case CSAFE_UNIT_KM_0_01:
            out_km = (float)raw_dist / 100.0f;
            out_meters = (uint32_t)lroundf(out_km * 1000.0f);
            out_miles = out_km * KMH_TO_MPH;
            break;
        case CSAFE_UNIT_METER:
            out_meters = raw_dist;
            out_km = (float)raw_dist / 1000.0f;
            out_miles = out_km * KMH_TO_MPH;
            break;
        case CSAFE_UNIT_METER_0_1:
            out_meters = (uint32_t)lroundf((float)raw_dist / 10.0f);
            out_km = (float)raw_dist / 10000.0f;
            out_miles = out_km * KMH_TO_MPH;
            break;

        // FitLinxx Imperial
        case CSAFE_UNIT_MILE:
            out_miles = (float)raw_dist;
            out_km = out_miles * MPH_TO_KMH;
            out_meters = (uint32_t)lroundf(out_km * 1000.0f);
            break;
        case CSAFE_UNIT_MILE_0_1:
            out_miles = (float)raw_dist / 10.0f;
            out_km = out_miles * MPH_TO_KMH;
            out_meters = (uint32_t)lroundf(out_km * 1000.0f);
            break;
        case CSAFE_UNIT_MILE_0_01:
            out_miles = (float)raw_dist / 100.0f;
            out_km = out_miles * MPH_TO_KMH;
            out_meters = (uint32_t)lroundf(out_km * 1000.0f);
            break;
        case CSAFE_UNIT_MILE_0_001:
            out_miles = (float)raw_dist / 1000.0f;
            out_km = out_miles * MPH_TO_KMH;
            out_meters = (uint32_t)lroundf(out_km * 1000.0f);
            break;
        case CSAFE_UNIT_FEET:
            out_meters = (uint32_t)lroundf((float)raw_dist * 0.3048f);
            out_km = (float)out_meters / 1000.0f;
            out_miles = out_km * KMH_TO_MPH;
            break;

        default:
            // Fallback seguro: 0.01 km (compatibilidad)
            out_km = (float)raw_dist / 100.0f;
            out_meters = (uint32_t)lroundf(out_km * 1000.0f);
            out_miles = out_km * KMH_TO_MPH;
            break;
    }
}

} // namespace

uint8_t calculateChecksum(const uint8_t* buffer, size_t length) {
    uint8_t checksum = 0x00;
    for (size_t i = 0; i < length; ++i) {
        checksum ^= buffer[i];
    }
    return checksum;
}

size_t encodeFrame(const uint8_t* raw_payload, size_t raw_len,
                   uint8_t* out_frame, size_t max_out_len) {
    if (raw_payload == nullptr || out_frame == nullptr || raw_len == 0 || max_out_len < 4) {
        return 0;
    }

    size_t out_idx = 0;
    out_frame[out_idx++] = CSAFE_FRAME_START_FLAG;

    uint8_t checksum = 0x00;
    for (size_t i = 0; i < raw_len; ++i) {
        uint8_t b = raw_payload[i];
        checksum ^= b;

        if (b >= 0xF0 && b <= 0xF3) {
            if (out_idx + 2 >= max_out_len) return 0;
            out_frame[out_idx++] = CSAFE_BYTE_STUFFING_FLAG;
            out_frame[out_idx++] = (uint8_t)(b - 0xF0);
        } else {
            if (out_idx + 1 >= max_out_len) return 0;
            out_frame[out_idx++] = b;
        }
    }

    if (checksum >= 0xF0 && checksum <= 0xF3) {
        if (out_idx + 2 >= max_out_len) return 0;
        out_frame[out_idx++] = CSAFE_BYTE_STUFFING_FLAG;
        out_frame[out_idx++] = (uint8_t)(checksum - 0xF0);
    } else {
        if (out_idx + 1 >= max_out_len) return 0;
        out_frame[out_idx++] = checksum;
    }

    if (out_idx >= max_out_len) return 0;
    out_frame[out_idx++] = CSAFE_FRAME_END_FLAG;

    return out_idx;
}

bool decodeFrame(const uint8_t* in_frame, size_t in_len,
                 uint8_t* out_payload, size_t max_out_len, size_t* out_len) {
    if (in_frame == nullptr || out_payload == nullptr || out_len == nullptr ||
        in_len < 4 || max_out_len < 2) {
        return false;
    }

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

    size_t payload_idx = 0;
    for (size_t i = start_idx + 1; i < end_idx; ++i) {
        uint8_t b = in_frame[i];
        uint8_t decoded_byte = b;

        if (b == CSAFE_BYTE_STUFFING_FLAG) {
            if (i + 1 >= end_idx) return false;
            uint8_t escaped_val = in_frame[++i];
            if (escaped_val > 0x03) return false;
            decoded_byte = (uint8_t)(0xF0 + escaped_val);
        }

        if (payload_idx >= max_out_len) {
            return false; // Proteccion contra desbordamiento de buffer
        }
        out_payload[payload_idx++] = decoded_byte;
    }

    if (payload_idx < 2) return false; // Minimo: 1 byte Status + 1 byte Checksum

    size_t data_len = payload_idx - 1;
    uint8_t received_checksum = out_payload[data_len];
    uint8_t computed_checksum = calculateChecksum(out_payload, data_len);

    if (received_checksum != computed_checksum) {
        return false;
    }

    *out_len = data_len;
    return true;
}

void initTelemetry(TreadmillTelemetry_t& telem) {
    memset(&telem, 0, sizeof(TreadmillTelemetry_t));
    telem.state = CSAFE_STATE_OFFLINE;
    telem.state_str = csafe_state_to_string(CSAFE_STATE_OFFLINE);
    telem.is_connected = false;
    telem.is_simulated = false;
}

void initHardwareInfo(TreadmillHardwareInfo_t& hw) {
    memset(&hw, 0, sizeof(TreadmillHardwareInfo_t));
    strncpy(hw.serial_str, "(Pendiente)", sizeof(hw.serial_str) - 1);
    hw.serial_str[sizeof(hw.serial_str) - 1] = '\0';
}

bool parseHardwarePayload(const uint8_t* payload, size_t length, TreadmillHardwareInfo_t& hw) {
    if (payload == nullptr || length < 1) return false;

    size_t idx = 1; // Saltar Status Byte
    while (idx < length) {
        uint8_t cmd = payload[idx++];
        if (idx >= length) break;
        uint8_t data_len = payload[idx++];
        if (idx + data_len > length) break;

        switch (cmd) {
            case CSAFE_GETVERSION_CMD:
                if (data_len >= 5) {
                    hw.has_version = true;
                    hw.cap_version = true;
                    hw.mfg_id      = payload[idx];
                    hw.cid         = payload[idx + 1];
                    hw.model       = payload[idx + 2];
                    hw.version     = payload[idx + 3];
                    hw.release     = payload[idx + 4];
                }
                break;

            case CSAFE_GETUNITS_CMD:
                if (data_len >= 1) {
                    hw.has_units  = true;
                    hw.cap_units  = true;
                    hw.units_code = payload[idx];
                }
                break;

            case CSAFE_GETSERIAL_CMD: {
                hw.has_serial = true;
                hw.cap_serial = true;
                size_t out = 0;
                for (uint8_t i = 0; i < data_len && out + 1 < sizeof(hw.serial_str); ++i) {
                    uint8_t c = payload[idx + i];
                    if (c >= 0x20 && c <= 0x7E) {
                        hw.serial_str[out++] = (char)c;
                    }
                }
                hw.serial_str[out] = '\0';
                if (out == 0) {
                    strncpy(hw.serial_str, "(No grabado)", sizeof(hw.serial_str) - 1);
                    hw.serial_str[sizeof(hw.serial_str) - 1] = '\0';
                }
                break;
            }

            case CSAFE_GETODOMETER_CMD:
                if (data_len >= 5) {
                    hw.has_odometer  = true;
                    hw.cap_odometer  = true;
                    hw.odometer_raw  = readU32LE(&payload[idx]);
                    hw.odometer_unit = payload[idx + 4];
                    hw.odometer_km   = decodeOdometerKm(hw.odometer_raw, hw.odometer_unit);
                }
                break;

            case CSAFE_GETPROGRAM_CMD:
                if (data_len >= 1) {
                    hw.has_program   = true;
                    hw.cap_program   = true;
                    hw.program_id    = payload[idx];
                    hw.program_level = (data_len >= 2) ? payload[idx + 1] : 0;
                }
                break;

            case CSAFE_GETSPEED_CMD:      hw.cap_speed      = true; break;
            case CSAFE_GETGRADE_CMD:      hw.cap_grade      = true; break;
            case CSAFE_GETTTIME_CMD:      hw.cap_time       = true; break;
            case CSAFE_GETHORIZONTAL_CMD: hw.cap_distance   = true; break;
            case CSAFE_GETCALORIES_CMD:   hw.cap_calories   = true; break;
            case CSAFE_GETHRCUR_CMD:      hw.cap_heart_rate = true; break;
            case CSAFE_GETPOWER_CMD:      hw.cap_power      = true; break;
            case CSAFE_GETMETS_CMD:       hw.cap_mets       = true; break;
            case CSAFE_GETPACE_CMD:       hw.cap_pace       = true; break;
            case CSAFE_GETCADENCE_CMD:    hw.cap_cadence    = true; break;
            case CSAFE_GETVERTICAL_CMD:   hw.cap_vertical   = true; break;
            case CSAFE_GETERRORCODE_CMD:  hw.cap_error_code = true; break;
            default: break;
        }

        idx += data_len;
    }

    return true;
}

bool parsePayload(const uint8_t* payload, size_t length, TreadmillTelemetry_t& telem) {
    if (payload == nullptr || length < 1) return false;

    uint8_t status_byte = payload[0];
    telem.state = (CSAFE_MachineState_t)(status_byte & CSAFE_STATUS_STATE_MASK);
    telem.prev_status = (CSAFE_PrevFrameStatus_t)((status_byte & CSAFE_STATUS_PREV_MASK) >> 4);
    telem.frame_toggle = (status_byte & CSAFE_STATUS_TOGGLE_MASK) != 0;
    telem.state_str = csafe_state_to_string(telem.state);

    // Permitimos velocidad real en IN_USE, MANUAL y tambien OFFLINE (algunas consolas Life Fitness
    // reportan estado 0x09 durante sesiones locales Quick Start), manteniendo 0.0 en IDLE/READY/PAUSE/FINISH
    bool is_active = (telem.state == CSAFE_STATE_IN_USE ||
                      telem.state == CSAFE_STATE_MANUAL ||
                      telem.state == CSAFE_STATE_OFFLINE);
    if (!is_active) {
        telem.speed_kmh = 0.0f;
        telem.speed_mph = 0.0f;
    }

    size_t idx = 1;
    while (idx < length) {
        uint8_t cmd = payload[idx++];
        if (idx >= length) break;
        uint8_t data_len = payload[idx++];
        if (idx + data_len > length) break; // Trama truncada

        switch (cmd) {
            case CSAFE_GETSPEED_CMD: {
                if (data_len >= 2) {
                    uint16_t raw_speed = readU16LE(&payload[idx]);
                    uint8_t unit_code = (data_len >= 3) ? payload[idx + 2] : CSAFE_UNIT_KMH_0_01;
                    telem.last_speed_unit = unit_code;
                    decodeSpeedValue(raw_speed, unit_code, is_active, telem.speed_kmh, telem.speed_mph);
                }
                break;
            }

            case CSAFE_GETGRADE_CMD: {
                if (data_len >= 2) {
                    int16_t raw_grade = readS16LE(&payload[idx]);
                    uint8_t unit_code = (data_len >= 3) ? payload[idx + 2] : CSAFE_UNIT_GRADE_PCT_0_1;
                    telem.last_grade_unit = unit_code;
                    telem.incline_percent = decodeGradeValue(raw_grade, unit_code);
                }
                break;
            }

            case CSAFE_GETTTIME_CMD: {
                if (data_len >= 3) {
                    telem.time_hours = payload[idx];
                    telem.time_minutes = payload[idx + 1];
                    telem.time_seconds = payload[idx + 2];
                    telem.total_time_seconds = ((uint32_t)telem.time_hours * 3600U) +
                                               ((uint32_t)telem.time_minutes * 60U) +
                                               (uint32_t)telem.time_seconds;
                }
                break;
            }

            case CSAFE_GETHORIZONTAL_CMD: {
                if (data_len >= 2) {
                    uint16_t raw_dist = readU16LE(&payload[idx]);
                    uint8_t unit_code = (data_len >= 3) ? payload[idx + 2] : CSAFE_UNIT_KM_0_01;
                    telem.last_distance_unit = unit_code;
                    decodeDistanceValue(raw_dist, unit_code,
                                        telem.distance_meters, telem.distance_km, telem.distance_miles);
                }
                break;
            }

            case CSAFE_GETCALORIES_CMD: {
                if (data_len >= 2) {
                    telem.calories = readU16LE(&payload[idx]);
                }
                break;
            }

            case CSAFE_GETHRCUR_CMD: {
                if (data_len >= 1) {
                    telem.heart_rate_bpm = payload[idx];
                }
                break;
            }

            case CSAFE_GETCADENCE_CMD: {
                if (data_len >= 2) {
                    telem.cadence_spm = readU16LE(&payload[idx]);
                }
                break;
            }

            case CSAFE_GETPOWER_CMD: {
                if (data_len >= 2) {
                    telem.power_watts = readU16LE(&payload[idx]);
                }
                break;
            }

            case CSAFE_GETPROGRAM_CMD: {
                if (data_len >= 1) {
                    telem.program_id = payload[idx];
                }
                break;
            }

            default:
                break;
        }

        idx += data_len;
    }

    return true;
}

size_t buildSetSpeedPayload(float speed_kmh, uint8_t preferred_unit,
                            uint8_t* out_payload, size_t max_len) {
    if (out_payload == nullptr || max_len < 5) return 0;
    if (speed_kmh < 0.0f) speed_kmh = 0.0f;

    uint8_t unit = (preferred_unit != 0) ? preferred_unit : (uint8_t)CSAFE_UNIT_KMH_0_01;
    uint16_t raw = 0;

    switch (unit) {
        case CSAFE_UNIT_MPH:
            raw = (uint16_t)lroundf(speed_kmh * KMH_TO_MPH);
            break;
        case CSAFE_UNIT_MPH_0_1:
            raw = (uint16_t)lroundf(speed_kmh * KMH_TO_MPH * 10.0f);
            break;
        case CSAFE_UNIT_MPH_0_01:
            raw = (uint16_t)lroundf(speed_kmh * KMH_TO_MPH * 100.0f);
            break;
        case CSAFE_UNIT_KMH:
            raw = (uint16_t)lroundf(speed_kmh);
            break;
        case CSAFE_UNIT_KMH_0_1:
            raw = (uint16_t)lroundf(speed_kmh * 10.0f);
            break;
        case CSAFE_UNIT_KMH_0_01:
        default:
            unit = (uint8_t)CSAFE_UNIT_KMH_0_01;
            raw = (uint16_t)lroundf(speed_kmh * 100.0f);
            break;
    }

    out_payload[0] = CSAFE_SETSPEED_CMD;
    out_payload[1] = 0x03;
    out_payload[2] = (uint8_t)(raw & 0xFF);
    out_payload[3] = (uint8_t)((raw >> 8) & 0xFF);
    out_payload[4] = unit;
    return 5;
}

size_t buildSetInclinePayload(float incline_pct, uint8_t preferred_unit,
                              uint8_t* out_payload, size_t max_len) {
    if (out_payload == nullptr || max_len < 5) return 0;

    uint8_t unit = (preferred_unit != 0) ? preferred_unit : (uint8_t)CSAFE_UNIT_GRADE_PCT_0_1;
    int16_t raw = 0;

    switch (unit) {
        case CSAFE_UNIT_GRADE_PCT:
            raw = (int16_t)lroundf(incline_pct);
            break;
        case CSAFE_UNIT_GRADE_PCT_0_01:
            raw = (int16_t)lroundf(incline_pct * 100.0f);
            break;
        case CSAFE_UNIT_GRADE_PCT_0_1:
        default:
            unit = (uint8_t)CSAFE_UNIT_GRADE_PCT_0_1;
            raw = (int16_t)lroundf(incline_pct * 10.0f);
            break;
    }

    out_payload[0] = CSAFE_SETGRADE_CMD;
    out_payload[1] = 0x03;
    out_payload[2] = (uint8_t)((uint16_t)raw & 0xFF);
    out_payload[3] = (uint8_t)(((uint16_t)raw >> 8) & 0xFF);
    out_payload[4] = unit;
    return 5;
}

size_t buildSetUserInfoPayload(uint16_t weight_kg, uint8_t age, uint8_t gender,
                               uint8_t* out_payload, size_t max_len) {
    if (out_payload == nullptr || max_len < 7) return 0;
    if (weight_kg < 20) weight_kg = 20;
    if (weight_kg > 250) weight_kg = 250;
    if (age < 10) age = 10;
    if (age > 99) age = 99;
    if (gender != 1 && gender != 2) gender = 1;

    out_payload[0] = CSAFE_SETUSERINFO_CMD;
    out_payload[1] = 0x05;
    out_payload[2] = (uint8_t)(weight_kg & 0xFF);
    out_payload[3] = (uint8_t)((weight_kg >> 8) & 0xFF);
    out_payload[4] = (uint8_t)CSAFE_UNIT_KG;
    out_payload[5] = age;
    out_payload[6] = gender;
    return 7;
}

} // namespace csafe_codec
