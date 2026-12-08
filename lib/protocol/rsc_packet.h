#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "csafe_protocol.h"

/**
 * @file rsc_packet.h
 * @brief Definiciones y serializador binario Bluetooth SIG RSC v1.0
 *        (Running Speed and Cadence Service - UUID 0x1814).
 *        Compatible con relojes deportivos (Garmin, Coros, Suunto, Polar) y apps
 *        como WorkOutDoors / iSmoothRun / Zwift Run en paralelo a FTMS.
 */

// =============================================================================
// UUIDs 16-bit Estandar Bluetooth SIG para RSC (Running Speed and Cadence)
// =============================================================================
#define RSC_UUID16_SERVICE          0x1814
#define RSC_UUID16_MEASUREMENT      0x2A53  ///< NOTIFY (Velocidad, Cadencia, Distancia, Walk/Run)
#define RSC_UUID16_FEATURE          0x2A54  ///< READ (Capacidades soportadas)
#define RSC_UUID16_SENSOR_LOCATION  0x2A5D  ///< READ (Ubicacion del sensor)

namespace rsc_packet {

// RSC Feature (0x2A54) uint16 LE:
// Bit 1 (0x0002): Total Distance Measurement Supported
// Bit 2 (0x0004): Walking or Running Status Supported
constexpr uint16_t RSC_FEATURE_MASK           = 0x0006;
constexpr uint8_t  RSC_SENSOR_LOCATION_OTHER  = 0x00;
constexpr float    RSC_RUNNING_THRESHOLD_KMH  = 6.5f;

// Longitud del paquete RSC Measurement con Total Distance presente:
// Flags (1B) + Speed (2B) + Cadence (1B) + Total Distance (4B) = 8 bytes
constexpr size_t   RSC_MEASUREMENT_LEN        = 8;

size_t buildRscFeaturePacket(uint8_t* outBuf, size_t maxLen);
size_t buildRscMeasurementPacket(const TreadmillTelemetry_t& telem, uint8_t* outBuf, size_t maxLen);

} // namespace rsc_packet
