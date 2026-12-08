#pragma once

#include <stdint.h>
#include <stdbool.h>

/**
 * @file csafe_protocol.h
 * @brief Definiciones del estandar FitLinxx CSAFE (Communications Specification
 *        for Fitness Equipment) para la caminadora Life Fitness CLST-DMHXX-01.
 *        Header portable (sin dependencias de Arduino/ESP32) para firma y tests nativos.
 */

// =============================================================================
// Banderas de Delimitacion de Tramas (Frame Control Flags)
// =============================================================================
#define CSAFE_EXT_FRAME_START_FLAG  0xF0  ///< Inicio de trama extendida (con direccionamiento)
#define CSAFE_FRAME_START_FLAG      0xF1  ///< Inicio de trama estandar punto a punto
#define CSAFE_FRAME_END_FLAG        0xF2  ///< Fin de trama (Stop flag)
#define CSAFE_BYTE_STUFFING_FLAG    0xF3  ///< Bandera de escape para byte stuffing

// =============================================================================
// Codigos de Byte Stuffing
// =============================================================================
#define CSAFE_ESCAPE_F0             0x00  ///< 0xF0 codificado como 0xF3 0x00
#define CSAFE_ESCAPE_F1             0x01  ///< 0xF1 codificado como 0xF3 0x01
#define CSAFE_ESCAPE_F2             0x02  ///< 0xF2 codificado como 0xF3 0x02
#define CSAFE_ESCAPE_F3             0x03  ///< 0xF3 codificado como 0xF3 0x03

// =============================================================================
// Comandos Cortos de Control de Estado (Short Control Commands: 0x80 - 0x9F)
// =============================================================================
#define CSAFE_GETSTATUS_CMD         0x80  ///< Solicita el byte de estado del esclavo
#define CSAFE_RESET_CMD             0x81  ///< Reinicia la maquina de estados CSAFE
#define CSAFE_GOIDLE_CMD            0x82  ///< Pasa a estado Idle
#define CSAFE_GOHAVEID_CMD          0x83  ///< Notifica que se tiene identificacion de usuario
#define CSAFE_GOINUSE_CMD           0x85  ///< Inicia sesion / Pasa a estado In Use
#define CSAFE_GOFINISHED_CMD        0x86  ///< Pasa a estado Finished
#define CSAFE_GOREADY_CMD           0x87  ///< Pasa a estado Ready (estandar FitLinxx CSAFE)
#define CSAFE_BADID_CMD             0x88  ///< Notifica ID invalido (estandar FitLinxx CSAFE)

// Comandos de Informacion y Configuracion
#define CSAFE_GETVERSION_CMD        0x91  ///< Obtener version de firmware/protocolo
#define CSAFE_GETID_CMD             0x92  ///< Obtener ID del dispositivo
#define CSAFE_GETUNITS_CMD          0x93  ///< Obtener configuracion de unidades (Metrico/Imperial)
#define CSAFE_GETSERIAL_CMD         0x94  ///< Obtener numero de serie
#define CSAFE_GETODOMETER_CMD       0x9B  ///< Odometro total acumulado de la caminadora
#define CSAFE_GETERRORCODE_CMD      0x9C  ///< Codigo de error actual de la consola

// =============================================================================
// Comandos Cortos de Consulta de Datos (Data Pull Commands: 0xA0 - 0xBF)
// =============================================================================
#define CSAFE_GETTTIME_CMD          0xA0  ///< Tiempo transcurrido (3 bytes: HH, MM, SS)
#define CSAFE_GETHORIZONTAL_CMD     0xA1  ///< Distancia horizontal (2 bytes dist, 1 byte unit)
#define CSAFE_GETVERTICAL_CMD       0xA2  ///< Elevacion vertical (2 bytes, 1 byte unit)
#define CSAFE_GETCALORIES_CMD       0xA3  ///< Calorias quemadas (2 bytes kcal)
#define CSAFE_GETPROGRAM_CMD        0xA4  ///< ID de programa actual (1 byte)
#define CSAFE_GETSPEED_CMD          0xA5  ///< Velocidad actual (2 bytes speed, 1 byte unit)
#define CSAFE_GETPACE_CMD           0xA6  ///< Ritmo de paso (2 bytes pace, 1 byte unit)
#define CSAFE_GETCADENCE_CMD        0xA7  ///< Cadencia / Pasos por min (2 bytes, 1 byte unit)
#define CSAFE_GETGRADE_CMD          0xA8  ///< Inclinacion / Grado (2 bytes grade, 1 byte unit)
#define CSAFE_GETGEAR_CMD           0xA9  ///< Marcha/Nivel de resistencia (1 byte)
#define CSAFE_GETUSERINFO_CMD       0xAB  ///< Datos de usuario (peso, edad)
#define CSAFE_GETTORQUE_CMD         0xAC  ///< Torque (2 bytes, 1 byte unit)
#define CSAFE_GETHRCUR_CMD          0xB0  ///< Frecuencia cardiaca actual (1 byte BPM)
#define CSAFE_GETHRZONE_CMD         0xB2  ///< Zona de frecuencia cardiaca (1 byte)
#define CSAFE_GETMETS_CMD           0xB3  ///< Equivalente metabolico METs (2 bytes)
#define CSAFE_GETPOWER_CMD          0xB4  ///< Potencia en Vatios (2 bytes watts, 1 byte unit)
#define CSAFE_GETHRAVG_CMD          0xB5  ///< Frecuencia cardiaca promedio (1 byte BPM)
#define CSAFE_GETHRMAX_CMD          0xB6  ///< Frecuencia cardiaca maxima (1 byte BPM)

