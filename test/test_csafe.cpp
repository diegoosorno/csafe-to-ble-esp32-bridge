#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <assert.h>

#define CSAFE_EXT_FRAME_START_FLAG  0xF0
#define CSAFE_FRAME_START_FLAG      0xF1
#define CSAFE_FRAME_END_FLAG        0xF2
#define CSAFE_BYTE_STUFFING_FLAG    0xF3

#define CSAFE_GETSTATUS_CMD         0x80
#define CSAFE_GETSPEED_CMD          0xA5
#define CSAFE_GETGRADE_CMD          0xA8
#define CSAFE_GETTTIME_CMD          0xA0

uint8_t calculateChecksum(const uint8_t* buffer, size_t length) {
    uint8_t checksum = 0x00;
    for (size_t i = 0; i < length; ++i) {
        checksum ^= buffer[i];
    }
    return checksum;
}

size_t encodeFrame(const uint8_t* raw_payload, size_t raw_len, uint8_t* out_frame, size_t max_out_len) {
    if (raw_payload == NULL || out_frame == NULL || raw_len == 0 || max_out_len < 4) {
        return 0;
    }

    size_t out_idx = 0;
    out_frame[out_idx++] = CSAFE_FRAME_START_FLAG;

    uint8_t checksum = 0x00;
    for (size_t i = 0; i < raw_len; ++i) {
        uint8_t b = raw_payload[i];
        checksum ^= b;

        if (b >= 0xF0 && b <= 0xF3) {
            if (out_idx + 2 >= max_out_len) return 0;
            out_frame[out_idx++] = CSAFE_BYTE_STUFFING_FLAG;
            out_frame[out_idx++] = (b - 0xF0);
        } else {
            if (out_idx + 1 >= max_out_len) return 0;
            out_frame[out_idx++] = b;
        }
    }

    if (checksum >= 0xF0 && checksum <= 0xF3) {
        if (out_idx + 2 >= max_out_len) return 0;
        out_frame[out_idx++] = CSAFE_BYTE_STUFFING_FLAG;
        out_frame[out_idx++] = (checksum - 0xF0);
    } else {
        if (out_idx + 1 >= max_out_len) return 0;
        out_frame[out_idx++] = checksum;
    }

    if (out_idx + 1 >= max_out_len) return 0;
    out_frame[out_idx++] = CSAFE_FRAME_END_FLAG;

    return out_idx;
}

bool decodeFrame(const uint8_t* in_frame, size_t in_len, uint8_t* out_payload, size_t* out_len) {
    if (in_frame == NULL || out_payload == NULL || out_len == NULL || in_len < 3) {
        return false;
    }

    size_t start_idx = 0;
    bool start_found = false;
    for (size_t i = 0; i < in_len; ++i) {
        if (in_frame[i] == CSAFE_FRAME_START_FLAG || in_frame[i] == CSAFE_EXT_FRAME_START_FLAG) {
            start_idx = i;
            start_found = true;
            break;
        }
    }

    if (!start_found) return false;

    size_t end_idx = 0;
    bool end_found = false;
    for (size_t i = start_idx + 1; i < in_len; ++i) {
        if (in_frame[i] == CSAFE_FRAME_END_FLAG) {
            end_idx = i;
            end_found = true;
            break;
        }
    }

    if (!end_found || end_idx <= start_idx + 1) return false;

    size_t payload_idx = 0;
    for (size_t i = start_idx + 1; i < end_idx; ++i) {
        uint8_t b = in_frame[i];
        if (b == CSAFE_BYTE_STUFFING_FLAG) {
            if (i + 1 >= end_idx) return false;
            i++;
            uint8_t escaped_val = in_frame[i];
            if (escaped_val > 0x03) return false;
            out_payload[payload_idx++] = 0xF0 + escaped_val;
        } else {
            out_payload[payload_idx++] = b;
        }
    }

    if (payload_idx < 2) return false;

    size_t data_len = payload_idx - 1;
    uint8_t received_checksum = out_payload[data_len];
    uint8_t computed_checksum = calculateChecksum(out_payload, data_len);

    if (received_checksum != computed_checksum) {
        return false;
    }

    *out_len = data_len;
    return true;
}

