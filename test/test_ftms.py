"""
Test de verificación de la especificación Bluetooth FTMS (v1.0)
con formato de paquete seguro para MTU de 20 bytes (Flags: 0x058C).
"""

import struct


def build_treadmill_data_packet(
    speed_kmh: float,
    distance_meters: int,
    incline_percent: float,
    calories: int,
    heart_rate_bpm: int,
    elapsed_seconds: int,
    is_at_rest: bool = False
) -> bytes:
    # Flags FTMS: 0x058C (19 bytes total, estrictamente <= 20 bytes para evitar truncado BLE)
    # Bit 0: More Data = 0 (Instantaneous Speed Present)
    # Bit 2: Total Distance = 1 (0x0004) -> 3 bytes
    # Bit 3: Inclination & Ramp = 1 (0x0008) -> 4 bytes
    # Bit 7: Expended Energy = 1 (0x0080) -> 5 bytes
    # Bit 8: Heart Rate = 1 (0x0100) -> 1 byte
    # Bit 10: Elapsed Time = 1 (0x0400) -> 2 bytes
    flags = 0x058C

    packet = bytearray()
    # 1. Flags (uint16 Little-Endian)
    packet.extend(struct.pack("<H", flags))

    # 2. Instantaneous Speed (uint16, unidades: 0.01 km/h)
    eff_speed = 0.0 if is_at_rest else speed_kmh
    raw_speed = int(round(eff_speed * 100.0))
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

    return bytes(packet)


def parse_treadmill_data_packet(packet: bytes):
    flags = struct.unpack_from("<H", packet, 0)[0]
    assert flags == 0x058C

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

    return {
        "speed_kmh": speed_kmh,
        "distance_m": dist_m,
        "incline_pct": incline_pct,
        "calories": total_cal,
        "heart_rate": hr,
        "elapsed_seconds": elapsed_s
    }


def run_tests():
    print("=" * 60)
    print("   EJECUTANDO SUITE DE PRUEBAS DE PAQUETES BLE FTMS v2.1")
    print("=" * 60)

    # Test 1: Paquete en carrera activa (10.5 km/h, 3.5%, 145 BPM)
    pkt = build_treadmill_data_packet(10.50, 2450, 3.5, 185, 145, 840, is_at_rest=False)
    print(f"[FTMS TEST] Paquete carrera: len={len(pkt)} bytes (Debe ser exactamente 19 bytes)")
    assert len(pkt) == 19, f"Error: longitud esperada 19 bytes, obtenido {len(pkt)}"

    parsed = parse_treadmill_data_packet(pkt)
    print(f"[FTMS TEST] Datos parseados: {parsed}")
    assert parsed["speed_kmh"] == 10.50
    assert parsed["distance_m"] == 2450
    assert parsed["incline_pct"] == 3.5
    assert parsed["calories"] == 185
    assert parsed["heart_rate"] == 145
    assert parsed["elapsed_seconds"] == 840

    # Test 2: Paquete en reposo (debe ser estrictamente 0.00 km/h)
    pkt_rest = build_treadmill_data_packet(10.50, 0, 0.0, 0, 72, 0, is_at_rest=True)
    parsed_rest = parse_treadmill_data_packet(pkt_rest)
    assert parsed_rest["speed_kmh"] == 0.00
    print("[FTMS TEST] Velocidad en reposo: 0.00 km/h (Evita alerta Kinni) -> OK")

    # Test 3: Supported Speed Range (0x2AD4)
    speed_range = bytes([0x50, 0x00, 0xD0, 0x07, 0x0A, 0x00])
    min_spd, max_spd, step_spd = struct.unpack("<HHH", speed_range)
    print(f"[FTMS TEST] Speed Range: Min={min_spd/100.0} km/h, Max={max_spd/100.0} km/h, Step={step_spd/100.0} km/h")
    assert min_spd == 80 and max_spd == 2000 and step_spd == 10

    # Test 4: Supported Inclination Range (0x2AD5)
    incline_range = bytes([0x00, 0x00, 0x96, 0x00, 0x05, 0x00])
    min_inc, max_inc, step_inc = struct.unpack("<hhH", incline_range)
    print(f"[FTMS TEST] Incline Range: Min={min_inc/10.0} %, Max={max_inc/10.0} %, Step={step_inc/10.0} %")
    assert min_inc == 0 and max_inc == 150 and step_inc == 5

    print("=" * 60)
    print("   ¡TODAS LAS PRUEBAS BLE FTMS v2.1 PASARON AL 100%!")
    print("=" * 60)


if __name__ == "__main__":
    run_tests()
