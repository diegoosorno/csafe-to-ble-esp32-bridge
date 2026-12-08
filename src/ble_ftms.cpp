#include "ble_ftms.h"
#include "debug_log.h"
#include <string>

BLE_FTMS_Server::BLE_FTMS_Server()
    : _pServer(nullptr),
      _pFtmsService(nullptr),
      _pRscService(nullptr),
      _pDevInfoService(nullptr),
      _pFeatureChar(nullptr),
      _pTreadmillDataChar(nullptr),
      _pTrainingStatusChar(nullptr),
      _pSpeedRangeChar(nullptr),
      _pInclineRangeChar(nullptr),
      _pControlPointChar(nullptr),
      _pStatusChar(nullptr),
      _pRscMeasurementChar(nullptr),
      _pRscFeatureChar(nullptr),
      _pRscLocationChar(nullptr),
      _cmdQueue(nullptr),
      _connectedCount(0),
      _controlGranted(false),
      _controlMode(ftms_packet::FtmsControlMode::READ_ONLY),
      _strictControlCheck(true),
      _advertisingPaused(false),
      _lastTrainingStatus(FTMS_TRAIN_STATUS_IDLE),
      _wasMoving(false),
      _telemetryInitialized(false),
      _deviceName("LifeFitness-CLST") {
}

BLE_FTMS_Server::~BLE_FTMS_Server() {
}

