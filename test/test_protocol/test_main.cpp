#include <unity.h>
#include <string.h>
#include "csafe_protocol.h"
#include "csafe_codec.h"
#include "ftms_packet.h"
#include "rsc_packet.h"

void setUp(void) {}
void tearDown(void) {}

void test_csafe_encode_decode_getstatus(void) {
    uint8_t raw[] = { CSAFE_GETSTATUS_CMD };
    uint8_t frame[32];
    size_t frame_len = csafe_codec::encodeFrame(raw, sizeof(raw), frame, sizeof(frame));

    TEST_ASSERT_EQUAL_UINT32(4, frame_len);
    TEST_ASSERT_EQUAL_HEX8(0xF1, frame[0]);
    TEST_ASSERT_EQUAL_HEX8(0x80, frame[1]);
    TEST_ASSERT_EQUAL_HEX8(0x80, frame[2]);
    TEST_ASSERT_EQUAL_HEX8(0xF2, frame[3]);

    uint8_t decoded[32];
    size_t dec_len = 0;
    bool ok = csafe_codec::decodeFrame(frame, frame_len, decoded, sizeof(decoded), &dec_len);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT32(1, dec_len);
    TEST_ASSERT_EQUAL_HEX8(CSAFE_GETSTATUS_CMD, decoded[0]);
}

void test_csafe_byte_stuffing_roundtrip(void) {
    // Incluye todas las banderas especiales y ademas un caso donde el checksum cae en 0xF0..0xF3
    uint8_t raw[] = { 0xF0, 0xF1, 0xF2, 0xF3, 0xF1 };
    uint8_t frame[64];
    size_t frame_len = csafe_codec::encodeFrame(raw, sizeof(raw), frame, sizeof(frame));
    TEST_ASSERT_GREATER_THAN_UINT32(0, frame_len);

    uint8_t decoded[32];
    size_t dec_len = 0;
    bool ok = csafe_codec::decodeFrame(frame, frame_len, decoded, sizeof(decoded), &dec_len);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT32(sizeof(raw), dec_len);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, decoded, sizeof(raw));
}

void test_csafe_decode_buffer_overflow_protection(void) {
    uint8_t raw[] = { 0x05, 0xA5, 0x03, 0x52, 0x03, 0x32, 0xA8, 0x03, 0x69, 0x00, 0x4B };
    uint8_t frame[64];
    size_t frame_len = csafe_codec::encodeFrame(raw, sizeof(raw), frame, sizeof(frame));
    TEST_ASSERT_GREATER_THAN_UINT32(0, frame_len);

    uint8_t tiny_buf[4];
    size_t dec_len = 0;
    bool ok = csafe_codec::decodeFrame(frame, frame_len, tiny_buf, sizeof(tiny_buf), &dec_len);
    TEST_ASSERT_FALSE(ok);
}

void test_csafe_decode_corrupt_checksum_rejected(void) {
    uint8_t bad_frame[] = { 0xF1, 0x80, 0x81, 0xF2 }; // Checksum deberia ser 0x80
    uint8_t decoded[16];
    size_t dec_len = 0;
    TEST_ASSERT_FALSE(csafe_codec::decodeFrame(bad_frame, sizeof(bad_frame), decoded, sizeof(decoded), &dec_len));
}

