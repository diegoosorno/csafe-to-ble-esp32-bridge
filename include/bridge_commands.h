#pragma once

#include <stdint.h>
#include <stdbool.h>

/**
 * @file bridge_commands.h
 * @brief Estructura de comandos desacoplados para la cola FreeRTOS entre
 *        la tarea BLE (Core 0) y el controlador UART2/Simulador en loop() (Core 1).
 */

enum class BridgeCommandType : uint8_t {
    NONE = 0,
    RESET,
    SET_SPEED,
    SET_INCLINE,
    START_RESUME,
    STOP,
    PAUSE
};

struct BridgeCommand {
    BridgeCommandType type;
    uint8_t           ftmsOpCode;
    float             value;        ///< km/h para SET_SPEED, % para SET_INCLINE
    uint8_t           rawParam[2];  ///< Parametros crudos Little-Endian para FTMS Status (0x2ADA)
    uint8_t           rawParamLen;
};