void BLE_FTMS_Server::begin(QueueHandle_t cmdQueue, const char* deviceName,
                            ftms_packet::FtmsControlMode controlMode) {
    _cmdQueue = cmdQueue;
    _controlMode = controlMode;
    if (deviceName != nullptr && strlen(deviceName) > 0) {
        _deviceName = deviceName;
    }

    const char* modeLabel = "TELEMETRIA SOLO-LECTURA";
    if (_controlMode == ftms_packet::FtmsControlMode::INCLINE_ONLY) {
        modeLabel = "TELEMETRIA + INCLINACION AUTO (CLST)";
    } else if (_controlMode == ftms_packet::FtmsControlMode::FULL) {
        modeLabel = "CONTROL COMPLETO (VELOCIDAD + INCLINACION)";
    }

    DebugLog::printf("[BLE-FTMS] Inicializando NimBLE '%s' (Modo: %s)...",
                     _deviceName.c_str(), modeLabel);
    NimBLEDevice::init(_deviceName.c_str());
    NimBLEDevice::setPower(3); // +3 dBm: mejor coexistencia Wi-Fi/HTTP + BLE estable

    // 1. Crear servidor NimBLE
    _pServer = NimBLEDevice::createServer();
    _pServer->setCallbacks(this);
    _pServer->advertiseOnDisconnect(true);

    // =========================================================================
    // 2. Servicio FTMS (0x1826)
    // =========================================================================
    _pFtmsService = _pServer->createService(NimBLEUUID((uint16_t)FTMS_UUID16_SERVICE));

    // 2.1 Fitness Machine Feature (0x2ACC) - READ
    _pFeatureChar = _pFtmsService->createCharacteristic(
        NimBLEUUID((uint16_t)FTMS_UUID16_FEATURE),
        NIMBLE_PROPERTY::READ
    );
    uint8_t featureData[8];
    size_t featureLen = ftms_packet::buildFeaturePacket(featureData, sizeof(featureData), _controlMode);
    _pFeatureChar->setValue(featureData, featureLen);

    // 2.2 Treadmill Data (0x2ACD) - NOTIFY (NimBLE crea CCCD 0x2902 automaticamente)
    _pTreadmillDataChar = _pFtmsService->createCharacteristic(
        NimBLEUUID((uint16_t)FTMS_UUID16_TREADMILL_DATA),
        NIMBLE_PROPERTY::NOTIFY
    );

    // 2.3 Training Status (0x2AD3) - READ | NOTIFY (Bluetooth SIG FTMS v1.0 Sec. 4.10)
    _pTrainingStatusChar = _pFtmsService->createCharacteristic(
        NimBLEUUID((uint16_t)FTMS_UUID16_TRAINING_STATUS),
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY
    );
    uint8_t trainStatusInit[2];
    size_t trainStatusLen = ftms_packet::buildTrainingStatusPacket(
        FTMS_TRAIN_STATUS_IDLE, trainStatusInit, sizeof(trainStatusInit));
    _pTrainingStatusChar->setValue(trainStatusInit, trainStatusLen);
    _lastTrainingStatus = FTMS_TRAIN_STATUS_IDLE;

    // 2.4 Fitness Machine Status (0x2ADA) - NOTIFY
    _pStatusChar = _pFtmsService->createCharacteristic(
        NimBLEUUID((uint16_t)FTMS_UUID16_STATUS),
        NIMBLE_PROPERTY::NOTIFY
    );

    // 2.4 Rangos y Control Point (siempre presentes para compatibilidad con Kinni y cache GATT de Android;
    //     en modo solo-lectura 0x2ACC anuncia Target Settings=0 y SetSpeed/SetIncline responden NOT_SUPPORTED)
    _pSpeedRangeChar = _pFtmsService->createCharacteristic(
        NimBLEUUID((uint16_t)FTMS_UUID16_SPEED_RANGE),
        NIMBLE_PROPERTY::READ
    );
    uint8_t speedRangeData[6];
    size_t speedRangeLen = ftms_packet::buildSpeedRangePacket(speedRangeData, sizeof(speedRangeData));
    _pSpeedRangeChar->setValue(speedRangeData, speedRangeLen);

    _pInclineRangeChar = _pFtmsService->createCharacteristic(
        NimBLEUUID((uint16_t)FTMS_UUID16_INCLINE_RANGE),
        NIMBLE_PROPERTY::READ
    );
    uint8_t inclineRangeData[6];
    size_t inclineRangeLen = ftms_packet::buildInclineRangePacket(inclineRangeData, sizeof(inclineRangeData));
    _pInclineRangeChar->setValue(inclineRangeData, inclineRangeLen);

    _pControlPointChar = _pFtmsService->createCharacteristic(
        NimBLEUUID((uint16_t)FTMS_UUID16_CONTROL_POINT),
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::INDICATE
    );
    _pControlPointChar->setCallbacks(this);

    // =========================================================================
    // 3. Servicio RSC (0x1814 - Running Speed and Cadence / Footpod)
    // =========================================================================
    _pRscService = _pServer->createService(NimBLEUUID((uint16_t)RSC_UUID16_SERVICE));

    _pRscMeasurementChar = _pRscService->createCharacteristic(
        NimBLEUUID((uint16_t)RSC_UUID16_MEASUREMENT),
        NIMBLE_PROPERTY::NOTIFY
    );

    _pRscFeatureChar = _pRscService->createCharacteristic(
        NimBLEUUID((uint16_t)RSC_UUID16_FEATURE),
        NIMBLE_PROPERTY::READ
    );
    uint8_t rscFeatData[2];
    size_t rscFeatLen = rsc_packet::buildRscFeaturePacket(rscFeatData, sizeof(rscFeatData));
    _pRscFeatureChar->setValue(rscFeatData, rscFeatLen);

    _pRscLocationChar = _pRscService->createCharacteristic(
        NimBLEUUID((uint16_t)RSC_UUID16_SENSOR_LOCATION),
        NIMBLE_PROPERTY::READ
    );
    uint8_t rscLoc = rsc_packet::RSC_SENSOR_LOCATION_OTHER;
    _pRscLocationChar->setValue(&rscLoc, 1);

    // =========================================================================
    // 4. Servicio Device Information (0x180A)
    // =========================================================================
    _pDevInfoService = _pServer->createService(NimBLEUUID((uint16_t)DEVINFO_UUID16_SERVICE));

    _pDevInfoService->createCharacteristic(
        NimBLEUUID((uint16_t)DEVINFO_UUID16_MANUFACTURER),
        NIMBLE_PROPERTY::READ
    )->setValue("Life Fitness / ESP32 Bridge");

    _pDevInfoService->createCharacteristic(
        NimBLEUUID((uint16_t)DEVINFO_UUID16_MODEL),
        NIMBLE_PROPERTY::READ
    )->setValue("CLST-DMHXX-01");

    _pDevInfoService->createCharacteristic(
        NimBLEUUID((uint16_t)DEVINFO_UUID16_FIRMWARE),
        NIMBLE_PROPERTY::READ
    )->setValue(FIRMWARE_VERSION);

    _pServer->start();

    // =========================================================================
    // 4. Advertising BLE conforme a Bluetooth SIG FTMS v1.0
    //    - ADV Packet (<= 31B): Flags + UUID 0x1826 + Service Data 0x1826 (Treadmill) + Appearance
    //    - Scan Response (<= 31B): Complete Local Name
    // =========================================================================
    NimBLEAdvertising* pAdvertising = NimBLEDevice::getAdvertising();

    NimBLEAdvertisementData advData;
    advData.setFlags(0x06); // LE General Discoverable | BR/EDR Not Supported
    // Anuncia FTMS (0x1826) + RSC (0x1814) en 6 bytes (total ADV = 20B <= 31B)
    advData.setCompleteServices16({
        NimBLEUUID((uint16_t)FTMS_UUID16_SERVICE),
        NimBLEUUID((uint16_t)RSC_UUID16_SERVICE)
    });

    uint8_t svcData[3];
    size_t svcDataLen = ftms_packet::buildAdvertisingServiceData(svcData, sizeof(svcData));
    advData.setServiceData(
        NimBLEUUID((uint16_t)FTMS_UUID16_SERVICE),
        std::string(reinterpret_cast<const char*>(svcData), svcDataLen)
    );
    advData.setAppearance(FTMS_GAP_APPEARANCE_RUNNING);

    NimBLEAdvertisementData scanRespData;
    scanRespData.setName(_deviceName.c_str());

    pAdvertising->setAdvertisementData(advData);
    pAdvertising->setScanResponseData(scanRespData);
    pAdvertising->enableScanResponse(true);
    // Intervalo 100-150 ms (unidades de 0.625 ms) para evitar saturar la radio 2.4 GHz del Wi-Fi
    pAdvertising->setMinInterval(160);
    pAdvertising->setMaxInterval(240);
    pAdvertising->start();

    DebugLog::println("[BLE-FTMS] NimBLE activo: FTMS (0x1826) + RSC Footpod (0x1814) + DevInfo (0x180A).");
}

