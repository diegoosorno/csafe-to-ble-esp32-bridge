#include "ble_ftms.h"

BLE_FTMS_Server::BLE_FTMS_Server()
    : _pServer(nullptr),
      _pFtmsService(nullptr),
      _pDevInfoService(nullptr),
      _pFeatureChar(nullptr),
      _pTreadmillDataChar(nullptr),
      _pSpeedRangeChar(nullptr),
      _pInclineRangeChar(nullptr),
      _pControlPointChar(nullptr),
      _pStatusChar(nullptr),
      _clientConnected(false),
      _controlGranted(false),
      _deviceName("LifeFitness-CLST"),
      _onSetSpeed(nullptr),
      _onSetIncline(nullptr),
      _onStartResume(nullptr),
      _onStopPause(nullptr),
      _onReset(nullptr) {
}

BLE_FTMS_Server::~BLE_FTMS_Server() {
}

void BLE_FTMS_Server::begin(const char* deviceName) {
    if (deviceName != nullptr && strlen(deviceName) > 0) {
        _deviceName = deviceName;
    }

    Serial.printf("[BLE-FTMS] Inicializando servidor BLE con nombre: '%s'...\n", _deviceName.c_str());
    BLEDevice::init(_deviceName.c_str());

    // 1. Crear Servidor BLE
    _pServer = BLEDevice::createServer();
    _pServer->setCallbacks(this);

    // =========================================================================
    // 2. Crear Servicio FTMS (0x1826)
    // =========================================================================
    _pFtmsService = _pServer->createService(BLE_UUID_FTMS_SERVICE);

    // 2.1 Característica: Fitness Machine Feature (0x2ACC) - READ
    _pFeatureChar = _pFtmsService->createCharacteristic(
        BLE_UUID_FTMS_FEATURE,
        BLECharacteristic::PROPERTY_READ
    );
    // Declaración de Features: Cadence, Total Dist, Inclination, Calories, HeartRate, ElapsedTime, Power (0x0000560E)
    // Target Setting Features: Speed Target (bit 0), Inclination Target (bit 1) -> (0x00000003)
    uint8_t featureData[8] = {
        0x0E, 0x56, 0x00, 0x00,  // Machine Features (uint32 Little-Endian)
        0x03, 0x00, 0x00, 0x00   // Target Setting Features (uint32 Little-Endian)
    };
    _pFeatureChar->setValue(featureData, sizeof(featureData));

    // 2.2 Característica: Supported Speed Range (0x2AD4) - READ (6 bytes)
    // Min Speed: 0.80 km/h (80), Max Speed: 20.00 km/h (2000), Min Step: 0.10 km/h (10)
    _pSpeedRangeChar = _pFtmsService->createCharacteristic(
        BLE_UUID_FTMS_SPEED_RANGE,
        BLECharacteristic::PROPERTY_READ
    );
    uint8_t speedRangeData[6] = {
        0x50, 0x00,  // Min: 80 (0.80 km/h)
        0xD0, 0x07,  // Max: 2000 (20.00 km/h)
        0x0A, 0x00   // Step: 10 (0.10 km/h)
    };
    _pSpeedRangeChar->setValue(speedRangeData, sizeof(speedRangeData));

    // 2.3 Característica: Supported Inclination Range (0x2AD5) - READ (6 bytes)
    // Min Incline: 0.0 % (0), Max Incline: 15.0 % (150), Min Step: 0.5 % (5)
    _pInclineRangeChar = _pFtmsService->createCharacteristic(
        BLE_UUID_FTMS_INCLINE_RANGE,
        BLECharacteristic::PROPERTY_READ
    );
    uint8_t inclineRangeData[6] = {
        0x00, 0x00,  // Min: 0 (0.0 %)
        0x96, 0x00,  // Max: 150 (15.0 %)
        0x05, 0x00   // Step: 5 (0.5 %)
    };
    _pInclineRangeChar->setValue(inclineRangeData, sizeof(inclineRangeData));

    // 2.4 Característica: Treadmill Data (0x2ACD) - NOTIFY
    _pTreadmillDataChar = _pFtmsService->createCharacteristic(
        BLE_UUID_FTMS_TREADMILL_DATA,
        BLECharacteristic::PROPERTY_NOTIFY
    );
    _pTreadmillDataChar->addDescriptor(new BLE2902());

    // 2.5 Característica: Fitness Machine Control Point (0x2AD9) - WRITE | INDICATE
    _pControlPointChar = _pFtmsService->createCharacteristic(
        BLE_UUID_FTMS_CONTROL_POINT,
        BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_INDICATE
    );
    _pControlPointChar->addDescriptor(new BLE2902());
    _pControlPointChar->setCallbacks(this);

    // 2.6 Característica: Fitness Machine Status (0x2ADA) - NOTIFY
    _pStatusChar = _pFtmsService->createCharacteristic(
        BLE_UUID_FTMS_STATUS,
        BLECharacteristic::PROPERTY_NOTIFY
    );
    _pStatusChar->addDescriptor(new BLE2902());

    _pFtmsService->start();

    // =========================================================================
    // 3. Crear Servicio Device Information (0x180A)
    // =========================================================================
    _pDevInfoService = _pServer->createService(BLE_UUID_DEVINFO_SERVICE);

    BLECharacteristic* pManufChar = _pDevInfoService->createCharacteristic(
        BLE_UUID_DEVINFO_MANUFACTURER,
        BLECharacteristic::PROPERTY_READ
    );
    pManufChar->setValue("Life Fitness / ESP32 Bridge");

    BLECharacteristic* pModelChar = _pDevInfoService->createCharacteristic(
        BLE_UUID_DEVINFO_MODEL,
        BLECharacteristic::PROPERTY_READ
    );
    pModelChar->setValue("CLST-DMHXX-01");

    BLECharacteristic* pFwChar = _pDevInfoService->createCharacteristic(
        BLE_UUID_DEVINFO_FIRMWARE,
        BLECharacteristic::PROPERTY_READ
    );
    pFwChar->setValue("2.1.0-CSAFE-FTMS");

    _pDevInfoService->start();

    // =========================================================================
    // 4. Iniciar Publicidad BLE (Advertising)
    // =========================================================================
    BLEAdvertising* pAdvertising = BLEDevice::getAdvertising();
    pAdvertising->addServiceUUID(BLE_UUID_FTMS_SERVICE);
    pAdvertising->setScanResponse(true);
    pAdvertising->setMinPreferred(0x06); // Parámetros rápidos de conexión para iOS/Android
    pAdvertising->setMinPreferred(0x12);

    BLEDevice::startAdvertising();
    Serial.println("[BLE-FTMS] Publicidad BLE FTMS activa con Rangos de Velocidad/Inclinación declarados.");
}