void test_csafe_parse_fitlinxx_metric_units_and_high_grade(void) {
    TreadmillTelemetry_t t;
    csafe_codec::initTelemetry(t);

    // Status: IN_USE (0x05)
    // GETSPEED: 105 (0x0069) con unidad 0x31 (0.1 km/h) => 10.5 km/h
    // GETGRADE: 105 (0x0069) con unidad 0x4C (0.1 % grade) => 10.5 % (NO 1.05%!)
    // GETHORIZONTAL: 2450 (0x0992) con unidad 0x24 (metros) => 2450 m / 2.45 km
    // GETTTIME: 00:21:42 => 1302 s
    // GETCALORIES: 185 (0x00B9)
    // GETHRCUR: 145 (0x91)
    uint8_t payload[] = {
        0x05,
        CSAFE_GETSPEED_CMD,      0x03, 0x69, 0x00, CSAFE_UNIT_KMH_0_1,
        CSAFE_GETGRADE_CMD,      0x03, 0x69, 0x00, CSAFE_UNIT_GRADE_PCT_0_1,
        CSAFE_GETHORIZONTAL_CMD, 0x03, 0x92, 0x09, CSAFE_UNIT_METER,
        CSAFE_GETTTIME_CMD,      0x03, 0x00, 0x15, 0x2A,
        CSAFE_GETCALORIES_CMD,   0x02, 0xB9, 0x00,
        CSAFE_GETHRCUR_CMD,      0x01, 0x91
    };

    TEST_ASSERT_TRUE(csafe_codec::parsePayload(payload, sizeof(payload), t));
    TEST_ASSERT_EQUAL(CSAFE_STATE_IN_USE, t.state);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 10.5f, t.speed_kmh);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 10.5f, t.incline_percent);
    TEST_ASSERT_EQUAL_UINT32(2450, t.distance_meters);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 2.45f, t.distance_km);
    TEST_ASSERT_EQUAL_UINT32(1302, t.total_time_seconds);
    TEST_ASSERT_EQUAL_UINT16(185, t.calories);
    TEST_ASSERT_EQUAL_UINT8(145, t.heart_rate_bpm);
    TEST_ASSERT_EQUAL_HEX8(CSAFE_UNIT_KMH_0_1, t.last_speed_unit);
    TEST_ASSERT_EQUAL_HEX8(CSAFE_UNIT_GRADE_PCT_0_1, t.last_grade_unit);
    TEST_ASSERT_EQUAL_HEX8(CSAFE_UNIT_METER, t.last_distance_unit);
}

void test_csafe_parse_fitlinxx_imperial_units(void) {
    TreadmillTelemetry_t t;
    csafe_codec::initTelemetry(t);

    // GETSPEED: 60 (0x003C) con unidad 0x11 (0.1 mph) => 6.0 mph => 9.656 km/h
    // GETHORIZONTAL: 100 (0x0064) con unidad 0x03 (0.01 mile) => 1.00 mile => 1609 m
    uint8_t payload[] = {
        0x05,
        CSAFE_GETSPEED_CMD,      0x03, 0x3C, 0x00, CSAFE_UNIT_MPH_0_1,
        CSAFE_GETHORIZONTAL_CMD, 0x03, 0x64, 0x00, CSAFE_UNIT_MILE_0_01
    };

    TEST_ASSERT_TRUE(csafe_codec::parsePayload(payload, sizeof(payload), t));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 6.0f, t.speed_mph);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 9.656f, t.speed_kmh);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.0f, t.distance_miles);
    TEST_ASSERT_UINT32_WITHIN(2, 1609, t.distance_meters);
}

void test_csafe_rest_state_forces_zero_speed(void) {
    TreadmillTelemetry_t t;
    csafe_codec::initTelemetry(t);

    // Estado IDLE (0x02) aunque la consola reporte velocidad residual
    uint8_t payload[] = {
        0x02,
        CSAFE_GETSPEED_CMD, 0x03, 0x52, 0x03, CSAFE_UNIT_KMH_0_01
    };

    TEST_ASSERT_TRUE(csafe_codec::parsePayload(payload, sizeof(payload), t));
    TEST_ASSERT_EQUAL(CSAFE_STATE_IDLE, t.state);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, t.speed_kmh);
}