void BLE_FTMS_Server::onConnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo) {
    _connectedCount = (uint8_t)pServer->getConnectedCount();
    _controlGranted = false;
    DebugLog::printf("[BLE-FTMS] >>> Cliente BLE conectado (%u/%u): %s",
                     (unsigned int)_connectedCount,
                     (unsigned int)CONFIG_BT_NIMBLE_MAX_CONNECTIONS,
                     connInfo.getAddress().toString().c_str());

    // Mantener advertising activo para permitir hasta 2 clientes simultaneos (ej. tablet + reloj)
    if (!_advertisingPaused && _connectedCount < CONFIG_BT_NIMBLE_MAX_CONNECTIONS) {
        NimBLEDevice::startAdvertising();
    }
}

void BLE_FTMS_Server::onDisconnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo, int reason) {
    _connectedCount = (uint8_t)pServer->getConnectedCount();
    if (_connectedCount == 0) {
        _controlGranted = false;
    }
    DebugLog::printf("[BLE-FTMS] <<< Cliente desconectado (activos=%u, reason=%d).",
                     (unsigned int)_connectedCount, reason);
    if (!_advertisingPaused) {
        NimBLEDevice::startAdvertising();
    }
}

void BLE_FTMS_Server::setAdvertisingPaused(bool paused) {
    _advertisingPaused = paused;
    NimBLEAdvertising* pAdv = NimBLEDevice::getAdvertising();
    if (pAdv == nullptr) return;
    if (paused) {
        pAdv->stop();
        DebugLog::println("[BLE-FTMS] Advertising BLE pausado para priorizar OTA.");
    } else if (_connectedCount < CONFIG_BT_NIMBLE_MAX_CONNECTIONS) {
        pAdv->start();
        DebugLog::println("[BLE-FTMS] Advertising BLE reanudado.");
    }
}

