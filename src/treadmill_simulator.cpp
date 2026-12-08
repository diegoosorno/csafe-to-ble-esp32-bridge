#include "treadmill_simulator.h"
#include "ftms_packet.h"
#include <math.h>

TreadmillSimulator::TreadmillSimulator()
    : _enabled(false),
      _lastUpdateMs(0),
      _accumDistanceM(0.0f),
      _accumTimeSec(0.0f),
      _accumCalories(0.0f),
      _pausedSpeedKmh(0.0f),
      _presetSpeedKmh(0.0f) {
    csafe_codec::initTelemetry(_telemetry);
    _telemetry.is_simulated = true;
    _telemetry.is_connected = true;
    _telemetry.state = CSAFE_STATE_IDLE;
    _telemetry.state_str = csafe_state_to_string(CSAFE_STATE_IDLE);
    _telemetry.heart_rate_bpm = 72;
}

void TreadmillSimulator::setEnabled(bool enabled) {
    _enabled = enabled;
    _lastUpdateMs = 0;
    if (_enabled) {
        _telemetry.is_simulated = true;
        _telemetry.is_connected = true;
        if (_telemetry.state == CSAFE_STATE_OFFLINE) {
            _telemetry.state = CSAFE_STATE_IDLE;
            _telemetry.state_str = csafe_state_to_string(CSAFE_STATE_IDLE);
        }
    }
}

void TreadmillSimulator::update(uint32_t now_ms) {
    if (!_enabled) return;

    if (_lastUpdateMs == 0) {
        _lastUpdateMs = now_ms;
        return;
    }

    uint32_t dt_ms = now_ms - _lastUpdateMs;
    if (dt_ms == 0) return;
    _lastUpdateMs = now_ms;

    float dt_sec = (float)dt_ms / 1000.0f;

    if (_telemetry.state == CSAFE_STATE_IN_USE || _telemetry.state == CSAFE_STATE_MANUAL) {
        _accumTimeSec += dt_sec;

        float speed_mps = _telemetry.speed_kmh / 3.6f;
        _accumDistanceM += speed_mps * dt_sec;

        // Estimacion basica de gasto calorico (~1 kcal/kg/km asumiendo 75 kg + factor inclinacion)
        float incline_factor = 1.0f + (_telemetry.incline_percent * 0.045f);
        float dist_km_step = (speed_mps * dt_sec) / 1000.0f;
        _accumCalories += dist_km_step * 75.0f * incline_factor;

        _telemetry.total_time_seconds = (uint32_t)_accumTimeSec;
        _telemetry.time_hours = (uint8_t)(_telemetry.total_time_seconds / 3600U);
        _telemetry.time_minutes = (uint8_t)((_telemetry.total_time_seconds % 3600U) / 60U);
        _telemetry.time_seconds = (uint8_t)(_telemetry.total_time_seconds % 60U);

        _telemetry.distance_meters = (uint32_t)lroundf(_accumDistanceM);
        _telemetry.distance_km = _accumDistanceM / 1000.0f;
        _telemetry.distance_miles = _telemetry.distance_km * csafe_codec::KMH_TO_MPH;
        _telemetry.calories = (uint16_t)lroundf(_accumCalories);
        _telemetry.cadence_spm = (_telemetry.speed_kmh > 0.5f)
            ? (uint16_t)(120.0f + _telemetry.speed_kmh * 5.0f) : 0;
    }

    _telemetry.last_packet_time_ms = now_ms;
}

bool TreadmillSimulator::setTargetSpeed(float speed_kmh, bool allowAutoStart) {
    if (!ftms_packet::isSpeedTargetValid(speed_kmh)) return false;

    if (speed_kmh <= 0.01f) {
        _telemetry.speed_kmh = 0.0f;
        _telemetry.speed_mph = 0.0f;
        _telemetry.cadence_spm = 0;
        _telemetry.state = CSAFE_STATE_IDLE;
        _telemetry.state_str = csafe_state_to_string(CSAFE_STATE_IDLE);
        _pausedSpeedKmh = 0.0f;
        _presetSpeedKmh = 0.0f;
        return true;
    }

    const bool isRunning = (_telemetry.state == CSAFE_STATE_IN_USE ||
                            _telemetry.state == CSAFE_STATE_MANUAL);
    if (!isRunning && !allowAutoStart) {
        // Cumplimiento FTMS v1.0 / Kinni: Set Speed en reposo o tras Stop NO arranca el tapiz
        // sin un comando Start/Resume explicito (solo guarda la velocidad pre-seleccionada).
        _presetSpeedKmh = speed_kmh;
        return true;
    }

    _telemetry.speed_kmh = speed_kmh;
    _telemetry.speed_mph = speed_kmh * csafe_codec::KMH_TO_MPH;
    _telemetry.state = CSAFE_STATE_IN_USE;
    _telemetry.state_str = csafe_state_to_string(CSAFE_STATE_IN_USE);
    return true;
}