void test_csafe_build_set_speed_and_incline_adaptive(void) {
    uint8_t cmd[5];

    // Metrico por defecto (0x32 = 0.01 km/h)
    size_t len = csafe_codec::buildSetSpeedPayload(8.50f, 0, cmd, sizeof(cmd));
    TEST_ASSERT_EQUAL_UINT32(5, len);
    TEST_ASSERT_EQUAL_HEX8(CSAFE_SETSPEED_CMD, cmd[0]);
    TEST_ASSERT_EQUAL_HEX8(0x03, cmd[1]);
    TEST_ASSERT_EQUAL_UINT16(850, (uint16_t)cmd[2] | ((uint16_t)cmd[3] << 8));
    TEST_ASSERT_EQUAL_HEX8(CSAFE_UNIT_KMH_0_01, cmd[4]);

    // Consola imperial detectada (0x11 = 0.1 mph): 9.656 km/h -> ~6.0 mph -> raw 60
    len = csafe_codec::buildSetSpeedPayload(9.656f, CSAFE_UNIT_MPH_0_1, cmd, sizeof(cmd));
    TEST_ASSERT_EQUAL_UINT32(5, len);
    TEST_ASSERT_EQUAL_UINT16(60, (uint16_t)cmd[2] | ((uint16_t)cmd[3] << 8));
    TEST_ASSERT_EQUAL_HEX8(CSAFE_UNIT_MPH_0_1, cmd[4]);

    // Inclinacion por defecto (0x4C = 0.1 % grade): 3.5% -> raw 35
    len = csafe_codec::buildSetInclinePayload(3.5f, 0, cmd, sizeof(cmd));
    TEST_ASSERT_EQUAL_UINT32(5, len);
    TEST_ASSERT_EQUAL_HEX8(CSAFE_SETGRADE_CMD, cmd[0]);
    TEST_ASSERT_EQUAL_INT16(35, (int16_t)((uint16_t)cmd[2] | ((uint16_t)cmd[3] << 8)));
    TEST_ASSERT_EQUAL_HEX8(CSAFE_UNIT_GRADE_PCT_0_1, cmd[4]);
}

void test_csafe_real_lifefitness_clst_quickstart_frame(void) {
    // Trama real capturada en vivo de Life Fitness CLST-DMHXX-01 (Quick Start 3.0 km/h, 2.0%)
    uint8_t frame[] = {
        0xF1, 0x09,
        0xA5, 0x03, 0x1E, 0x00, 0x31,
        0xA8, 0x03, 0x14, 0x00, 0x4C,
        0xA0, 0x03, 0x00, 0x01, 0x12,
        0xA1, 0x03, 0x06, 0x00, 0x23,
        0xA3, 0x02, 0x05, 0x00,
        0xB4, 0x03, 0x25, 0x00, 0x58,
        0x2A, 0xF2
    };

    uint8_t payload[64];
    size_t payload_len = 0;
    TEST_ASSERT_TRUE(csafe_codec::decodeFrame(frame, sizeof(frame), payload, sizeof(payload), &payload_len));

    TreadmillTelemetry_t t;
    csafe_codec::initTelemetry(t);
    TEST_ASSERT_TRUE(csafe_codec::parsePayload(payload, payload_len, t));

    TEST_ASSERT_EQUAL(CSAFE_STATE_OFFLINE, t.state);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 3.00f, t.speed_kmh);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 2.0f, t.incline_percent);
    TEST_ASSERT_EQUAL_UINT32(60, t.distance_meters);
    TEST_ASSERT_EQUAL_UINT32(78, t.total_time_seconds);
    TEST_ASSERT_EQUAL_UINT16(5, t.calories);
    TEST_ASSERT_EQUAL_UINT16(37, t.power_watts);

    // Tambien verificar que el paquete BLE FTMS no ponga a cero la velocidad en OFFLINE local
    uint8_t ftms[24];
    TEST_ASSERT_EQUAL_UINT32(19, ftms_packet::buildTreadmillDataPacket(t, ftms, sizeof(ftms)));
    TEST_ASSERT_EQUAL_UINT16(300, (uint16_t)ftms[2] | ((uint16_t)ftms[3] << 8));
    TEST_ASSERT_EQUAL_INT16(20, (int16_t)((uint16_t)ftms[7] | ((uint16_t)ftms[8] << 8)));
}