void BLE_FTMS_Server::updateTrainingStatus(uint8_t statusCode, bool forceNotify) {
    if (_pTrainingStatusChar == nullptr) return;
    if (!forceNotify && statusCode == _lastTrainingStatus) return;

    _lastTrainingStatus = statusCode;
    uint8_t pkt[2];
    size_t len = ftms_packet::buildTrainingStatusPacket(statusCode, pkt, sizeof(pkt));
    if (len > 0) {
        _pTrainingStatusChar->setValue(pkt, len);
        if (_connectedCount > 0) {
            _pTrainingStatusChar->notify();
        }
    }
}

void BLE_FTMS_Server::syncTelemetryState(const TreadmillTelemetry_t& telem, bool suppressMotionStatus) {
    const bool isMoving = ftms_packet::isTreadmillMoving(telem);
    const uint8_t trainStatus = ftms_packet::deriveTrainingStatus(telem);

    updateTrainingStatus(trainStatus, false);

    if (!_telemetryInitialized) {
        _wasMoving = isMoving;
        _telemetryInitialized = true;
        return;
    }

    if (!suppressMotionStatus && _connectedCount > 0) {
        if (!_wasMoving && isMoving) {
            notifyStatus(FTMS_STATUS_STARTED_OR_RESUMED);
        } else if (_wasMoving && !isMoving) {
            uint8_t stopParam = (telem.state == CSAFE_STATE_PAUSE) ? 0x02 : 0x01;
            notifyStatus(FTMS_STATUS_STOPPED_OR_PAUSED, &stopParam, 1);
        }
    }

    _wasMoving = isMoving;
}

void BLE_FTMS_Server::notifyTreadmillData(const TreadmillTelemetry_t& telem) {
    // Mantener 0x2AD3 (Training Status) actualizado incluso sin clientes conectados
    // para que cualquier lectura inicial (Stage 2.5 Kinni) refleje el estado real.
    syncTelemetryState(telem, false);

    if (_connectedCount == 0) return;

    if (_pTreadmillDataChar != nullptr) {
        uint8_t packet[ftms_packet::TREADMILL_DATA_LEN];
        size_t len = ftms_packet::buildTreadmillDataPacket(telem, packet, sizeof(packet));
        if (len > 0) {
            _pTreadmillDataChar->setValue(packet, len);
            _pTreadmillDataChar->notify();
        }
    }

    if (_pRscMeasurementChar != nullptr) {
        uint8_t rscPkt[rsc_packet::RSC_MEASUREMENT_LEN];
        size_t rscLen = rsc_packet::buildRscMeasurementPacket(telem, rscPkt, sizeof(rscPkt));
        if (rscLen > 0) {
            _pRscMeasurementChar->setValue(rscPkt, rscLen);
            _pRscMeasurementChar->notify();
        }
    }
}

void BLE_FTMS_Server::notifyStatus(uint8_t statusCode, const uint8_t* params, size_t paramLen) {
    if (_connectedCount == 0 || _pStatusChar == nullptr) return;

    uint8_t buf[8];
    buf[0] = statusCode;
    size_t totalLen = 1;

    if (params != nullptr && paramLen > 0) {
        for (size_t i = 0; i < paramLen && totalLen < sizeof(buf); ++i) {
            buf[totalLen++] = params[i];
        }
    }

    _pStatusChar->setValue(buf, totalLen);
    _pStatusChar->notify();
}