// =============================================================================
// Comandos Largos de Configuracion y Control (Long Commands: 0x01 - 0x7F)
// =============================================================================
#define CSAFE_AUTOUPLOAD_CMD        0x01  ///< Configurar subida automatica de datos
#define CSAFE_IDDIGITS_CMD          0x10  ///< Longitud de digitos de ID
#define CSAFE_SETTIME_CMD           0x11  ///< Configurar hora del reloj
#define CSAFE_SETDATE_CMD           0x12  ///< Configurar fecha
#define CSAFE_SETTIMEOUT_CMD        0x13  ///< Configurar timeout de inactividad
#define CSAFE_SETUSERCFG1_CMD       0x1A  ///< Configuracion de usuario 1
#define CSAFE_SETTWORK_CMD          0x20  ///< Configurar tiempo objetivo
#define CSAFE_SETHORIZONTAL_CMD     0x21  ///< Configurar distancia horizontal objetivo
#define CSAFE_SETVERTICAL_CMD       0x22  ///< Configurar distancia vertical objetivo
#define CSAFE_SETCALORIES_CMD       0x23  ///< Configurar calorias objetivo
#define CSAFE_SETPROGRAM_CMD        0x24  ///< Configurar programa de entrenamiento
#define CSAFE_SETSPEED_CMD          0x25  ///< Establecer velocidad objetivo (2 bytes + unit)
#define CSAFE_SETGRADE_CMD          0x28  ///< Establecer inclinacion objetivo (2 bytes + unit)
#define CSAFE_SETUSERINFO_CMD       0x2B  ///< Configurar datos de usuario (peso 2B + unit + edad + genero)
#define CSAFE_SETTARGETHR_CMD       0x30  ///< Configurar FC objetivo

// =============================================================================
// Especificadores de Unidad Estandar FitLinxx CSAFE (Unit Specifiers)
// =============================================================================
typedef enum {
    // Distancia (Imperial)
    CSAFE_UNIT_MILE             = 0x01,  ///< 1 milla
    CSAFE_UNIT_MILE_0_1         = 0x02,  ///< 0.1 milla
    CSAFE_UNIT_MILE_0_01        = 0x03,  ///< 0.01 milla
    CSAFE_UNIT_MILE_0_001       = 0x04,  ///< 0.001 milla
    CSAFE_UNIT_FEET             = 0x05,  ///< 1 pie

    // Velocidad (Imperial)
    CSAFE_UNIT_MPH              = 0x10,  ///< 1 mph
    CSAFE_UNIT_MPH_0_1          = 0x11,  ///< 0.1 mph
    CSAFE_UNIT_MPH_0_01         = 0x12,  ///< 0.01 mph

    // Distancia (Metrico)
    CSAFE_UNIT_KM               = 0x21,  ///< 1 km
    CSAFE_UNIT_KM_0_1           = 0x22,  ///< 0.1 km
    CSAFE_UNIT_KM_0_01          = 0x23,  ///< 0.01 km
    CSAFE_UNIT_METER            = 0x24,  ///< 1 metro
    CSAFE_UNIT_METER_0_1        = 0x25,  ///< 0.1 metro

    // Peso (Metrico / FitLinxx)
    CSAFE_UNIT_KG               = 0x27,  ///< 1 kg (verificado en Life Fitness CLST GETUSERINFO 0xAB)

    // Velocidad (Metrico)
    CSAFE_UNIT_KMH              = 0x30,  ///< 1 km/h
    CSAFE_UNIT_KMH_0_1          = 0x31,  ///< 0.1 km/h
    CSAFE_UNIT_KMH_0_01         = 0x32,  ///< 0.01 km/h

    // Inclinacion / Grado (FitLinxx CSAFE: 0x4A=1%, 0x4B=0.01%, 0x4C=0.1%)
    CSAFE_UNIT_GRADE_PCT        = 0x4A,  ///< 1 % grade (0 decimales)
    CSAFE_UNIT_GRADE_PCT_0_01   = 0x4B,  ///< 0.01 % grade (2 decimales)
    CSAFE_UNIT_GRADE_PCT_0_1    = 0x4C,  ///< 0.1 % grade (1 decimal - Life Fitness CLST)

    // Fallback simplificado (compatibilidad con simuladores legacy)
    CSAFE_UNIT_LEGACY_MPH_0_01  = 0x00
} CSAFE_UnitSpecifier_t;