void test_ftms_treadmill_data_packet_19_bytes(void) {
    TreadmillTelemetry_t t;
    csafe_codec::initTelemetry(t);
    t.state = CSAFE_STATE_IN_USE;
    t.speed_kmh = 10.50f;
    t.distance_meters = 2450;
    t.incline_percent = 3.5f;
    t.calories = 185;
    t.heart_rate_bpm = 145;
    t.total_time_seconds = 840;

    uint8_t pkt[24];
    size_t len = ftms_packet::buildTreadmillDataPacket(t, pkt, sizeof(pkt));
    TEST_ASSERT_EQUAL_UINT32(19, len);

    // Flags = 0x058C
    TEST_ASSERT_EQUAL_HEX8(0x8C, pkt[0]);
    TEST_ASSERT_EQUAL_HEX8(0x05, pkt[1]);
    // Speed = 1050 (0x041A)
    TEST_ASSERT_EQUAL_UINT16(1050, (uint16_t)pkt[2] | ((uint16_t)pkt[3] << 8));
    // Distance = 2450 (0x000992)
    TEST_ASSERT_EQUAL_UINT32(2450, (uint32_t)pkt[4] | ((uint32_t)pkt[5] << 8) | ((uint32_t)pkt[6] << 16));
    // Incline = 35 (3.5%), Ramp Angle = atan(0.035)*180/PI = 2.00 deg -> 20 (0.1 deg)
    TEST_ASSERT_EQUAL_INT16(35, (int16_t)((uint16_t)pkt[7] | ((uint16_t)pkt[8] << 8)));
    TEST_ASSERT_EQUAL_INT16(20, (int16_t)((uint16_t)pkt[9] | ((uint16_t)pkt[10] << 8)));
    // HR = 145
    TEST_ASSERT_EQUAL_UINT8(145, pkt[16]);
    // Elapsed = 840
    TEST_ASSERT_EQUAL_UINT16(840, (uint16_t)pkt[17] | ((uint16_t)pkt[18] << 8));

    // En reposo (IDLE) debe forzar velocidad, distancia, calorias y tiempo a 0 (evita fuga 00:30:00)
    // y usar sentinels 0xFFFF / 0xFF en Energy Per Hour / Minute segun FTMS v1.0 Sec. 4.3.1.9
    t.state = CSAFE_STATE_IDLE;
    t.total_time_seconds = 1800;
    len = ftms_packet::buildTreadmillDataPacket(t, pkt, sizeof(pkt));
    TEST_ASSERT_EQUAL_UINT32(19, len);
    TEST_ASSERT_EQUAL_UINT16(0, (uint16_t)pkt[2] | ((uint16_t)pkt[3] << 8));
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)pkt[4] | ((uint32_t)pkt[5] << 8) | ((uint32_t)pkt[6] << 16));
    TEST_ASSERT_EQUAL_UINT16(0, (uint16_t)pkt[11] | ((uint16_t)pkt[12] << 8));
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, (uint16_t)pkt[13] | ((uint16_t)pkt[14] << 8));
    TEST_ASSERT_EQUAL_HEX8(0xFF, pkt[15]);
    TEST_ASSERT_EQUAL_UINT16(0, (uint16_t)pkt[17] | ((uint16_t)pkt[18] << 8));
}

