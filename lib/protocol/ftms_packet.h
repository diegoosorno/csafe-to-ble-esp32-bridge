#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "csafe_protocol.h"

/**
 * @file ftms_packet.h
 * @brief Definiciones y serializador binario Bluetooth SIG FTMS v1.0 (portable C++).
 */

// =============================================================================
// UUIDs 16-bit Estándar Bluetooth SIG (eficientes en Advertising <= 31 bytes)
// =============================================================================
#define FTMS_UUID16_SERVICE             0x1826
#define FTMS_UUID16_FEATURE             0x2ACC
#define FTMS_UUID16_TREADMILL_DATA      0x2ACD
#define FTMS_UUID16_TRAINING_STATUS     0x2AD3
#define FTMS_UUID16_SPEED_RANGE         0x2AD4
#define FTMS_UUID16_INCLINE_RANGE       0x2AD5
#define FTMS_UUID16_CONTROL_POINT       0x2AD9
#define FTMS_UUID16_STATUS              0x2ADA

#define DEVINFO_UUID16_SERVICE          0x180A
#define DEVINFO_UUID16_MANUFACTURER     0x2A29
#define DEVINFO_UUID16_MODEL            0x2A24
#define DEVINFO_UUID16_FIRMWARE         0x2A26

#define FTMS_GAP_APPEARANCE_RUNNING     0x0440  ///< Generic Running/Walking Sensor

// =============================================================================
// Opcodes del Fitness Machine Control Point (0x2AD9)
// =============================================================================
#define FTMS_CP_OP_REQUEST_CONTROL      0x00
#define FTMS_CP_OP_RESET                0x01
#define FTMS_CP_OP_SET_TARGET_SPEED     0x02
#define FTMS_CP_OP_SET_TARGET_INCLINE   0x03
#define FTMS_CP_OP_START_OR_RESUME      0x07
#define FTMS_CP_OP_STOP_OR_PAUSE        0x08
#define FTMS_CP_OP_RESPONSE_CODE        0x80

// Result Codes (Control Point)
#define FTMS_CP_RES_SUCCESS             0x01
#define FTMS_CP_RES_NOT_SUPPORTED       0x02
#define FTMS_CP_RES_INVALID_PARAMETER   0x03
#define FTMS_CP_RES_OPERATION_FAILED    0x04
#define FTMS_CP_RES_CONTROL_NOT_PERM    0x05

// =============================================================================
// Opcodes del Fitness Machine Status (0x2ADA)
// =============================================================================
#define FTMS_STATUS_RESET               0x01
#define FTMS_STATUS_STOPPED_OR_PAUSED   0x02
#define FTMS_STATUS_STARTED_OR_RESUMED  0x04
#define FTMS_STATUS_TARGET_SPEED_CHG    0x05
#define FTMS_STATUS_TARGET_INCLINE_CHG  0x06

// =============================================================================
// Valores de Training Status (0x2AD3 - Bluetooth SIG FTMS v1.0 Sec. 4.10)
// =============================================================================
#define FTMS_TRAIN_STATUS_OTHER         0x00
#define FTMS_TRAIN_STATUS_IDLE          0x01
#define FTMS_TRAIN_STATUS_MANUAL        0x0D
#define FTMS_TRAIN_STATUS_PRE_WORKOUT   0x0E
#define FTMS_TRAIN_STATUS_POST_WORKOUT  0x0F

// =============================================================================
// Constantes de Rango y Capacidades de la Caminadora Life Fitness CLST-DMHXX-01
// =============================================================================
namespace ftms_packet {

// Flags 0x058C -> exactamente 19 bytes (compatible con ATT MTU por defecto de 20 bytes)
constexpr uint16_t TREADMILL_DATA_FLAGS     = 0x058C;
constexpr size_t   TREADMILL_DATA_LEN       = 19;

// Features (0x2ACC) alineadas exactamente con los campos enviados en 0x2ACD:
// Bit 2: Total Distance (0x0004), Bit 3: Inclination (0x0008),
// Bit 9: Expended Energy (0x0200), Bit 10: Heart Rate (0x0400), Bit 12: Elapsed Time (0x1000)
constexpr uint32_t MACHINE_FEATURES_MASK    = 0x0000160C;
// Bit 0: Speed Target Setting, Bit 1: Inclination Target Setting
constexpr uint32_t TARGET_FEATURES_NONE     = 0x00000000;
constexpr uint32_t TARGET_FEATURES_SPEED    = 0x00000001;
constexpr uint32_t TARGET_FEATURES_INCLINE  = 0x00000002;
constexpr uint32_t TARGET_FEATURES_MASK     = 0x00000003;

enum class FtmsControlMode : uint8_t {
    READ_ONLY    = 0, ///< Solo telemetria (Target Settings = 0x00000000)
    INCLINE_ONLY = 1, ///< Telemetria + Inclinacion en vivo (Target Settings = 0x00000002, ideal CLST IN_USE)
    FULL         = 2  ///< Control completo velocidad + inclinacion (Target Settings = 0x00000003, simulador)
};

inline const char* ftmsControlModeToString(FtmsControlMode mode) {
    switch (mode) {
        case FtmsControlMode::INCLINE_ONLY: return "incline";
        case FtmsControlMode::FULL:         return "full";
        case FtmsControlMode::READ_ONLY:
        default:                            return "off";
    }
}

// Rangos soportados (0x2AD4 y 0x2AD5)
constexpr uint16_t SPEED_MIN_RAW            = 80;    // 0.80 km/h (0.01 km/h)
constexpr uint16_t SPEED_MAX_RAW            = 2000;  // 20.00 km/h
constexpr uint16_t SPEED_STEP_RAW           = 10;    // 0.10 km/h

constexpr int16_t  INCLINE_MIN_RAW          = 0;     // 0.0 % (0.1 %)
constexpr int16_t  INCLINE_MAX_RAW          = 150;   // 15.0 %
constexpr uint16_t INCLINE_STEP_RAW         = 5;     // 0.5 %

constexpr float    SPEED_MIN_KMH            = 0.80f;
constexpr float    SPEED_MAX_KMH            = 20.00f;
constexpr float    INCLINE_MIN_PCT          = 0.0f;
constexpr float    INCLINE_MAX_PCT          = 15.0f;

size_t buildFeaturePacket(uint8_t* outBuf, size_t maxLen, FtmsControlMode mode);
size_t buildFeaturePacket(uint8_t* outBuf, size_t maxLen, bool controlEnabled = true);
size_t buildSpeedRangePacket(uint8_t* outBuf, size_t maxLen);
size_t buildInclineRangePacket(uint8_t* outBuf, size_t maxLen);
size_t buildAdvertisingServiceData(uint8_t* outBuf, size_t maxLen);
size_t buildTreadmillDataPacket(const TreadmillTelemetry_t& telem, uint8_t* outBuf, size_t maxLen);
size_t buildTrainingStatusPacket(uint8_t statusCode, uint8_t* outBuf, size_t maxLen);

bool    isTreadmillMoving(const TreadmillTelemetry_t& telem);
uint8_t deriveTrainingStatus(const TreadmillTelemetry_t& telem);

bool isSpeedRawValid(uint16_t raw_speed_0_01_kmh);
bool isInclineRawValid(int16_t raw_incline_0_1_pct);
bool isSpeedTargetValid(float speed_kmh);
bool isInclineTargetValid(float incline_pct);

} // namespace ftms_packet
