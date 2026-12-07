#include "debug_log.h"
#include <freertos/FreeRTOS.h>
#include <freertos/portmacro.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace DebugLog {

namespace {

struct LogEntry {
    uint32_t seq;
    char     text[MAX_LINE_LEN];
};

LogEntry     s_ring[MAX_LINES];
uint32_t     s_nextSeq = 1;
portMUX_TYPE s_mux     = portMUX_INITIALIZER_UNLOCKED;

void storeSingleLine(const char* line, size_t len) {
    while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == '\n')) {
        --len;
    }
    if (len == 0) return;

    if (len >= MAX_LINE_LEN) {
        len = MAX_LINE_LEN - 1;
    }

    portENTER_CRITICAL(&s_mux);
    uint32_t seq = s_nextSeq++;
    size_t slot = (seq - 1) % MAX_LINES;
    s_ring[slot].seq = seq;
    memcpy(s_ring[slot].text, line, len);
    s_ring[slot].text[len] = '\0';
    portEXIT_CRITICAL(&s_mux);
}

void pushMessage(const char* msg) {
    if (msg == nullptr) return;

    // Salida inmediata por USB Serial
    Serial.println(msg);

    // Dividir en lineas si el mensaje contiene '\n'
    const char* p = msg;
    while (*p != '\0') {
        const char* nl = strchr(p, '\n');
        if (nl == nullptr) {
            storeSingleLine(p, strlen(p));
            break;
        }
        storeSingleLine(p, (size_t)(nl - p));
        p = nl + 1;
    }
}

void appendJsonEscaped(String& out, const char* s) {
    out += '"';
    for (const char* p = s; *p != '\0'; ++p) {
        unsigned char c = (unsigned char)*p;
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20) {
                    char esc[7];
                    snprintf(esc, sizeof(esc), "\\u%04x", c);
                    out += esc;
                } else {
                    out += (char)c;
                }
                break;
        }
    }
    out += '"';
}

} // namespace

void println(const char* msg) {
    pushMessage(msg);
}

void println(const String& msg) {
    pushMessage(msg.c_str());
}

void printf(const char* fmt, ...) {
    char buf[256];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    // Quitar salto de linea final redundante porque pushMessage usa println()
    size_t len = strlen(buf);
    while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) {
        buf[--len] = '\0';
    }
    pushMessage(buf);
}

uint32_t latestSeq() {
    portENTER_CRITICAL(&s_mux);
    uint32_t latest = (s_nextSeq > 1) ? (s_nextSeq - 1) : 0;
    portEXIT_CRITICAL(&s_mux);
    return latest;
}

uint32_t oldestAvailableSeq() {
    portENTER_CRITICAL(&s_mux);
    uint32_t latest = (s_nextSeq > 1) ? (s_nextSeq - 1) : 0;
    uint32_t oldest = (latest > MAX_LINES) ? (latest - MAX_LINES + 1) : (latest > 0 ? 1 : 0);
    portEXIT_CRITICAL(&s_mux);
    return oldest;
}

void clear() {
    portENTER_CRITICAL(&s_mux);
    for (size_t i = 0; i < MAX_LINES; ++i) {
        s_ring[i].seq = 0;
        s_ring[i].text[0] = '\0';
    }
    portEXIT_CRITICAL(&s_mux);
}

bool copyLine(uint32_t seq, char* outBuf, size_t maxLen) {
    if (seq == 0 || outBuf == nullptr || maxLen == 0) return false;
    bool found = false;
    portENTER_CRITICAL(&s_mux);
    size_t slot = (seq - 1) % MAX_LINES;
    if (s_ring[slot].seq == seq) {
        strncpy(outBuf, s_ring[slot].text, maxLen - 1);
        outBuf[maxLen - 1] = '\0';
        found = true;
    }
    portEXIT_CRITICAL(&s_mux);
    return found;
}

String getLogsJSON(uint32_t sinceSeq) {
    uint32_t latest = latestSeq();
    uint32_t oldest = oldestAvailableSeq();

    String json;
    json.reserve(2048);
    json += "{\"next\":";
    json += String(latest);
    json += ",\"lines\":[";

    if (latest > sinceSeq && oldest > 0) {
        uint32_t start = (sinceSeq + 1 < oldest) ? oldest : (sinceSeq + 1);
        char lineBuf[MAX_LINE_LEN];
        bool first = true;
        for (uint32_t seq = start; seq <= latest; ++seq) {
            if (copyLine(seq, lineBuf, sizeof(lineBuf))) {
                if (!first) json += ',';
                appendJsonEscaped(json, lineBuf);
                first = false;
            }
        }
    }

    json += "]}";
    return json;
}

} // namespace DebugLog