void test_ftms_training_status_and_preworkout_hold(void) {
    TreadmillTelemetry_t t;
    csafe_codec::initTelemetry(t);

    // 1. IDLE -> Training Status = Idle (0x01)
    t.state = CSAFE_STATE_IDLE;
    TEST_ASSERT_FALSE(ftms_packet::isTreadmillMoving(t));
    TEST_ASSERT_EQUAL_HEX8(FTMS_TRAIN_STATUS_IDLE, ftms_packet::deriveTrainingStatus(t));

    // 2. IN_USE real esperando pulsar Intro (0.80 km/h pero time=0 y dist=0) -> NO en movimiento, Pre-Workout (0x0E)
    t.state = CSAFE_STATE_IN_USE;
    t.is_simulated = false;
    t.speed_kmh = 0.80f;
    t.total_time_seconds = 0;
    t.distance_meters = 0;
    TEST_ASSERT_FALSE(ftms_packet::isTreadmillMoving(t));
    TEST_ASSERT_EQUAL_HEX8(FTMS_TRAIN_STATUS_PRE_WORKOUT, ftms_packet::deriveTrainingStatus(t));

    // 3. En marcha real (MANUAL o Quick Start OFFLINE) -> Manual Mode (0x0D)
    t.state = CSAFE_STATE_OFFLINE;
    t.speed_kmh = 6.0f;
    TEST_ASSERT_TRUE(ftms_packet::isTreadmillMoving(t));
    TEST_ASSERT_EQUAL_HEX8(FTMS_TRAIN_STATUS_MANUAL, ftms_packet::deriveTrainingStatus(t));

    uint8_t tsPkt[2];
    TEST_ASSERT_EQUAL_UINT32(2, ftms_packet::buildTrainingStatusPacket(FTMS_TRAIN_STATUS_MANUAL, tsPkt, sizeof(tsPkt)));
    TEST_ASSERT_EQUAL_HEX8(0x00, tsPkt[0]);
    TEST_ASSERT_EQUAL_HEX8(0x0D, tsPkt[1]);

    // 4. Validacion exacta entera de rangos (0x2AD4 / 0x2AD5)
    TEST_ASSERT_TRUE(ftms_packet::isSpeedRawValid(0));
    TEST_ASSERT_TRUE(ftms_packet::isSpeedRawValid(80));
    TEST_ASSERT_TRUE(ftms_packet::isSpeedRawValid(2000));
    TEST_ASSERT_FALSE(ftms_packet::isSpeedRawValid(70));
    TEST_ASSERT_FALSE(ftms_packet::isSpeedRawValid(2010));

    TEST_ASSERT_TRUE(ftms_packet::isInclineRawValid(0));
    TEST_ASSERT_TRUE(ftms_packet::isInclineRawValid(150));
    TEST_ASSERT_FALSE(ftms_packet::isInclineRawValid(-5));
    TEST_ASSERT_FALSE(ftms_packet::isInclineRawValid(155));
}

