#include "rsc_packet.h"
#include <math.h>

namespace rsc_packet {

size_t buildRscFeaturePacket(uint8_t* outBuf, size_t maxLen) {
    if (outBuf == nullptr || maxLen < 2) return 0;
    outBuf[0] = (uint8_t)(RSC_FEATURE_MASK & 0xFF);
    outBuf[1] = (uint8_t)((RSC_FEATURE_MASK >> 8) & 0xFF);
    return 2;
}

size_t buildRscMeasurementPacket(const TreadmillTelemetry_t& telem, uint8_t* outBuf, size_t maxLen) {
    if (outBuf == nullptr || maxLen < RSC_MEASUREMENT_LEN) return 0;

    const bool is_rest_zero = (telem.state == CSAFE_STATE_IDLE ||
                               telem.state == CSAFE_STATE_READY ||
                               telem.state == CSAFE_STATE_HAVE_ID ||
                               telem.state == CSAFE_STATE_ERROR);
    const bool is_moving = (telem.speed_kmh >= 0.05f) &&
                           (telem.state == CSAFE_STATE_MANUAL ||
                            telem.state == CSAFE_STATE_OFFLINE ||
                            (telem.state == CSAFE_STATE_IN_USE &&
                             (telem.is_simulated || telem.total_time_seconds > 0 || telem.distance_meters > 0)));
    float effective_kmh = is_moving ? telem.speed_kmh : 0.0f;

    // 1. Flags (1 byte):
    //    Bit 0 (0x01): Instantaneous Stride Length Present = 0
    //    Bit 1 (0x02): Total Distance Present = 1
    //    Bit 2 (0x04): Walking (0) / Running (1)
    uint8_t flags = 0x02;
    if (effective_kmh >= RSC_RUNNING_THRESHOLD_KMH) {
        flags |= 0x04;
    }

    // 2. Instantaneous Speed (uint16 LE, unidades de 1/256 m/s)
    float speed_mps = effective_kmh / 3.6f;
    float scaled = speed_mps * 256.0f;
    uint16_t speed_raw = (scaled > 65535.0f) ? 65535U : (uint16_t)lroundf(scaled);

    // 3. Instantaneous Cadence (uint8, pasos por minuto; 0 si la consola no reporta cadencia)
    uint8_t cadence = (is_moving && telem.cadence_spm > 0U)
        ? ((telem.cadence_spm > 255U) ? 255U : (uint8_t)telem.cadence_spm) : 0U;

    // 4. Total Distance (uint32 LE, unidades de 1/10 m = decimetros)
    uint32_t dist_dm = 0;
    if (!is_rest_zero) {
        if (telem.distance_km > 0.0f) {
            dist_dm = (uint32_t)lroundf(telem.distance_km * 10000.0f);
        } else if (telem.distance_meters > 0) {
            dist_dm = telem.distance_meters * 10U;
        }
    }

    outBuf[0] = flags;
    outBuf[1] = (uint8_t)(speed_raw & 0xFF);
    outBuf[2] = (uint8_t)((speed_raw >> 8) & 0xFF);
    outBuf[3] = cadence;
    outBuf[4] = (uint8_t)(dist_dm & 0xFF);
    outBuf[5] = (uint8_t)((dist_dm >> 8) & 0xFF);
    outBuf[6] = (uint8_t)((dist_dm >> 16) & 0xFF);
    outBuf[7] = (uint8_t)((dist_dm >> 24) & 0xFF);

    return RSC_MEASUREMENT_LEN;
}

} // namespace rsc_packet
