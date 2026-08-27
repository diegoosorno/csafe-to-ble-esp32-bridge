#pragma once

#include <Arduino.h>
#include "csafe_protocol.h"

/**
 * @class CSAFEMaster
 * @brief Controlador Maestro para comunicación con equipos fitness bajo estándar CSAFE
 *        sobre enlace serial RS-232 a través del microcontrolador ESP32.
 */
class CSAFEMaster {
public:
    CSAFEMaster();
    ~CSAFEMaster();

    /**
     * @brief Inicializa el puerto UART de hardware y configura pines.
     * @param serial_port Puntero a la instancia de HardwareSerial (ej. &Serial2)
     * @param rx_pin Pin GPIO de recepción (por defecto 16)
     * @param tx_pin Pin GPIO de transmisión (por defecto 17)
     * @param baud Velocidad en baudios (estándar 9600)
     */
    void begin(HardwareSerial* serial_port = &Serial2, int rx_pin = 16, int tx_pin = 17, unsigned long baud = 9600);

    /**
     * @brief Envía comando GETSTATUS y actualiza el estado de conexión.
     * @return true si la caminadora respondió correctamente.
     */
    bool ping();

    /**
     * @brief Envía secuencia de reinicio de la máquina de estados CSAFE.
     */
    bool reset();

    /**
     * @brief Pone la caminadora en estado IDLE.
     */
    bool goIdle();

    /**
     * @brief Pone la caminadora en estado IN_USE (activa sesión).
     */
    bool goInUse();

    /**
     * @brief Realiza un sondeo (polling) completo de todas las métricas de la caminadora
     *        en una sola trama eficiente concatenada.
     * @return true si se recibieron y procesaron los datos exitosamente.
     */
    bool pollAllMetrics();

    // =========================================================================
    // Consultas individuales
    // =========================================================================
    bool queryStatus();
    bool querySpeed();
    bool queryIncline();
    bool queryDistance();
    bool queryTime();
    bool queryCalories();
    bool queryHeartRate();
    bool queryCadence();

    // =========================================================================
    // Comandos de Control (si la consola de la caminadora los admite en modo esclavo)
    // =========================================================================
    bool setTargetSpeed(float speed_kmh);
    bool setTargetIncline(float incline_percent);

    /**
     * @brief Obtiene la referencia a la estructura de telemetría actualizada.
     */
    const TreadmillTelemetry_t& getTelemetry() const { return _telemetry; }

    /**
     * @brief Imprime en el puerto serie especificado el estado y telemetría en formato legible.
     */
    void printTelemetry(Stream& out = Serial);

    /**
     * @brief Genera un string en formato JSON con la telemetría actual.
     */
    String getTelemetryJSON();

    // =========================================================================
    // Métodos de bajo nivel de trama y codificación (públicos para testing)
    // =========================================================================
    static uint8_t calculateChecksum(const uint8_t* buffer, size_t length);
    static size_t encodeFrame(const uint8_t* raw_payload, size_t raw_len, uint8_t* out_frame, size_t max_out_len);
    static bool decodeFrame(const uint8_t* in_frame, size_t in_len, uint8_t* out_payload, size_t* out_len);

private:
    HardwareSerial* _serial;
    int _rxPin;
    int _txPin;
    unsigned long _baud;
    
    TreadmillTelemetry_t _telemetry;
    
    static const size_t MAX_FRAME_SIZE = 128;
    static const size_t MAX_PAYLOAD_SIZE = 64;

    uint8_t _txRawBuffer[MAX_PAYLOAD_SIZE];
    uint8_t _txFrameBuffer[MAX_FRAME_SIZE];
    uint8_t _rxFrameBuffer[MAX_FRAME_SIZE];
    uint8_t _rxPayloadBuffer[MAX_PAYLOAD_SIZE];

    bool sendRawPayload(const uint8_t* payload, size_t len, uint32_t timeout_ms = 350);
    bool receiveFrame(uint8_t* out_frame, size_t* out_len, uint32_t timeout_ms);
    bool parsePayload(const uint8_t* payload, size_t length);
    void updateConnectionStatus(bool success);
};