bool TreadmillSimulator::setTargetIncline(float incline_pct) {
    if (!ftms_packet::isInclineTargetValid(incline_pct)) return false;
    _telemetry.incline_percent = incline_pct;
    return true;
}

bool TreadmillSimulator::setHeartRate(uint8_t bpm) {
    _telemetry.heart_rate_bpm = bpm;
    return true;
}

bool TreadmillSimulator::startOrResume() {
    if (_telemetry.state == CSAFE_STATE_IN_USE && _telemetry.speed_kmh >= ftms_packet::SPEED_MIN_KMH) {
        // Ya en marcha: aceptar Start redundante sin alterar velocidad actual
        return true;
    }

    float targetSpeed = 3.0f;
    if (_telemetry.state == CSAFE_STATE_PAUSE && _pausedSpeedKmh >= ftms_packet::SPEED_MIN_KMH) {
        targetSpeed = _pausedSpeedKmh;
    } else if (_presetSpeedKmh >= ftms_packet::SPEED_MIN_KMH) {
        targetSpeed = _presetSpeedKmh;
    } else if (_telemetry.speed_kmh >= ftms_packet::SPEED_MIN_KMH) {
        targetSpeed = _telemetry.speed_kmh;
    }

    _telemetry.state = CSAFE_STATE_IN_USE;
    _telemetry.state_str = csafe_state_to_string(CSAFE_STATE_IN_USE);
    _telemetry.speed_kmh = targetSpeed;
    _telemetry.speed_mph = targetSpeed * csafe_codec::KMH_TO_MPH;
    _pausedSpeedKmh = 0.0f;
    _presetSpeedKmh = 0.0f;
    return true;
}

bool TreadmillSimulator::pause() {
    if (_telemetry.speed_kmh >= ftms_packet::SPEED_MIN_KMH) {
        _pausedSpeedKmh = _telemetry.speed_kmh;
    }
    _telemetry.state = CSAFE_STATE_PAUSE;
    _telemetry.state_str = csafe_state_to_string(CSAFE_STATE_PAUSE);
    _telemetry.speed_kmh = 0.0f;
    _telemetry.speed_mph = 0.0f;
    _telemetry.cadence_spm = 0;
    return true;
}

bool TreadmillSimulator::stop() {
    _telemetry.state = CSAFE_STATE_IDLE;
    _telemetry.state_str = csafe_state_to_string(CSAFE_STATE_IDLE);
    _telemetry.speed_kmh = 0.0f;
    _telemetry.speed_mph = 0.0f;
    _telemetry.cadence_spm = 0;
    _pausedSpeedKmh = 0.0f;
    _presetSpeedKmh = 0.0f;
    // Reiniciar acumuladores de sesion preservando inclinacion fisica
    _accumDistanceM = 0.0f;
    _accumTimeSec = 0.0f;
    _accumCalories = 0.0f;
    _telemetry.distance_meters = 0;
    _telemetry.distance_km = 0.0f;
    _telemetry.distance_miles = 0.0f;
    _telemetry.total_time_seconds = 0;
    _telemetry.time_hours = 0;
    _telemetry.time_minutes = 0;
    _telemetry.time_seconds = 0;
    _telemetry.calories = 0;
    return true;
}

bool TreadmillSimulator::reset() {
    uint8_t hr = _telemetry.heart_rate_bpm;
    csafe_codec::initTelemetry(_telemetry);
    _telemetry.is_simulated = true;
    _telemetry.is_connected = true;
    _telemetry.state = CSAFE_STATE_IDLE;
    _telemetry.state_str = csafe_state_to_string(CSAFE_STATE_IDLE);
    _telemetry.heart_rate_bpm = hr;
    _accumDistanceM = 0.0f;
    _accumTimeSec = 0.0f;
    _accumCalories = 0.0f;
    _pausedSpeedKmh = 0.0f;
    _presetSpeedKmh = 0.0f;
    return true;
}