// =============================================================================
// Mascaras y Enums del Byte de Estado del Esclavo (Slave Status Byte)
// =============================================================================
#define CSAFE_STATUS_STATE_MASK     0x0F  ///< Bits 0-3: Estado de la maquina
#define CSAFE_STATUS_PREV_MASK      0x30  ///< Bits 4-5: Estado de la trama previa
#define CSAFE_STATUS_TOGGLE_MASK    0x80  ///< Bit 7: Alternador de trama

typedef enum {
    CSAFE_STATE_ERROR       = 0x00,  ///< Error o falla del equipo
    CSAFE_STATE_READY       = 0x01,  ///< Lista / Esperando usuario
    CSAFE_STATE_IDLE        = 0x02,  ///< En reposo / Modo espera
    CSAFE_STATE_HAVE_ID     = 0x03,  ///< ID de usuario registrado
    CSAFE_STATE_IN_USE      = 0x05,  ///< En uso / Entrenamiento activo
    CSAFE_STATE_PAUSE       = 0x06,  ///< Pausada
    CSAFE_STATE_FINISH      = 0x07,  ///< Entrenamiento finalizado
    CSAFE_STATE_MANUAL      = 0x08,  ///< Modo manual
    CSAFE_STATE_OFFLINE     = 0x09   ///< Desconectada
} CSAFE_MachineState_t;

typedef enum {
    CSAFE_PREV_OK           = 0x00,  ///< Trama anterior aceptada y procesada OK
    CSAFE_PREV_REJECT       = 0x01,  ///< Trama anterior rechazada
    CSAFE_PREV_BAD          = 0x02,  ///< Trama anterior con formato o checksum invalido
    CSAFE_PREV_NOT_READY    = 0x03   ///< Caminadora ocupada, no lista
} CSAFE_PrevFrameStatus_t;

// =============================================================================
// Estructura de Telemetria Completa de la Caminadora
// =============================================================================
typedef struct {
    // Metricas de Rendimiento en Tiempo Real
    float speed_kmh;                     ///< Velocidad en km/h
    float speed_mph;                     ///< Velocidad en mph
    float incline_percent;               ///< Inclinacion en porcentaje (%)
    float distance_km;                   ///< Distancia acumulada en km
    float distance_miles;                ///< Distancia acumulada en millas
    uint32_t distance_meters;            ///< Distancia acumulada en metros

    // Tiempo de Entrenamiento
    uint8_t time_hours;                  ///< Horas transcurridas
    uint8_t time_minutes;                ///< Minutos transcurridos
    uint8_t time_seconds;                ///< Segundos transcurridos
    uint32_t total_time_seconds;         ///< Tiempo total en segundos

    // Calorias y Biometria
    uint16_t calories;                   ///< Calorias quemadas (kcal)
    uint8_t heart_rate_bpm;              ///< Frecuencia cardiaca actual (BPM)
    uint16_t cadence_spm;                ///< Cadencia / Pasos por minuto (SPM)
    uint16_t power_watts;                ///< Potencia en Watts
    uint8_t program_id;                  ///< Programa de entrenamiento activo

    // Codigos de unidad detectados en consola (diagnostico y adaptacion automatica)
    uint8_t last_speed_unit;             ///< Ultimo byte de unidad reportado en GETSPEED
    uint8_t last_grade_unit;             ///< Ultimo byte de unidad reportado en GETGRADE
    uint8_t last_distance_unit;          ///< Ultimo byte de unidad reportado en GETHORIZONTAL

    // Estado Operativo de la Caminadora
    CSAFE_MachineState_t state;          ///< Estado actual de la maquina
    CSAFE_PrevFrameStatus_t prev_status; ///< Estado de la trama previa
    bool frame_toggle;                   ///< Bit toggle de trama
    const char* state_str;               ///< Representacion en texto legible del estado

    // Diagnostico del Enlace Serial
    bool is_connected;                   ///< Enlace de comunicacion activo con la caminadora
    bool is_simulated;                   ///< true si la telemetria proviene del simulador interno
    uint32_t last_packet_time_ms;        ///< Timestamp millis() del ultimo paquete valido recibido
    uint32_t frames_sent;                ///< Contador de tramas transmitidas
    uint32_t frames_received;            ///< Contador de tramas validas recibidas
    uint32_t checksum_errors;            ///< Contador de errores de checksum
    uint32_t timeouts;                   ///< Contador de timeouts sin respuesta
} TreadmillTelemetry_t;