void BLE_FTMS_Server::onConnect(BLEServer* pServer) {
    _clientConnected = true;
    _controlGranted = false;
    Serial.println("\n[BLE-FTMS] >>> ¡Cliente BLE Conectado! (Zwift / Kinni / App de Fitness)");
}

void BLE_FTMS_Server::onDisconnect(BLEServer* pServer) {
    _clientConnected = false;
    _controlGranted = false;
    Serial.println("\n[BLE-FTMS] <<< Cliente BLE Desconectado. Reiniciando publicidad...");
    _pServer->getAdvertising()->start();
}

size_t BLE_FTMS_Server::buildTreadmillDataPacket(const TreadmillTelemetry_t& telem, uint8_t* outBuf, size_t maxLen) {
    if (outBuf == nullptr || maxLen < 20) return 0;

    size_t idx = 0;

    // 1. Bitmask de Flags (uint16_t Little-Endian): 0x058C (19 bytes total, no se trunca en ATT MTU 20B)
    // Bit 0: More data = 0 (Instantaneous Speed presente)
    // Bit 2: Total Distance presente = 1 (0x0004) -> 3 bytes
    // Bit 3: Inclination & Ramp presente = 1 (0x0008) -> 4 bytes
    // Bit 7: Expended Energy presente = 1 (0x0080) -> 5 bytes
    // Bit 8: Heart Rate presente = 1 (0x0100) -> 1 byte
    // Bit 10: Elapsed Time presente = 1 (0x0400) -> 2 bytes
    uint16_t flags = 0x058C;
    outBuf[idx++] = (uint8_t)(flags & 0xFF);
    outBuf[idx++] = (uint8_t)((flags >> 8) & 0xFF);

    // 2. Instantaneous Speed (uint16_t, unidades: 0.01 km/h)
    // Si la caminadora está en reposo o no está en uso/manual, forzar velocidad a 0.00 km/h
    float effective_speed = (telem.state == CSAFE_STATE_IN_USE || telem.state == CSAFE_STATE_MANUAL) ? telem.speed_kmh : 0.0f;
    uint16_t speed_raw = (uint16_t)(effective_speed * 100.0f);
    outBuf[idx++] = (uint8_t)(speed_raw & 0xFF);
    outBuf[idx++] = (uint8_t)((speed_raw >> 8) & 0xFF);

    // 3. Total Distance (uint24_t, 3 bytes, unidades: 1 metro)
    uint32_t dist_m = telem.distance_meters;
    outBuf[idx++] = (uint8_t)(dist_m & 0xFF);
    outBuf[idx++] = (uint8_t)((dist_m >> 8) & 0xFF);
    outBuf[idx++] = (uint8_t)((dist_m >> 16) & 0xFF);

    // 4. Inclination (sint16_t, unidades: 0.1 %) y Ramp Angle Setting (sint16_t, unidades: 0.1 deg)
    int16_t inc_raw = (int16_t)(telem.incline_percent * 10.0f);
    int16_t ramp_raw = 0;
    outBuf[idx++] = (uint8_t)(inc_raw & 0xFF);
    outBuf[idx++] = (uint8_t)((inc_raw >> 8) & 0xFF);
    outBuf[idx++] = (uint8_t)(ramp_raw & 0xFF);
    outBuf[idx++] = (uint8_t)((ramp_raw >> 8) & 0xFF);

    // 5. Expended Energy: Total (uint16 kcal), Per Hour (uint16 kcal/h), Per Minute (uint8 kcal/min)
    uint16_t total_cal = telem.calories;
    float hours_elapsed = (telem.total_time_seconds > 0) ? ((float)telem.total_time_seconds / 3600.0f) : 0.0f;
    uint16_t cal_per_hour = (hours_elapsed > 0.05f) ? (uint16_t)((float)total_cal / hours_elapsed) : (uint16_t)(total_cal * 10);
    uint8_t cal_per_min = (uint8_t)(cal_per_hour / 60);

    outBuf[idx++] = (uint8_t)(total_cal & 0xFF);
    outBuf[idx++] = (uint8_t)((total_cal >> 8) & 0xFF);
    outBuf[idx++] = (uint8_t)(cal_per_hour & 0xFF);
    outBuf[idx++] = (uint8_t)((cal_per_hour >> 8) & 0xFF);
    outBuf[idx++] = cal_per_min;

    // 6. Heart Rate (uint8_t, BPM)
    outBuf[idx++] = telem.heart_rate_bpm;

    // 7. Elapsed Time (uint16_t, segundos)
    uint16_t elapsed_s = (uint16_t)telem.total_time_seconds;
    outBuf[idx++] = (uint8_t)(elapsed_s & 0xFF);
    outBuf[idx++] = (uint8_t)((elapsed_s >> 8) & 0xFF);

    return idx; // Exactamente 19 bytes
}

