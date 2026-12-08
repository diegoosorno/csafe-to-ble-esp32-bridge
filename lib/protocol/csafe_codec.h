#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "csafe_protocol.h"

/**
 * @file csafe_codec.h
 * @brief Codec CSAFE puro en C++ (portable entre ESP32 y pruebas nativas en PC).
 *        Maneja checksum XOR, byte stuffing, decodificacion segura con limite de buffer,
 *        parseo de respuestas con especificadores de unidad FitLinxx y construccion de comandos.
 */

namespace csafe_codec {

constexpr float MPH_TO_KMH = 1.60934f;
constexpr float KMH_TO_MPH = 0.621371f;

uint8_t calculateChecksum(const uint8_t* buffer, size_t length);

size_t encodeFrame(const uint8_t* raw_payload, size_t raw_len,
                   uint8_t* out_frame, size_t max_out_len);

bool decodeFrame(const uint8_t* in_frame, size_t in_len,
                 uint8_t* out_payload, size_t max_out_len, size_t* out_len);

void initTelemetry(TreadmillTelemetry_t& telem);
void initHardwareInfo(TreadmillHardwareInfo_t& hw);

bool parsePayload(const uint8_t* payload, size_t length, TreadmillTelemetry_t& telem);
bool parseHardwarePayload(const uint8_t* payload, size_t length, TreadmillHardwareInfo_t& hw);

/**
 * @brief Construye el payload CSAFE_SETSPEED_CMD adaptandose a la unidad de consola.
 * @param speed_kmh Velocidad objetivo en km/h
 * @param preferred_unit Unidad FitLinxx deseada (si es 0, usa CSAFE_UNIT_KMH_0_01 = 0x32)
 * @param out_payload Buffer de salida (minimo 5 bytes)
 * @param max_len Tamano del buffer de salida
 * @return Longitud escrita (5 bytes) o 0 en caso de error
 */
size_t buildSetSpeedPayload(float speed_kmh, uint8_t preferred_unit,
                            uint8_t* out_payload, size_t max_len);

/**
 * @brief Construye el payload CSAFE_SETGRADE_CMD adaptandose a la unidad de consola.
 * @param incline_pct Inclinacion objetivo en %
 * @param preferred_unit Unidad FitLinxx deseada (si es 0, usa CSAFE_UNIT_GRADE_PCT_0_1 = 0x4B)
 * @param out_payload Buffer de salida (minimo 5 bytes)
 * @param max_len Tamano del buffer de salida
 * @return Longitud escrita (5 bytes) o 0 en caso de error
 */
size_t buildSetInclinePayload(float incline_pct, uint8_t preferred_unit,
                              uint8_t* out_payload, size_t max_len);

/**
 * @brief Construye el payload CSAFE_SETUSERINFO_CMD (0x2B, 7 bytes):
 *        [0x2B, 0x05, weight_lsb, weight_msb, 0x27 (kg), age, gender (1=M, 2=F)]
 */
size_t buildSetUserInfoPayload(uint16_t weight_kg, uint8_t age, uint8_t gender,
                               uint8_t* out_payload, size_t max_len);

} // namespace csafe_codec
