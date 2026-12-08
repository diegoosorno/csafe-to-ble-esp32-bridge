#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "csafe_protocol.h"
#include "csafe_codec.h"

/**
 * @class TreadmillSimulator
 * @brief Simulador integrado de caminadora para validar Zwift / Kinni / Kinomap
 *        en banco de pruebas sin conexion fisica a la Life Fitness CLST-DMHXX-01.
 */
class TreadmillSimulator {
public:
    TreadmillSimulator();

    void setEnabled(bool enabled);
    bool isEnabled() const { return _enabled; }

    void update(uint32_t now_ms);

    bool setTargetSpeed(float speed_kmh, bool allowAutoStart = false);
    bool setTargetIncline(float incline_pct);
    bool setHeartRate(uint8_t bpm);
    bool startOrResume();
    bool pause();
    bool stop();
    bool reset();

    const TreadmillTelemetry_t& getTelemetry() const { return _telemetry; }

private:
    bool _enabled;
    uint32_t _lastUpdateMs;
    float _accumDistanceM;
    float _accumTimeSec;
    float _accumCalories;
    float _pausedSpeedKmh;
    float _presetSpeedKmh;
    TreadmillTelemetry_t _telemetry;
};
