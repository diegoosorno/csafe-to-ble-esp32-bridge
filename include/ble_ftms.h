#pragma once

#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <functional>
#include "csafe_protocol.h"

// =============================================================================
// UUIDs Estándar Bluetooth SIG para Fitness Machine Service (FTMS)
// =============================================================================
#define BLE_UUID_FTMS_SERVICE           "00001826-0000-1000-8000-00805F9B34FB" // Service: Fitness Machine
#define BLE_UUID_FTMS_FEATURE           "00002ACC-0000-1000-8000-00805F9B34FB" // Characteristic: Feature
#define BLE_UUID_FTMS_TREADMILL_DATA    "00002ACD-0000-1000-8000-00805F9B34FB" // Characteristic: Treadmill Data
#define BLE_UUID_FTMS_SPEED_RANGE       "00002AD4-0000-1000-8000-00805F9B34FB" // Characteristic: Supported Speed Range
#define BLE_UUID_FTMS_INCLINE_RANGE     "00002AD5-0000-1000-8000-00805F9B34FB" // Characteristic: Supported Inclination Range
#define BLE_UUID_FTMS_CONTROL_POINT     "00002AD9-0000-1000-8000-00805F9B34FB" // Characteristic: Control Point
#define BLE_UUID_FTMS_STATUS            "00002ADA-0000-1000-8000-00805F9B34FB" // Characteristic: Status

// UUIDs Servicio Device Information
#define BLE_UUID_DEVINFO_SERVICE        "0000180A-0000-1000-8000-00805F9B34FB"
#define BLE_UUID_DEVINFO_MANUFACTURER   "00002A29-0000-1000-8000-00805F9B34FB"
#define BLE_UUID_DEVINFO_MODEL          "00002A24-0000-1000-8000-00805F9B34FB"
#define BLE_UUID_DEVINFO_FIRMWARE       "00002A26-0000-1000-8000-00805F9B34FB"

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

// Result Codes para respuesta del Control Point
#define FTMS_CP_RES_SUCCESS             0x01
#define FTMS_CP_RES_NOT_SUPPORTED       0x02
#define FTMS_CP_RES_INVALID_PARAMETER   0x03
#define FTMS_CP_RES_OPERATION_FAILED    0x04
#define FTMS_CP_RES_CONTROL_NOT_PERM    0x05

// =============================================================================
// Opcodes del Fitness Machine Status (0x2ADA)
// =============================================================================
#define FTMS_STATUS_RESET               0x01
#define FTMS_STATUS_STOPPED_BY_USER     0x02
#define FTMS_STATUS_SPEED_CHANGED       0x03
#define FTMS_STATUS_INCLINE_CHANGED     0x04

// =============================================================================
// Callbacks para comandos recibidos desde la App (Zwift / Kinomap)
// =============================================================================
typedef std::function<bool(float speed_kmh)> FTMS_SetSpeedCallback;
typedef std::function<bool(float incline_pct)> FTMS_SetInclineCallback;
typedef std::function<bool()> FTMS_StartResumeCallback;
typedef std::function<bool(bool pause)> FTMS_StopPauseCallback;
typedef std::function<bool()> FTMS_ResetCallback;

/**
 * @class BLE_FTMS_Server
 * @brief Servidor BLE que implementa el servicio FTMS (Fitness Machine Service)
 *        para convertir el ESP32 en un puente inalámbrico estándar hacia Zwift, etc.
 */
class BLE_FTMS_Server : public BLEServerCallbacks, public BLECharacteristicCallbacks {
public:
    BLE_FTMS_Server();
    ~BLE_FTMS_Server();

    /**
     * @brief Inicializa el stack BLE, servicios GATT, características y publicidad.
     * @param deviceName Nombre anunciado por Bluetooth (ej: "LifeFitness-CLST")
     */
    void begin(const char* deviceName = "LifeFitness-CLST");

    /**
     * @brief Notifica a los clientes BLE conectados el paquete de telemetría de caminadora (0x2ACD).
     */
    void notifyTreadmillData(const TreadmillTelemetry_t& telem);

    /**
     * @brief Notifica un cambio de estado en la característica FTMS Status (0x2ADA).
     */
    void notifyStatus(uint8_t statusCode, const uint8_t* params = nullptr, size_t paramLen = 0);

    /**
     * @brief Comprueba si hay una app móvil o PC conectada por Bluetooth.
     */
    bool isClientConnected() const { return _clientConnected; }

    // Registro de callbacks de control bidireccional
    void onSetSpeed(FTMS_SetSpeedCallback cb) { _onSetSpeed = cb; }
    void onSetIncline(FTMS_SetInclineCallback cb) { _onSetIncline = cb; }
    void onStartResume(FTMS_StartResumeCallback cb) { _onStartResume = cb; }
    void onStopPause(FTMS_StopPauseCallback cb) { _onStopPause = cb; }
    void onReset(FTMS_ResetCallback cb) { _onReset = cb; }

    // Métodos estáticos de empaquetado para testing
    static size_t buildTreadmillDataPacket(const TreadmillTelemetry_t& telem, uint8_t* outBuf, size_t maxLen);

private:
    BLEServer* _pServer;
    BLEService* _pFtmsService;
    BLEService* _pDevInfoService;

    BLECharacteristic* _pFeatureChar;
    BLECharacteristic* _pTreadmillDataChar;
    BLECharacteristic* _pSpeedRangeChar;
    BLECharacteristic* _pInclineRangeChar;
    BLECharacteristic* _pControlPointChar;
    BLECharacteristic* _pStatusChar;

    bool _clientConnected;
    bool _controlGranted;
    String _deviceName;

    FTMS_SetSpeedCallback _onSetSpeed;
    FTMS_SetInclineCallback _onSetIncline;
    FTMS_StartResumeCallback _onStartResume;
    FTMS_StopPauseCallback _onStopPause;
    FTMS_ResetCallback _onReset;

    // Callbacks internos BLE
    void onConnect(BLEServer* pServer) override;
    void onDisconnect(BLEServer* pServer) override;
    void onWrite(BLECharacteristic* pCharacteristic) override;

    void handleControlPointWrite(const uint8_t* data, size_t len);
    void sendControlPointResponse(uint8_t requestOpCode, uint8_t resultCode);
};