void test_ftms_features_ranges_and_advertising(void) {
    uint8_t feat[8];
    TEST_ASSERT_EQUAL_UINT32(8, ftms_packet::buildFeaturePacket(feat, sizeof(feat)));
    uint32_t machineFeat = (uint32_t)feat[0] | ((uint32_t)feat[1] << 8) |
                           ((uint32_t)feat[2] << 16) | ((uint32_t)feat[3] << 24);
    uint32_t targetFeat = (uint32_t)feat[4] | ((uint32_t)feat[5] << 8) |
                          ((uint32_t)feat[6] << 16) | ((uint32_t)feat[7] << 24);
    TEST_ASSERT_EQUAL_HEX32(0x0000160C, machineFeat);
    TEST_ASSERT_EQUAL_HEX32(0x00000003, targetFeat);

    // Modo Telemetria Solo-Lectura (controlEnabled=false) => targetFeat debe ser 0
    TEST_ASSERT_EQUAL_UINT32(8, ftms_packet::buildFeaturePacket(feat, sizeof(feat), false));
    uint32_t targetFeatReadOnly = (uint32_t)feat[4] | ((uint32_t)feat[5] << 8) |
                                  ((uint32_t)feat[6] << 16) | ((uint32_t)feat[7] << 24);
    TEST_ASSERT_EQUAL_HEX32(0x00000000, targetFeatReadOnly);

    // Modo Solo Inclinacion (INCLINE_ONLY) => targetFeat debe ser 0x00000002
    TEST_ASSERT_EQUAL_UINT32(8, ftms_packet::buildFeaturePacket(feat, sizeof(feat), ftms_packet::FtmsControlMode::INCLINE_ONLY));
    uint32_t targetFeatIncline = (uint32_t)feat[4] | ((uint32_t)feat[5] << 8) |
                                 ((uint32_t)feat[6] << 16) | ((uint32_t)feat[7] << 24);
    TEST_ASSERT_EQUAL_HEX32(0x00000002, targetFeatIncline);

    uint8_t svcData[3];
    TEST_ASSERT_EQUAL_UINT32(3, ftms_packet::buildAdvertisingServiceData(svcData, sizeof(svcData)));
    TEST_ASSERT_EQUAL_HEX8(0x01, svcData[0]); // Fitness Machine Available
    TEST_ASSERT_EQUAL_HEX8(0x01, svcData[1]); // Machine Type LSB (Treadmill = 0x0001)
    TEST_ASSERT_EQUAL_HEX8(0x00, svcData[2]); // Machine Type MSB

    TEST_ASSERT_TRUE(ftms_packet::isSpeedTargetValid(0.0f));
    TEST_ASSERT_TRUE(ftms_packet::isSpeedTargetValid(0.8f));
    TEST_ASSERT_TRUE(ftms_packet::isSpeedTargetValid(20.0f));
    TEST_ASSERT_FALSE(ftms_packet::isSpeedTargetValid(0.3f));
    TEST_ASSERT_FALSE(ftms_packet::isSpeedTargetValid(25.0f));

    TEST_ASSERT_TRUE(ftms_packet::isInclineTargetValid(0.0f));
    TEST_ASSERT_TRUE(ftms_packet::isInclineTargetValid(15.0f));
    TEST_ASSERT_FALSE(ftms_packet::isInclineTargetValid(-1.0f));
    TEST_ASSERT_FALSE(ftms_packet::isInclineTargetValid(16.0f));
}

void test_rsc_measurement_and_feature_packets(void) {
    uint8_t feat[4];
    TEST_ASSERT_EQUAL_UINT32(2, rsc_packet::buildRscFeaturePacket(feat, sizeof(feat)));
    TEST_ASSERT_EQUAL_HEX8(0x06, feat[0]); // Total Distance + Walking/Running
    TEST_ASSERT_EQUAL_HEX8(0x00, feat[1]);

    TreadmillTelemetry_t t;
    csafe_codec::initTelemetry(t);
    t.state = CSAFE_STATE_OFFLINE; // Quick Start real de Life Fitness
    t.speed_kmh = 7.20f;           // 2.00 m/s -> 512 (0x0200), Running (>= 6.5 km/h)
    t.distance_km = 1.25f;         // 12500 decimetros (0x000030D4)
    t.distance_meters = 1250;
    t.cadence_spm = 0;

    uint8_t pkt[16];
    TEST_ASSERT_EQUAL_UINT32(8, rsc_packet::buildRscMeasurementPacket(t, pkt, sizeof(pkt)));
    TEST_ASSERT_EQUAL_HEX8(0x06, pkt[0]); // Total Distance (0x02) | Running (0x04)
    TEST_ASSERT_EQUAL_UINT16(512, (uint16_t)pkt[1] | ((uint16_t)pkt[2] << 8));
    TEST_ASSERT_EQUAL_UINT8(0, pkt[3]);
    uint32_t dist_dm = (uint32_t)pkt[4] | ((uint32_t)pkt[5] << 8) |
                       ((uint32_t)pkt[6] << 16) | ((uint32_t)pkt[7] << 24);
    TEST_ASSERT_EQUAL_UINT32(12500, dist_dm);

    // En IDLE debe reportar velocidad 0 y Walking (bit 2 = 0)
    t.state = CSAFE_STATE_IDLE;
    TEST_ASSERT_EQUAL_UINT32(8, rsc_packet::buildRscMeasurementPacket(t, pkt, sizeof(pkt)));
    TEST_ASSERT_EQUAL_HEX8(0x02, pkt[0]);
    TEST_ASSERT_EQUAL_UINT16(0, (uint16_t)pkt[1] | ((uint16_t)pkt[2] << 8));
}