void BLE_FTMS_Server::notifyTreadmillData(const TreadmillTelemetry_t& telem) {
    if (!_clientConnected || _pTreadmillDataChar == nullptr) return;

    uint8_t packet[24];
    size_t len = buildTreadmillDataPacket(telem, packet, sizeof(packet));

    if (len > 0) {
        _pTreadmillDataChar->setValue(packet, len);
        _pTreadmillDataChar->notify();
    }
}

void BLE_FTMS_Server::notifyStatus(uint8_t statusCode, const uint8_t* params, size_t paramLen) {
    if (!_clientConnected || _pStatusChar == nullptr) return;

    uint8_t buf[8];
    buf[0] = statusCode;
    size_t totalLen = 1;

    if (params != nullptr && paramLen > 0) {
        for (size_t i = 0; i < paramLen && totalLen < sizeof(buf); i++) {
            buf[totalLen++] = params[i];
        }
    }

    _pStatusChar->setValue(buf, totalLen);
    _pStatusChar->notify();
}

void BLE_FTMS_Server::onWrite(BLECharacteristic* pCharacteristic) {
    if (pCharacteristic == _pControlPointChar) {
        std::string value = pCharacteristic->getValue();
        if (value.length() > 0) {
            handleControlPointWrite((const uint8_t*)value.data(), value.length());
        }
    }
}

