#pragma once

#include <Arduino.h>
#include <stddef.h>
#include <stdint.h>

/**
 * @file debug_log.h
 * @brief Logger unificado y seguro entre nucleos (Core 0 NimBLE / Core 1 loop).
 *        Imprime por USB Serial y almacena las ultimas lineas en un buffer circular
 *        en RAM para servirlas simultaneamente por Consola Web y Telnet sin tocar lwIP desde Core 0.
 */

namespace DebugLog {

constexpr size_t MAX_LINES    = 48;
constexpr size_t MAX_LINE_LEN = 180;

void println(const char* msg);
void println(const String& msg);
void printf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

uint32_t latestSeq();
void clear();

/**
 * @brief Copia una linea especifica si sigue disponible en el buffer circular.
 * @return true si seq existe en el buffer; false si fue sobrescrita o aun no existe.
 */
bool copyLine(uint32_t seq, char* outBuf, size_t maxLen);

/**
 * @brief Devuelve la secuencia mas antigua disponible actualmente en el buffer.
 */
uint32_t oldestAvailableSeq();

/**
 * @brief Serializa a JSON las lineas posteriores a sinceSeq: {"next":N,"lines":[...]}
 */
String getLogsJSON(uint32_t sinceSeq);

} // namespace DebugLog
