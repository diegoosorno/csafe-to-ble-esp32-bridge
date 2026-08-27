"""
Test de verificación de la especificación Bluetooth FTMS (Fitness Machine Service 0x1826)
para la característica Treadmill Data (0x2ACD) y Control Point (0x2AD9).
"""

import struct


def build_treadmill_data_packet(
    speed_kmh: float,
    distance_meters: int,
    incline_percent: float,
    calories: int,
    heart_rate_bpm: int,
    elapsed_seconds: int,
    power_watts: int
) -> bytes:
    # Flags FTMS: 0x158C
    # Bit 0: More Data = 0 (Instantaneous Speed Present)
    # Bit 2: Total Distance = 1 (0x0004)
    # Bit 3: Inclination & Ramp = 1 (0x0008)
    # Bit 7: Expended Energy = 1 (0x0080)
    # Bit 8: Heart Rate = 1 (0x0100)
    # Bit 10: Elapsed Time = 1 (0x0400)
    # Bit 12: Force & Power = 1 (0x1000)
    flags = 0x158C

    packet = bytearray()
    # 1. Flags (uint16 Little-Endian)
    packet.extend(struct.pack("<H", flags))

    # 2. Instantaneous Speed (uint16, unidades: 0.01 km/h)
    raw_speed = int(round(speed_kmh * 100.0))
    packet.extend(struct.pack("<H", raw_speed))

    # 3. Total Distance (uint24, 3 bytes, unidades: 1 metro)
    packet.extend(struct.pack("<I", distance_meters)[:3])

    # 4. Inclination (sint16, 0.1 %) y Ramp Angle Setting (sint16, 0.1 deg)
    raw_incline = int(round(incline_percent * 10.0))
    ramp_angle = 0
    packet.extend(struct.pack("<hh", raw_incline, ramp_angle))

    # 5. Expended Energy: Total (uint16), Per Hour (uint16), Per Minute (uint8)
    hours = elapsed_seconds / 3600.0 if elapsed_seconds > 0 else 0
    cal_per_hour = int(calories / hours) if hours > 0.05 else int(calories * 10)
    cal_per_min = int(cal_per_hour / 60)
    packet.extend(struct.pack("<HHB", calories, cal_per_hour, cal_per_min))

    # 6. Heart Rate (uint8, BPM)
    packet.append(heart_rate_bpm & 0xFF)

    # 7. Elapsed Time (uint16, segundos)
    packet.extend(struct.pack("<H", elapsed_seconds))

    # 8. Force on Belt (sint16, N) y Power Output (sint16, Watts)
    force = 0
    packet.extend(struct.pack("<hh", force, power_watts))

    return bytes(packet)


def parse_treadmill_data_packet(packet: bytes):
    flags = struct.unpack_from("<H", packet, 0)[0]
    assert flags == 0x158C

    offset = 2

    # Instantaneous Speed
    raw_speed = struct.unpack_from("<H", packet, offset)[0]
    speed_kmh = raw_speed / 100.0
    offset += 2

    # Total Distance (uint24)
    dist_bytes = packet[offset:offset + 3] + b'\x00'
    dist_m = struct.unpack("<I", dist_bytes)[0]
    offset += 3

    # Inclination & Ramp Angle
    raw_inc, ramp = struct.unpack_from("<hh", packet, offset)
    incline_pct = raw_inc / 10.0
    offset += 4

    # Expended Energy (Total, Hour, Min)
    total_cal, cal_h, cal_m = struct.unpack_from("<HHB", packet, offset)
    offset += 5

    # Heart Rate
    hr = packet[offset]
    offset += 1

    # Elapsed Time
    elapsed_s = struct.unpack_from("<H", packet, offset)[0]
    offset += 2

    # Force & Power
    force, power_w = struct.unpack_from("<hh", packet, offset)
    offset += 4

    return {
        "speed_kmh": speed_kmh,
        "distance_m": dist_m,
        "incline_pct": incline_pct,
        "calories": total_cal,
        "heart_rate": hr,
        "elapsed_seconds": elapsed_s,
        "power_watts": power_w
    }


def run_tests():
    print("=" * 60)
    print("   EJECUTANDO SUITE DE PRUEBAS DE PAQUETES BLE FTMS v1.0")
    print("=" * 60)

    # Test 1: Simulación de Caminadora activa a 10.5 km/h, 3.5% inclinación, 145 BPM
    speed = 10.50
    dist_m = 2450
    incline = 3.5
    cal = 185
    hr = 145
    elapsed_s = 840  # 14 min
    power_w = 230

    pkt = build_treadmill_data_packet(speed, dist_m, incline, cal, hr, elapsed_s, power_w)
    print(f"[FTMS TEST] Paquete generado: len={len(pkt)} bytes")
    print(f"[FTMS TEST] Hexdump: {[f'0x{b:02X}' for b in pkt]}")

    parsed = parse_treadmill_data_packet(pkt)
    print(f"[FTMS TEST] Datos parseados: {parsed}")

    assert parsed["speed_kmh"] == 10.50
    assert parsed["distance_m"] == 2450
    assert parsed["incline_pct"] == 3.5
    assert parsed["calories"] == 185
    assert parsed["heart_rate"] == 145
    assert parsed["elapsed_seconds"] == 840
    assert parsed["power_watts"] == 230

    # Test 2: FTMS Control Point Responses
    # Set Speed 9.0 km/h -> raw = 900 (0x0384)
    cp_set_speed = bytes([0x02, 0x84, 0x03])
    op = cp_set_speed[0]
    raw_sp = struct.unpack_from("<H", cp_set_speed, 1)[0]
    assert raw_sp / 100.0 == 9.0
    print("[FTMS TEST] Control Point Set Speed (9.0 km/h) -> Decodificado OK")

    # Set Incline 5.0% -> raw = 50 (0x0032)
    cp_set_inc = bytes([0x03, 0x32, 0x00])
    raw_in = struct.unpack_from("<h", cp_set_inc, 1)[0]
    assert raw_in / 10.0 == 5.0
    print("[FTMS TEST] Control Point Set Incline (5.0 %) -> Decodificado OK")

    print("=" * 60)
    print("   ¡TODAS LAS PRUEBAS BLE FTMS PASARON EXITOSAMENTE (100%)!")
    print("=" * 60)


if __name__ == "__main__":
    run_tests()