void BLE_FTMS_Server::sendControlPointResponse(uint8_t requestOpCode, uint8_t resultCode) {
    if (_pControlPointChar == nullptr) return;

    uint8_t response[3] = {
        FTMS_CP_OP_RESPONSE_CODE,
        requestOpCode,
        resultCode
    };

    _pControlPointChar->setValue(response, sizeof(response));
    _pControlPointChar->indicate();
}

void BLE_FTMS_Server::handleControlPointWrite(const uint8_t* data, size_t len) {
    if (data == nullptr || len == 0) return;

    uint8_t opCode = data[0];
    Serial.printf("[BLE-FTMS] Control Point comando recibido: 0x%02X (len=%zu)\n", opCode, len);

    switch (opCode) {
        case FTMS_CP_OP_REQUEST_CONTROL: {
            _controlGranted = true;
            Serial.println("[BLE-FTMS] Control otorgado a la aplicacion.");
            sendControlPointResponse(opCode, FTMS_CP_RES_SUCCESS);
            break;
        }

        case FTMS_CP_OP_RESET: {
            bool ok = true;
            if (_onReset) ok = _onReset();
            sendControlPointResponse(opCode, ok ? FTMS_CP_RES_SUCCESS : FTMS_CP_RES_OPERATION_FAILED);
            notifyStatus(FTMS_STATUS_RESET);
            break;
        }

        case FTMS_CP_OP_SET_TARGET_SPEED: {
            if (len >= 3) {
                uint16_t raw_speed = data[1] | (data[2] << 8);
                float speed_kmh = (float)raw_speed / 100.0f;
                Serial.printf("[BLE-FTMS] App solicita velocidad objetivo: %.2f km/h\n", speed_kmh);

                bool ok = true;
                if (_onSetSpeed) ok = _onSetSpeed(speed_kmh);
                sendControlPointResponse(opCode, ok ? FTMS_CP_RES_SUCCESS : FTMS_CP_RES_OPERATION_FAILED);
                
                uint8_t speedParams[2] = { data[1], data[2] };
                notifyStatus(FTMS_STATUS_SPEED_CHANGED, speedParams, 2);
            } else {
                sendControlPointResponse(opCode, FTMS_CP_RES_INVALID_PARAMETER);
            }
            break;
        }

        case FTMS_CP_OP_SET_TARGET_INCLINE: {
            if (len >= 3) {
                int16_t raw_incline = (int16_t)(data[1] | (data[2] << 8));
                float incline_pct = (float)raw_incline / 10.0f;
                Serial.printf("[BLE-FTMS] App solicita inclinacion objetivo: %.1f %%\n", incline_pct);

                bool ok = true;
                if (_onSetIncline) ok = _onSetIncline(incline_pct);
                sendControlPointResponse(opCode, ok ? FTMS_CP_RES_SUCCESS : FTMS_CP_RES_OPERATION_FAILED);

                uint8_t incParams[2] = { data[1], data[2] };
                notifyStatus(FTMS_STATUS_INCLINE_CHANGED, incParams, 2);
            } else {
                sendControlPointResponse(opCode, FTMS_CP_RES_INVALID_PARAMETER);
            }
            break;
        }

        case FTMS_CP_OP_START_OR_RESUME: {
            Serial.println("[BLE-FTMS] App solicita Iniciar / Reanudar entrenamiento.");
            bool ok = true;
            if (_onStartResume) ok = _onStartResume();
            sendControlPointResponse(opCode, ok ? FTMS_CP_RES_SUCCESS : FTMS_CP_RES_OPERATION_FAILED);
            break;
        }

        case FTMS_CP_OP_STOP_OR_PAUSE: {
            uint8_t pause_flag = (len >= 2) ? data[1] : 0x01; // 0x01 = Stop, 0x02 = Pause
            Serial.printf("[BLE-FTMS] App solicita %s.\n", (pause_flag == 0x02) ? "PAUSA" : "DETENCION");
            bool ok = true;
            if (_onStopPause) ok = _onStopPause(pause_flag == 0x02);
            sendControlPointResponse(opCode, ok ? FTMS_CP_RES_SUCCESS : FTMS_CP_RES_OPERATION_FAILED);
            notifyStatus(FTMS_STATUS_STOPPED_BY_USER);
            break;
        }

        default: {
            Serial.printf("[BLE-FTMS] Comando no soportado: 0x%02X\n", opCode);
            sendControlPointResponse(opCode, FTMS_CP_RES_NOT_SUPPORTED);
            break;
        }
    }
}
