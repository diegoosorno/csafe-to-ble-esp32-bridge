#pragma once

#include <Arduino.h>
#include "csafe_protocol.h"
#include "csafe_codec.h"

/**
 * @class CSAFEMaster
 * @brief Controlador Maestro CSAFE sobre UART2 (RS-232 via MAX3232) para ESP32.
 *        Delega toda la codificacion/decodificacion al modulo portable csafe_codec.
 */
class CSAFEMaster {
public:
    CSAFEMaster();
    ~CSAFEMaster();

    void begin(HardwareSerial* serial_port = &Serial2,
               int rx_pin = 16, int tx_pin = 17, unsigned long baud = 9600);

    // Control de diagnostico en vivo
    void setDebugHex(bool enabled) { _debugHex = enabled; }
    bool isDebugHexEnabled() const { return _debugHex; }
    void probeConsole();
    bool sendCustomPayload(const uint8_t* payload, size_t len, uint32_t timeout_ms = 350);

    // Monitoreo de timeout de conexion (llamar periodicamente en loop)
    void checkConnectionTimeout(uint32_t timeout_ms = 5000);

    // Comandos de estado CSAFE
    bool ping();
    bool reset();
    bool goIdle();
    bool goReady();
    bool goHaveId();
    bool goInUse();
    bool goFinished();
    bool stopBelt();

    // Sondeo de metricas e informacion de hardware
    bool pollAllMetrics();
    bool queryHardwareInfo();
    bool queryOdometer();
    bool queryStatus();
    bool querySpeed();
    bool queryIncline();
    bool queryDistance();
    bool queryTime();
    bool queryCalories();
    bool queryHeartRate();
    bool queryCadence();
    bool queryPower();

    // Comandos de control y perfil de usuario
    bool setTargetSpeed(float speed_kmh);
    bool setTargetIncline(float incline_percent);
    bool setUserInfo(uint16_t weight_kg, uint8_t age, uint8_t gender = 1);
    void setUserProfile(uint16_t weight_kg, uint8_t age, uint8_t gender = 1);
    uint16_t getUserWeightKg() const { return _userWeightKg; }
    uint8_t  getUserAge() const { return _userAge; }
    uint8_t  getUserGender() const { return _userGender; }

    const TreadmillTelemetry_t& getTelemetry() const { return _telemetry; }
    const TreadmillHardwareInfo_t& getHardwareInfo() const { return _hwInfo; }

    static void printTelemetry(const TreadmillTelemetry_t& telem, Stream& out = Serial);
    static String telemetryToJSON(const TreadmillTelemetry_t& telem);

    void printTelemetry(Stream& out = Serial) const { printTelemetry(_telemetry, out); }
    String getTelemetryJSON() const { return telemetryToJSON(_telemetry); }

private:
    HardwareSerial* _serial;
    int _rxPin;
    int _txPin;
    unsigned long _baud;
    bool _debugHex;

    TreadmillTelemetry_t    _telemetry;
    TreadmillHardwareInfo_t _hwInfo;

    // Perfil de usuario por defecto enviado en SETUSERINFO (0x2B) durante goInUse()
    uint16_t _userWeightKg;
    uint8_t  _userAge;
    uint8_t  _userGender;

    // Interpolacion suave de distancia metro-a-metro sincronizada con saltos de 10 m de CSAFE
    float    _smoothDistanceMeters;
    uint32_t _lastRawDistanceMeters;
    uint32_t _lastDistanceUpdateMs;
    void     updateSmoothDistance(uint32_t now_ms);

    static const size_t MAX_FRAME_SIZE = 128;
    static const size_t MAX_PAYLOAD_SIZE = 64;

    uint8_t _txFrameBuffer[MAX_FRAME_SIZE];
    uint8_t _rxFrameBuffer[MAX_FRAME_SIZE];
    uint8_t _rxPayloadBuffer[MAX_PAYLOAD_SIZE];

    bool sendRawPayload(const uint8_t* payload, size_t len, uint32_t timeout_ms = 350);
    bool receiveFrame(uint8_t* out_frame, size_t* out_len, uint32_t timeout_ms);
    void logHexFrame(const char* dir, const uint8_t* buf, size_t len);
};
