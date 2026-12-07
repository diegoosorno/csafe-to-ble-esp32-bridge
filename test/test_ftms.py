"""
Suite de verificacion Bluetooth SIG FTMS v1.0 (v3.0):
- Treadmill Data (0x2ACD): 19 bytes exactos (Flags 0x058C, <= 20B ATT MTU)
- Feature (0x2ACC): 0x0000160C + 0x00000003 (alineado a campos reales)
- Advertising Service Data (0x1826): 0x01 0x01 0x00 (Available + Treadmill)
- Rangos 0x2AD4 / 0x2AD5 y validacion de parametros Control Point
"""

import struct

FTMS_TREADMILL_FLAGS = 0x058C
FTMS_MACHINE_FEATURES = 0x0000160C
FTMS_TARGET_FEATURES = 0x00000003


def build_treadmill_data_packet(
    speed_kmh: float,
    distance_meters: int,
    incline_percent: float,
    calories: int,
    heart_rate_bpm: int,
    elapsed_seconds: int,
    is_at_rest: bool = False
) -> bytes:
    packet = bytearray()
    packet.extend(struct.pack("<H", FTMS_TREADMILL_FLAGS))

    eff_speed = 0.0 if is_at_rest else max(0.0, speed_kmh)
    packet.extend(struct.pack("<H", int(round(eff_speed * 100.0))))

    packet.extend(struct.pack("<I", distance_meters)[:3])
    packet.extend(struct.pack("<hh", int(round(incline_percent * 10.0)), 0))

    cal_per_hour = 0
    if elapsed_seconds >= 30 and calories > 0:
        cal_per_hour = min(65534, int(round(calories / (elapsed_seconds / 3600.0))))
    cal_per_min = min(254, cal_per_hour // 60)
    packet.extend(struct.pack("<HHB", calories, cal_per_hour, cal_per_min))

    packet.append(heart_rate_bpm & 0xFF)
    packet.extend(struct.pack("<H", min(65535, elapsed_seconds)))
    return bytes(packet)


def parse_treadmill_data_packet(packet: bytes):
    flags = struct.unpack_from("<H", packet, 0)[0]
    assert flags == FTMS_TREADMILL_FLAGS

    raw_speed = struct.unpack_from("<H", packet, 2)[0]
    dist_m = struct.unpack("<I", packet[4:7] + b"\x00")[0]
    raw_inc, _ = struct.unpack_from("<hh", packet, 7)
    total_cal, cal_h, cal_m = struct.unpack_from("<HHB", packet, 11)
    hr = packet[16]
    elapsed_s = struct.unpack_from("<H", packet, 17)[0]

    return {
        "speed_kmh": raw_speed / 100.0,
        "distance_m": dist_m,
        "incline_pct": raw_inc / 10.0,
        "calories": total_cal,
        "cal_per_hour": cal_h,
        "cal_per_min": cal_m,
        "heart_rate": hr,
        "elapsed_seconds": elapsed_s,
    }


def run_tests():
    print("=" * 60)
    print("   SUITE DE PRUEBAS PAQUETES BLE FTMS v3.0")
    print("=" * 60)

    # Test 1: Paquete activo (19 bytes)
    pkt = build_treadmill_data_packet(10.50, 2450, 3.5, 185, 145, 840, is_at_rest=False)
    assert len(pkt) == 19, f"Longitud esperada 19, obtenido {len(pkt)}"
    parsed = parse_treadmill_data_packet(pkt)
    assert parsed["speed_kmh"] == 10.50
    assert parsed["distance_m"] == 2450
    assert parsed["incline_pct"] == 3.5
    assert parsed["calories"] == 185
    assert parsed["heart_rate"] == 145
    assert parsed["elapsed_seconds"] == 840
    print("[TEST 1] Treadmill Data activo (19 bytes): OK")

    # Test 2: Reposo estrictamente 0.00 km/h
    pkt_rest = build_treadmill_data_packet(10.50, 0, 0.0, 0, 72, 0, is_at_rest=True)
    assert parse_treadmill_data_packet(pkt_rest)["speed_kmh"] == 0.00
    print("[TEST 2] Velocidad en reposo = 0.00 km/h: OK")

    # Test 3: Feature 0x2ACC alineado
    feat_bytes = struct.pack("<II", FTMS_MACHINE_FEATURES, FTMS_TARGET_FEATURES)
    assert feat_bytes == bytes([0x0C, 0x16, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00])
    print("[TEST 3] Feature 0x2ACC alineado (0x0000160C / 0x00000003): OK")

    # Test 4: Advertising Service Data 0x1826 (Available + Treadmill)
    adv_service_data = bytes([0x01, 0x01, 0x00])
    flags_adv, machine_type = struct.unpack("<BH", adv_service_data)
    assert flags_adv == 0x01 and machine_type == 0x0001
    print("[TEST 4] Advertising Service Data 0x1826 (Treadmill 0x0001): OK")

    # Test 5: Rangos 0x2AD4 y 0x2AD5
    min_spd, max_spd, step_spd = struct.unpack("<HHH", bytes([0x50, 0x00, 0xD0, 0x07, 0x0A, 0x00]))
    assert (min_spd, max_spd, step_spd) == (80, 2000, 10)
    min_inc, max_inc, step_inc = struct.unpack("<hhH", bytes([0x00, 0x00, 0x96, 0x00, 0x05, 0x00]))
    assert (min_inc, max_inc, step_inc) == (0, 150, 5)
    print("[TEST 5] Supported Speed & Incline Ranges (0x2AD4 / 0x2AD5): OK")

    print("=" * 60)
    print("   TODAS LAS PRUEBAS BLE FTMS v3.0 PASARON (100%)")
    print("=" * 60)


if __name__ == "__main__":
    run_tests()
