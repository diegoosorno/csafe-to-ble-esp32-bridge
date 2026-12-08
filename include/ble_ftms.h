#pragma once

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include "csafe_protocol.h"
#include "ftms_packet.h"
#include "rsc_packet.h"
#include "bridge_commands.h"

#ifndef FIRMWARE_VERSION
#define FIRMWARE_VERSION "3.0.0-PIO-NIMBLE"
#endif

/**
 * @class BLE_FTMS_Server
 * @brief Servidor BLE FTMS v1.0 sobre NimBLE-Arduino 2.x.
 *        - Anuncia UUID 0x1826 + Service Data (Machine Type = Treadmill 0x0001) + Appearance.
 *        - Encola comandos del Control Point (0x2AD9) en una cola FreeRTOS sin bloquear
 *          el stack BLE ni acceder a UART2 desde Core 0.
 */
class BLE_FTMS_Server : public NimBLEServerCallbacks, public NimBLECharacteristicCallbacks {
public:
    BLE_FTMS_Server();
    ~BLE_FTMS_Server();

    void begin(QueueHandle_t cmdQueue, const char* deviceName = "LifeFitness-CLST",
               bool controlEnabled = false);

    void notifyTreadmillData(const TreadmillTelemetry_t& telem);
    void notifyStatus(uint8_t statusCode, const uint8_t* params = nullptr, size_t paramLen = 0);

    /**
     * @brief Completa una orden previamente encolada desde el Control Point,
     *        enviando la indicacion de resultado (0x2AD9) y notificacion de estado (0x2ADA).
     */
    void completeControlCommand(const BridgeCommand& cmd, bool success);

    bool isClientConnected() const { return _connectedCount > 0; }
    uint8_t getConnectedCount() const { return _connectedCount; }
    bool isControlEnabled() const { return _controlEnabled; }
    bool isControlGranted() const { return _controlGranted; }
    bool isRscEnabled() const { return _pRscService != nullptr; }
    void setStrictControlCheck(bool strict) { _strictControlCheck = strict; }
    void setAdvertisingPaused(bool paused);

private:
    NimBLEServer*         _pServer;
    NimBLEService*        _pFtmsService;
    NimBLEService*        _pRscService;
    NimBLEService*        _pDevInfoService;

    NimBLECharacteristic* _pFeatureChar;
    NimBLECharacteristic* _pTreadmillDataChar;
    NimBLECharacteristic* _pSpeedRangeChar;
    NimBLECharacteristic* _pInclineRangeChar;
    NimBLECharacteristic* _pControlPointChar;
    NimBLECharacteristic* _pStatusChar;

    // Servicio RSC (0x1814 - Running Speed and Cadence / Footpod)
    NimBLECharacteristic* _pRscMeasurementChar;
    NimBLECharacteristic* _pRscFeatureChar;
    NimBLECharacteristic* _pRscLocationChar;

    QueueHandle_t         _cmdQueue;
    volatile uint8_t      _connectedCount;
    volatile bool         _controlGranted;
    bool                  _controlEnabled;
    bool                  _strictControlCheck;
    bool                  _advertisingPaused;
    String                _deviceName;

    // Callbacks NimBLE-Arduino 2.x
    void onConnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo) override;
    void onDisconnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo, int reason) override;
    void onWrite(NimBLECharacteristic* pCharacteristic, NimBLEConnInfo& connInfo) override;

    void handleControlPointWrite(const uint8_t* data, size_t len);
    void sendControlPointResponse(uint8_t requestOpCode, uint8_t resultCode);
};