void test_csafe_parse_real_lifefitness_hardware_info(void) {
    TreadmillHardwareInfo_t hw;
    csafe_codec::initHardwareInfo(hw);

    // Trama real GETVERSION (0x91) + GETUNITS (0x93) capturada de Life Fitness CLST
    uint8_t payload1[] = {
        0x01,
        0x91, 0x05, 0x09, 0x02, 0x29, 0x01, 0x5A,
        0x93, 0x01, 0x00
    };
    TEST_ASSERT_TRUE(csafe_codec::parseHardwarePayload(payload1, sizeof(payload1), hw));
    TEST_ASSERT_TRUE(hw.has_version);
    TEST_ASSERT_EQUAL_HEX8(0x09, hw.mfg_id);
    TEST_ASSERT_EQUAL_HEX8(0x02, hw.cid);
    TEST_ASSERT_EQUAL_HEX8(0x29, hw.model);
    TEST_ASSERT_EQUAL_UINT8(1, hw.version);
    TEST_ASSERT_EQUAL_UINT8(90, hw.release);
    TEST_ASSERT_TRUE(hw.has_units);
    TEST_ASSERT_EQUAL_UINT8(0, hw.units_code);

    // Trama real GETODOMETER (0x9B) capturada: 0D 97 56 00 23 => 56747.65 km
    uint8_t payload2[] = {
        0x81,
        0x9B, 0x05, 0x0D, 0x97, 0x56, 0x00, 0x23
    };
    TEST_ASSERT_TRUE(csafe_codec::parseHardwarePayload(payload2, sizeof(payload2), hw));
    TEST_ASSERT_TRUE(hw.has_odometer);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 56747.65f, (float)hw.odometer_km);
}

void test_csafe_build_set_user_info(void) {
    uint8_t cmd[8];
    size_t len = csafe_codec::buildSetUserInfoPayload(70, 35, 1, cmd, sizeof(cmd));
    TEST_ASSERT_EQUAL_UINT32(7, len);
    TEST_ASSERT_EQUAL_HEX8(CSAFE_SETUSERINFO_CMD, cmd[0]);
    TEST_ASSERT_EQUAL_HEX8(0x05, cmd[1]);
    TEST_ASSERT_EQUAL_UINT16(70, (uint16_t)cmd[2] | ((uint16_t)cmd[3] << 8));
    TEST_ASSERT_EQUAL_HEX8(CSAFE_UNIT_KG, cmd[4]);
    TEST_ASSERT_EQUAL_UINT8(35, cmd[5]);
    TEST_ASSERT_EQUAL_UINT8(1, cmd[6]);
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    UNITY_BEGIN();
    RUN_TEST(test_csafe_encode_decode_getstatus);
    RUN_TEST(test_csafe_byte_stuffing_roundtrip);
    RUN_TEST(test_csafe_decode_buffer_overflow_protection);
    RUN_TEST(test_csafe_decode_corrupt_checksum_rejected);
    RUN_TEST(test_csafe_parse_fitlinxx_metric_units_and_high_grade);
    RUN_TEST(test_csafe_parse_fitlinxx_imperial_units);
    RUN_TEST(test_csafe_rest_state_forces_zero_speed);
    RUN_TEST(test_csafe_build_set_speed_and_incline_adaptive);
    RUN_TEST(test_csafe_real_lifefitness_clst_quickstart_frame);
    RUN_TEST(test_ftms_treadmill_data_packet_19_bytes);
    RUN_TEST(test_ftms_training_status_and_preworkout_hold);
    RUN_TEST(test_ftms_features_ranges_and_advertising);
    RUN_TEST(test_rsc_measurement_and_feature_packets);
    RUN_TEST(test_csafe_parse_real_lifefitness_hardware_info);
    RUN_TEST(test_csafe_build_set_user_info);
    return UNITY_END();
}