int main() {
    printf("============================================================\n");
    printf("   EJECUTANDO SUITE DE PRUEBAS DEL PROTOCOLO CSAFE\n");
    printf("============================================================\n");

    // Test 1: Simple GETSTATUS command (0x80)
    // Payload: [0x80] -> Checksum: 0x80 -> Encoded Frame: [0xF1, 0x80, 0x80, 0xF2]
    {
        uint8_t raw[] = { CSAFE_GETSTATUS_CMD };
        uint8_t frame[64];
        size_t frame_len = encodeFrame(raw, 1, frame, sizeof(frame));
        
        printf("[TEST 1] GETSTATUS encode: len=%zu, bytes=[", frame_len);
        for (size_t i = 0; i < frame_len; i++) printf(" 0x%02X", frame[i]);
        printf(" ]\n");

        assert(frame_len == 4);
        assert(frame[0] == 0xF1);
        assert(frame[1] == 0x80);
        assert(frame[2] == 0x80); // Checksum
        assert(frame[3] == 0xF2);

        uint8_t decoded[64];
        size_t dec_len = 0;
        bool ok = decodeFrame(frame, frame_len, decoded, &dec_len);
        assert(ok);
        assert(dec_len == 1);
        assert(decoded[0] == 0x80);
        printf("[TEST 1] GETSTATUS decode: OK\n");
    }

    // Test 2: Byte Stuffing Test with special characters (0xF0, 0xF1, 0xF2, 0xF3)
    {
        uint8_t raw[] = { 0xF0, 0xF1, 0xF2, 0xF3, 0x12, 0x34 };
        uint8_t frame[64];
        size_t frame_len = encodeFrame(raw, sizeof(raw), frame, sizeof(frame));

        printf("[TEST 2] Byte-stuffing encode: len=%zu, bytes=[", frame_len);
        for (size_t i = 0; i < frame_len; i++) printf(" 0x%02X", frame[i]);
        printf(" ]\n");

        uint8_t decoded[64];
        size_t dec_len = 0;
        bool ok = decodeFrame(frame, frame_len, decoded, &dec_len);
        assert(ok);
        assert(dec_len == sizeof(raw));
        for (size_t i = 0; i < sizeof(raw); i++) {
            assert(decoded[i] == raw[i]);
        }
        printf("[TEST 2] Byte-stuffing round-trip verification: OK\n");
    }

    // Test 3: Simulated Treadmill Response to Polling Batch
    // Status Byte: 0x05 (In Use, Prev frame OK)
    // GETSPEED response: 0xA5 0x03 0x52 0x03 0x01 (850 = 8.50 km/h)
    // GETGRADE response: 0xA8 0x03 0x28 0x00 0x01 (40 = 4.0%)
    // GETTTIME response: 0xA0 0x03 0x00 0x15 0x2A (00:21:42)
    {
        uint8_t response_payload[] = {
            0x05,                               // Status: In Use
            0xA5, 0x03, 0x52, 0x03, 0x01,       // Speed: 8.50 km/h
            0xA8, 0x03, 0x28, 0x00, 0x01,       // Incline: 4.0 %
            0xA0, 0x03, 0x00, 0x15, 0x2A        // Time: 00:21:42
        };

        uint8_t frame[128];
        size_t frame_len = encodeFrame(response_payload, sizeof(response_payload), frame, sizeof(frame));
        printf("[TEST 3] Simulated Treadmill Frame: len=%zu\n", frame_len);

        uint8_t decoded_payload[128];
        size_t dec_len = 0;
        bool ok = decodeFrame(frame, frame_len, decoded_payload, &dec_len);
        assert(ok);
        assert(dec_len == sizeof(response_payload));

        // Parse metrics
        uint8_t status_byte = decoded_payload[0];
        uint8_t state = status_byte & 0x0F;
        assert(state == 0x05); // In Use

        // Check speed
        assert(decoded_payload[1] == 0xA5);
        uint16_t raw_speed = decoded_payload[3] | (decoded_payload[4] << 8);
        float speed_kmh = (float)raw_speed / 100.0f;
        assert(raw_speed == 850);
        printf("[TEST 3] Parsed Speed: %.2f km/h (Expected: 8.50 km/h) -> OK\n", speed_kmh);

        // Check Incline
        assert(decoded_payload[6] == 0xA8);
        int16_t raw_incline = decoded_payload[8] | (decoded_payload[9] << 8);
        float incline = (float)raw_incline / 10.0f;
        assert(raw_incline == 40);
        printf("[TEST 3] Parsed Incline: %.1f %% (Expected: 4.0 %%) -> OK\n", incline);

        // Check Time
        assert(decoded_payload[11] == 0xA0);
        uint8_t h = decoded_payload[13];
        uint8_t m = decoded_payload[14];
        uint8_t s = decoded_payload[15];
        printf("[TEST 3] Parsed Time: %02d:%02d:%02d (Expected: 00:21:42) -> OK\n", h, m, s);
        assert(h == 0 && m == 21 && s == 42);
    }

    printf("============================================================\n");
    printf("   ¡TODAS LAS PRUEBAS UNITARIAS PASARON EXITOSAMENTE!\n");
    printf("============================================================\n");
    return 0;
}