// =============================================================================
// Informacion de Hardware y Capacidades Detectadas por CSAFE
// =============================================================================
typedef struct {
    bool     has_version;
    uint8_t  mfg_id;          ///< Fabricante FitLinxx (ej. 0x09 = Life Fitness)
    uint8_t  cid;             ///< Tipo de maquina (ej. 0x02 = Treadmill)
    uint8_t  model;           ///< Codigo de modelo (ej. 0x29 = CLST)
    uint8_t  version;         ///< Version mayor (ej. 1)
    uint8_t  release;         ///< Release/revision (ej. 90 -> v1.90)

    bool     has_units;
    uint8_t  units_code;      ///< 0x00 = Metrico, 0x01 = Imperial

    bool     has_serial;
    char     serial_str[24];  ///< Numero de serie ASCII o "(No grabado)"

    bool     has_odometer;
    uint32_t odometer_raw;
    uint8_t  odometer_unit;
    double   odometer_km;     ///< Odometro acumulado de fabrica en km

    bool     has_program;
    uint8_t  program_id;
    uint8_t  program_level;

    // Capacidades CSAFE detectadas en vivo
    bool     cap_probed;
    bool     cap_version;
    bool     cap_units;
    bool     cap_serial;
    bool     cap_odometer;
    bool     cap_program;
    bool     cap_speed;
    bool     cap_grade;
    bool     cap_time;
    bool     cap_distance;
    bool     cap_calories;
    bool     cap_heart_rate;
    bool     cap_power;
    bool     cap_mets;
    bool     cap_pace;
    bool     cap_cadence;
    bool     cap_vertical;
    bool     cap_error_code;
} TreadmillHardwareInfo_t;

static inline const char* csafe_mfg_to_string(uint8_t mfg_id) {
    switch (mfg_id) {
        case 0x01: return "StairMaster";
        case 0x02: return "True Fitness";
        case 0x03: return "Cybex";
        case 0x05: return "Precor";
        case 0x09: return "Life Fitness";
        case 0x0A: return "Star Trac";
        case 0x16: return "Concept2";
        default:   return "Desconocido";
    }
}

static inline const char* csafe_cid_to_string(uint8_t cid) {
    switch (cid) {
        case 0x01: return "StairClimber";
        case 0x02: return "Treadmill";
        case 0x03: return "Bike";
        case 0x04: return "Rower";
        case 0x05: return "Elliptical";
        default:   return "Fitness Equipment";
    }
}

static inline const char* csafe_state_to_string(CSAFE_MachineState_t state) {
    switch (state) {
        case CSAFE_STATE_ERROR:   return "ERROR";
        case CSAFE_STATE_READY:   return "READY";
        case CSAFE_STATE_IDLE:    return "IDLE";
        case CSAFE_STATE_HAVE_ID: return "HAVE_ID";
        case CSAFE_STATE_IN_USE:  return "IN_USE";
        case CSAFE_STATE_PAUSE:   return "PAUSE";
        case CSAFE_STATE_FINISH:  return "FINISH";
        case CSAFE_STATE_MANUAL:  return "MANUAL";
        case CSAFE_STATE_OFFLINE: return "OFFLINE";
        default:                  return "UNKNOWN";
    }
}

static inline const char* csafe_prev_status_to_string(CSAFE_PrevFrameStatus_t st) {
    switch (st) {
        case CSAFE_PREV_OK:        return "OK";
        case CSAFE_PREV_REJECT:    return "REJECT";
        case CSAFE_PREV_BAD:       return "BAD";
        case CSAFE_PREV_NOT_READY: return "NOT_READY";
        default:                   return "UNKNOWN";
    }
}
