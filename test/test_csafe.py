"""
Test de verificación del protocolo CSAFE para caminadora Life Fitness CLST-DMHXX-01
"""

CSAFE_EXT_FRAME_START_FLAG = 0xF0
CSAFE_FRAME_START_FLAG = 0xF1
CSAFE_FRAME_END_FLAG = 0xF2
CSAFE_BYTE_STUFFING_FLAG = 0xF3

CSAFE_GETSTATUS_CMD = 0x80
CSAFE_GETSPEED_CMD = 0xA5
CSAFE_GETGRADE_CMD = 0xA8
CSAFE_GETTTIME_CMD = 0xA0
CSAFE_GETHORIZONTAL_CMD = 0xA1
CSAFE_GETCALORIES_CMD = 0xA3
CSAFE_GETHRCUR_CMD = 0xB0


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
    # Localizar start
    start_idx = -1
    for i, b in enumerate(in_frame):
        if b in (CSAFE_FRAME_START_FLAG, CSAFE_EXT_FRAME_START_FLAG):
            start_idx = i
            break
    assert start_idx != -1, "Start flag no encontrado"

    # Localizar end
    end_idx = -1
    for i in range(start_idx + 1, len(in_frame)):
        if in_frame[i] == CSAFE_FRAME_END_FLAG:
            end_idx = i
            break
    assert end_idx != -1, "End flag no encontrado"

    # Destuffing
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
    received_chk = payload[-1]
    computed_chk = calculate_checksum(data_payload)
    assert received_chk == computed_chk, f"Checksum mismatch: recv=0x{received_chk:02X}, calc=0x{computed_chk:02X}"

    return bytes(data_payload)


def run_tests():
    print("=" * 60)
    print("   EJECUTANDO SUITE DE PRUEBAS DEL PROTOCOLO CSAFE")
    print("=" * 60)

    # Test 1: GETSTATUS
    req = bytes([CSAFE_GETSTATUS_CMD])
    frame = encode_frame(req)
    print(f"[TEST 1] Encode GETSTATUS: {[f'0x{b:02X}' for b in frame]}")
    assert frame == bytes([0xF1, 0x80, 0x80, 0xF2])
    decoded = decode_frame(frame)
    assert decoded == req
    print("[TEST 1] GETSTATUS Encode/Decode: OK")

    # Test 2: Byte Stuffing
    raw_stuffed = bytes([0xF0, 0xF1, 0xF2, 0xF3, 0x12, 0x34])
    frame2 = encode_frame(raw_stuffed)
    print(f"[TEST 2] Encode con Bytes Especiales: {[f'0x{b:02X}' for b in frame2]}")
    decoded2 = decode_frame(frame2)
    assert decoded2 == raw_stuffed
    print("[TEST 2] Byte-stuffing bidireccional: OK")

    # Test 3: Simulación de Respuesta de Caminadora
    # Status: 0x05 (In Use)
    # GETSPEED: 8.50 km/h (850 = 0x0352) -> 0xA5 0x03 0x52 0x03 0x01
    # GETGRADE: 4.0 % (40 = 0x0028) -> 0xA8 0x03 0x28 0x00 0x01
    # GETTTIME: 00:21:42 -> 0xA0 0x03 0x00 0x15 0x2A
    # GETHRCUR: 142 bpm -> 0xB0 0x01 0x8E
    resp_raw = bytes([
        0x05,                          # In Use
        0xA5, 0x03, 0x52, 0x03, 0x01,  # Speed 8.50 km/h
        0xA8, 0x03, 0x28, 0x00, 0x01,  # Incline 4.0%
        0xA0, 0x03, 0x00, 0x15, 0x2A,  # Time 00:21:42
        0xB0, 0x01, 0x8E               # Heart Rate 142 bpm
    ])
    resp_frame = encode_frame(resp_raw)
    decoded_resp = decode_frame(resp_frame)
    assert decoded_resp == resp_raw

    # Parsing
    status = decoded_resp[0]
    state = status & 0x0F
    assert state == 0x05
    print(f"[TEST 3] Estado de Máquina: IN_USE (0x05) -> OK")

    raw_speed = decoded_resp[3] | (decoded_resp[4] << 8)
    speed_kmh = raw_speed / 100.0
    print(f"[TEST 3] Velocidad decodificada: {speed_kmh:.2f} km/h -> OK")
    assert speed_kmh == 8.50

    raw_incline = decoded_resp[8] | (decoded_resp[9] << 8)
    incline = raw_incline / 10.0
    print(f"[TEST 3] Inclinación decodificada: {incline:.1f} % -> OK")
    assert incline == 4.0

    time_str = f"{decoded_resp[13]:02d}:{decoded_resp[14]:02d}:{decoded_resp[15]:02d}"
    print(f"[TEST 3] Tiempo decodificado: {time_str} -> OK")
    assert time_str == "00:21:42"

    hr = decoded_resp[18]
    print(f"[TEST 3] Frecuencia Cardíaca decodificada: {hr} bpm -> OK")
    assert hr == 142

    print("=" * 60)
    print("   ¡TODAS LAS PRUEBAS UNITARIAS PASARON EXITOSAMENTE (100%)!")
    print("=" * 60)


if __name__ == "__main__":
    run_tests()
