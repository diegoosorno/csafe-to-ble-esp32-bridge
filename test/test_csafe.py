"""
Suite de verificacion en Python del protocolo CSAFE (FitLinxx) para
la caminadora Life Fitness CLST-DMHXX-01 (v3.0).
"""

CSAFE_EXT_FRAME_START_FLAG = 0xF0
CSAFE_FRAME_START_FLAG = 0xF1
CSAFE_FRAME_END_FLAG = 0xF2
CSAFE_BYTE_STUFFING_FLAG = 0xF3

CSAFE_GETSTATUS_CMD = 0x80
CSAFE_GETTTIME_CMD = 0xA0
CSAFE_GETHORIZONTAL_CMD = 0xA1
CSAFE_GETCALORIES_CMD = 0xA3
CSAFE_GETSPEED_CMD = 0xA5
CSAFE_GETGRADE_CMD = 0xA8
CSAFE_GETHRCUR_CMD = 0xB0

# Especificadores de unidad FitLinxx CSAFE
CSAFE_UNIT_MILE_0_01 = 0x03
CSAFE_UNIT_MPH_0_1 = 0x11
CSAFE_UNIT_KM_0_01 = 0x23
CSAFE_UNIT_METER = 0x24
CSAFE_UNIT_KMH_0_1 = 0x31
CSAFE_UNIT_KMH_0_01 = 0x32
CSAFE_UNIT_GRADE_PCT = 0x4A
CSAFE_UNIT_GRADE_PCT_0_1 = 0x4B
CSAFE_UNIT_GRADE_PCT_0_01 = 0x4C

MPH_TO_KMH = 1.60934


def calculate_checksum(buffer: bytes) -> int:
    chk = 0
    for b in buffer:
        chk ^= b
    return chk


def encode_frame(raw_payload: bytes) -> bytes:
    out = bytearray([CSAFE_FRAME_START_FLAG])
    chk = 0
    for b in raw_payload:
        chk ^= b
        if 0xF0 <= b <= 0xF3:
            out.append(CSAFE_BYTE_STUFFING_FLAG)
            out.append(b - 0xF0)
        else:
            out.append(b)

    if 0xF0 <= chk <= 0xF3:
        out.append(CSAFE_BYTE_STUFFING_FLAG)
        out.append(chk - 0xF0)
    else:
        out.append(chk)

    out.append(CSAFE_FRAME_END_FLAG)
    return bytes(out)


def decode_frame(in_frame: bytes) -> bytes:
    start_idx = next((i for i, b in enumerate(in_frame)
                      if b in (CSAFE_FRAME_START_FLAG, CSAFE_EXT_FRAME_START_FLAG)), -1)
    assert start_idx != -1, "Start flag no encontrado"

    end_idx = next((i for i in range(start_idx + 1, len(in_frame))
                    if in_frame[i] == CSAFE_FRAME_END_FLAG), -1)
    assert end_idx != -1, "End flag no encontrado"

    payload = bytearray()
    i = start_idx + 1
    while i < end_idx:
        b = in_frame[i]
        if b == CSAFE_BYTE_STUFFING_FLAG:
            i += 1
            assert i < end_idx, "Byte de escape trunco"
            payload.append(0xF0 + in_frame[i])
        else:
            payload.append(b)
        i += 1

    assert len(payload) >= 2, "Payload muy corto"
    data_payload = payload[:-1]
    assert payload[-1] == calculate_checksum(data_payload), "Checksum mismatch"
    return bytes(data_payload)


def decode_grade(raw: int, unit: int) -> float:
    if unit == CSAFE_UNIT_GRADE_PCT:
        return float(raw)
    if unit == CSAFE_UNIT_GRADE_PCT_0_01:
        return raw / 100.0
    return raw / 10.0


def decode_speed_kmh(raw: int, unit: int) -> float:
    if unit == CSAFE_UNIT_MPH_0_1:
        return (raw / 10.0) * MPH_TO_KMH
    if unit == CSAFE_UNIT_KMH_0_1:
        return raw / 10.0
    return raw / 100.0


def run_tests():
    print("=" * 60)
    print("   SUITE DE PRUEBAS PROTOCOLO CSAFE v3.0 (FitLinxx)")
    print("=" * 60)

    # Test 1: GETSTATUS
    req = bytes([CSAFE_GETSTATUS_CMD])
    frame = encode_frame(req)
    assert frame == bytes([0xF1, 0x80, 0x80, 0xF2])
    assert decode_frame(frame) == req
    print("[TEST 1] GETSTATUS Encode/Decode: OK")

    # Test 2: Byte Stuffing incluyendo checksum en rango 0xF0..0xF3
    raw_stuffed = bytes([0xF0, 0xF1, 0xF2, 0xF3, 0xF1])
    frame2 = encode_frame(raw_stuffed)
    assert decode_frame(frame2) == raw_stuffed
    print("[TEST 2] Byte-stuffing payload + checksum: OK")

    # Test 3: Respuesta con unidades FitLinxx estandar y grado > 10.0% (10.5% = 105 con 0x4B)
    resp_raw = bytes([
        0x05,                                        # IN_USE
        CSAFE_GETSPEED_CMD, 0x03, 0x69, 0x00, CSAFE_UNIT_KMH_0_1,      # 10.5 km/h
        CSAFE_GETGRADE_CMD, 0x03, 0x69, 0x00, CSAFE_UNIT_GRADE_PCT_0_1,# 10.5 %
        CSAFE_GETHORIZONTAL_CMD, 0x03, 0x92, 0x09, CSAFE_UNIT_METER,   # 2450 m
        CSAFE_GETTTIME_CMD, 0x03, 0x00, 0x15, 0x2A,                    # 00:21:42
        CSAFE_GETHRCUR_CMD, 0x01, 0x8E                                 # 142 bpm
    ])
    decoded = decode_frame(encode_frame(resp_raw))
    assert decoded == resp_raw

    raw_spd = decoded[3] | (decoded[4] << 8)
    assert abs(decode_speed_kmh(raw_spd, decoded[5]) - 10.5) < 0.01

    raw_grd = decoded[8] | (decoded[9] << 8)
    assert abs(decode_grade(raw_grd, decoded[10]) - 10.5) < 0.01

    raw_dst = decoded[13] | (decoded[14] << 8)
    assert raw_dst == 2450 and decoded[15] == CSAFE_UNIT_METER

    # Test 4: Velocidad imperial (6.0 mph con 0x11 -> ~9.656 km/h)
    assert abs(decode_speed_kmh(60, CSAFE_UNIT_MPH_0_1) - 9.656) < 0.01
    print("[TEST 3-4] Unidades FitLinxx (metrico, imperial y grado 10.5%): OK")

    print("=" * 60)
    print("   TODAS LAS PRUEBAS CSAFE v3.0 PASARON (100%)")
    print("=" * 60)


if __name__ == "__main__":
    run_tests()