void BLE_FTMS_Server::onWrite(NimBLECharacteristic* pCharacteristic, NimBLEConnInfo& connInfo) {
    (void)connInfo;
    if (pCharacteristic == _pControlPointChar) {
        NimBLEAttValue value = pCharacteristic->getValue();
        if (value.size() > 0) {
            handleControlPointWrite(value.data(), value.size());
        }
    }
}

void BLE_FTMS_Server::sendControlPointResponse(uint8_t requestOpCode, uint8_t resultCode) {
    if (_pControlPointChar == nullptr || _connectedCount == 0) return;

    uint8_t response[3] = {
        FTMS_CP_OP_RESPONSE_CODE,
        requestOpCode,
        resultCode
    };

    _pControlPointChar->setValue(response, sizeof(response));
    _pControlPointChar->indicate();
}

void BLE_FTMS_Server::completeControlCommand(const BridgeCommand& cmd, bool success,
                                             const TreadmillTelemetry_t& currentTelem) {
    sendControlPointResponse(
        cmd.ftmsOpCode,
        success ? FTMS_CP_RES_SUCCESS : FTMS_CP_RES_OPERATION_FAILED
    );

    if (!success) return;

    // Breve separacion entre Indication (0x2AD9) y Status Notification (0x2ADA)
    // para que el stack BLE de Android/Kinni no pierda el evento de estado.
    vTaskDelay(pdMS_TO_TICKS(15));

    switch (cmd.type) {
        case BridgeCommandType::RESET:
            notifyStatus(FTMS_STATUS_RESET);
            break;
        case BridgeCommandType::SET_SPEED:
            notifyStatus(FTMS_STATUS_TARGET_SPEED_CHG, cmd.rawParam, cmd.rawParamLen);
            break;
        case BridgeCommandType::SET_INCLINE:
            notifyStatus(FTMS_STATUS_TARGET_INCLINE_CHG, cmd.rawParam, cmd.rawParamLen);
            break;
        case BridgeCommandType::START_RESUME:
            notifyStatus(FTMS_STATUS_STARTED_OR_RESUMED);
            break;
        case BridgeCommandType::STOP:
        case BridgeCommandType::PAUSE: {
            uint8_t stopParam = (cmd.type == BridgeCommandType::PAUSE) ? 0x02 : 0x01;
            notifyStatus(FTMS_STATUS_STOPPED_OR_PAUSED, &stopParam, 1);
            break;
        }
        default:
            break;
    }

    // Actualizar 0x2AD3 (Training Status) y marcar _wasMoving sin duplicar 0x2ADA
    syncTelemetryState(currentTelem, true);
}

void BLE_FTMS_Server::handleControlPointWrite(const uint8_t* data, size_t len) {
    if (data == nullptr || len == 0) return;

    uint8_t opCode = data[0];

    if (opCode == FTMS_CP_OP_REQUEST_CONTROL) {
        if (len != 1) {
            sendControlPointResponse(opCode, FTMS_CP_RES_INVALID_PARAMETER);
            return;
        }
        _controlGranted = true;
        sendControlPointResponse(opCode, FTMS_CP_RES_SUCCESS);
        return;
    }

    if (_strictControlCheck && !_controlGranted) {
        sendControlPointResponse(opCode, FTMS_CP_RES_CONTROL_NOT_PERM);
        return;
    }

    // En modo Telemetria Solo-Lectura (READ_ONLY), 0x2ACC declara Target Settings = 0
    // y todos los comandos de control responden honestamente OP_CODE_NOT_SUPPORTED (0x02).
    if (_controlMode == ftms_packet::FtmsControlMode::READ_ONLY) {
        sendControlPointResponse(opCode, FTMS_CP_RES_NOT_SUPPORTED);
        return;
    }

    // En modo INCLINE_ONLY (verificado en Life Fitness CLST IN_USE 0x05):
    // solo se acepta SET_TARGET_INCLINE (0x03). Velocidad, Start, Stop, Pause y Reset
    // responden NOT_SUPPORTED para evitar timeouts CSAFE y no sacar la sesion de IN_USE.
    if (_controlMode == ftms_packet::FtmsControlMode::INCLINE_ONLY &&
        opCode != FTMS_CP_OP_SET_TARGET_INCLINE) {
        sendControlPointResponse(opCode, FTMS_CP_RES_NOT_SUPPORTED);
        return;
    }

    if (_cmdQueue == nullptr) {
        sendControlPointResponse(opCode, FTMS_CP_RES_OPERATION_FAILED);
        return;
    }

    BridgeCommand cmd = {};
    cmd.ftmsOpCode = opCode;

    switch (opCode) {
        case FTMS_CP_OP_RESET:
            if (len != 1) {
                sendControlPointResponse(opCode, FTMS_CP_RES_INVALID_PARAMETER);
                return;
            }
            cmd.type = BridgeCommandType::RESET;
            break;

        case FTMS_CP_OP_SET_TARGET_SPEED: {
            if (len != 3) {
                sendControlPointResponse(opCode, FTMS_CP_RES_INVALID_PARAMETER);
                return;
            }
            uint16_t raw_speed = (uint16_t)data[1] | ((uint16_t)data[2] << 8);
            if (!ftms_packet::isSpeedRawValid(raw_speed)) {
                sendControlPointResponse(opCode, FTMS_CP_RES_INVALID_PARAMETER);
                return;
            }
            cmd.type = BridgeCommandType::SET_SPEED;
            cmd.value = (float)raw_speed / 100.0f;
            cmd.rawParam[0] = data[1];
            cmd.rawParam[1] = data[2];
            cmd.rawParamLen = 2;
            break;
        }

        case FTMS_CP_OP_SET_TARGET_INCLINE: {
            if (len != 3) {
                sendControlPointResponse(opCode, FTMS_CP_RES_INVALID_PARAMETER);
                return;
            }
            int16_t raw_incline = (int16_t)((uint16_t)data[1] | ((uint16_t)data[2] << 8));
            if (!ftms_packet::isInclineRawValid(raw_incline)) {
                sendControlPointResponse(opCode, FTMS_CP_RES_INVALID_PARAMETER);
                return;
            }
            cmd.type = BridgeCommandType::SET_INCLINE;
            cmd.value = (float)raw_incline / 10.0f;
            cmd.rawParam[0] = data[1];
            cmd.rawParam[1] = data[2];
            cmd.rawParamLen = 2;
            break;
        }

        case FTMS_CP_OP_START_OR_RESUME:
            if (len != 1) {
                sendControlPointResponse(opCode, FTMS_CP_RES_INVALID_PARAMETER);
                return;
            }
            cmd.type = BridgeCommandType::START_RESUME;
            break;

        case FTMS_CP_OP_STOP_OR_PAUSE: {
            if (len > 2) {
                sendControlPointResponse(opCode, FTMS_CP_RES_INVALID_PARAMETER);
                return;
            }
            uint8_t flag = (len == 2) ? data[1] : 0x01; // 0x01 = Stop, 0x02 = Pause
            if (flag != 0x01 && flag != 0x02) {
                sendControlPointResponse(opCode, FTMS_CP_RES_INVALID_PARAMETER);
                return;
            }
            cmd.type = (flag == 0x02) ? BridgeCommandType::PAUSE : BridgeCommandType::STOP;
            break;
        }

        default:
            sendControlPointResponse(opCode, FTMS_CP_RES_NOT_SUPPORTED);
            return;
    }

    // Encolar sin bloquear la tarea del stack BLE (Core 0)
    if (xQueueSend(_cmdQueue, &cmd, 0) != pdTRUE) {
        sendControlPointResponse(opCode, FTMS_CP_RES_OPERATION_FAILED);
    }
}
