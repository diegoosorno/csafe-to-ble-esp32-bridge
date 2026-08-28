#pragma once

#include <stdint.h>
#include <stdbool.h>

/**
 * @file csafe_protocol.h
 * @brief Definición del estándar CSAFE (Communications Specification for Fitness Equipment)
 *        para la caminadora Life Fitness CLST-DMHXX-01 y microcontrolador ESP32.
 */

// =============================================================================
// Banderas de Delimitación de Tramas (Frame Control Flags)
// =============================================================================
#define CSAFE_EXT_FRAME_START_FLAG  0xF0  ///< Inicio de trama extendida (con direccionamiento)
#define CSAFE_FRAME_START_FLAG      0xF1  ///< Inicio de trama estándar punto a punto
#define CSAFE_FRAME_END_FLAG        0xF2  ///< Fin de trama (Stop flag)
#define CSAFE_BYTE_STUFFING_FLAG    0xF3  ///< Bandera de escape para byte stuffing

// =============================================================================
// Códigos de Byte Stuffing
// =============================================================================
#define CSAFE_ESCAPE_F0             0x00  ///< 0xF0 codificado como 0xF3 0x00
#define CSAFE_ESCAPE_F1             0x01  ///< 0xF1 codificado como 0xF3 0x01
#define CSAFE_ESCAPE_F2             0x02  ///< 0xF2 codificado como 0xF3 0x02
#define CSAFE_ESCAPE_F3             0x03  ///< 0xF3 codificado como 0xF3 0x03

// =============================================================================
// Comandos Cortos de Control de Estado (Short Control Commands: 0x80 - 0x9F)
// =============================================================================
#define CSAFE_GETSTATUS_CMD         0x80  ///< Solicita el byte de estado del esclavo
#define CSAFE_RESET_CMD             0x81  ///< Reinicia la máquina de estados CSAFE
#define CSAFE_GOIDLE_CMD            0x82  ///< Pasa a estado Idle
#define CSAFE_GOHAVEID_CMD          0x83  ///< Notifica que se tiene identificación de usuario
#define CSAFE_GOINUSE_CMD           0x85  ///< Inicia sesión / Pasa a estado In Use
#define CSAFE_GOPAUSE_CMD           0x87  ///< Pasa a estado Pause
#define CSAFE_GOFINISHED_CMD        0x86  ///< Pasa a estado Finished
#define CSAFE_START_CMD             0x88  ///< Iniciar entrenamiento / motor
#define CSAFE_PAUSE_CMD             0x89  ///< Pausar
#define CSAFE_STOP_CMD              0x8A  ///< Detener

// Comandos de Información y Configuración
#define CSAFE_GETVERSION_CMD        0x91  ///< Obtener versión de firmware/protocolo
#define CSAFE_GETID_CMD             0x92  ///< Obtener ID del dispositivo
#define CSAFE_GETUNITS_CMD          0x93  ///< Obtener configuración de unidades (Métrico/Imperial)
#define CSAFE_GETSERIAL_CMD         0x94  ///< Obtener número de serie
#define CSAFE_GETODOMETER_CMD       0x9B  ///< Odómetro total acumulado de la caminadora
#define CSAFE_GETERRORCODE_CMD      0x9C  ///< Código de error actual de la consola

// =============================================================================
// Comandos Cortos de Consulta de Datos (Data Pull Commands: 0xA0 - 0xBF)
// =============================================================================
#define CSAFE_GETTTIME_CMD          0xA0  ///< Tiempo transcurrido (3 bytes: HH, MM, SS)
#define CSAFE_GETHORIZONTAL_CMD     0xA1  ///< Distancia horizontal (2 bytes dist, 1 byte unit)
#define CSAFE_GETVERTICAL_CMD       0xA2  ///< Elevación vertical (2 bytes, 1 byte unit)
#define CSAFE_GETCALORIES_CMD       0xA3  ///< Calorías quemadas (2 bytes kcal)
#define CSAFE_GETPROGRAM_CMD        0xA4  ///< ID de programa actual (1 byte)
#define CSAFE_GETSPEED_CMD          0xA5  ///< Velocidad actual (2 bytes speed, 1 byte unit)
#define CSAFE_GETPACE_CMD           0xA6  ///< Ritmo de paso (2 bytes pace, 1 byte unit)
#define CSAFE_GETCADENCE_CMD        0xA7  ///< Cadencia / Pasos por min (2 bytes, 1 byte unit)
#define CSAFE_GETGRADE_CMD          0xA8  ///< Inclinación / Grado (2 bytes grade, 1 byte unit)
#define CSAFE_GETGEAR_CMD           0xA9  ///< Marcha/Nivel de resistencia (1 byte)
#define CSAFE_GETUSERINFO_CMD       0xAB  ///< Datos de usuario (peso, edad)
#define CSAFE_GETTORQUE_CMD         0xAC  ///< Torque (2 bytes, 1 byte unit)
#define CSAFE_GETHRCUR_CMD          0xB0  ///< Frecuencia cardíaca actual (1 byte BPM)
#define CSAFE_GETHRZONE_CMD         0xB2  ///< Zona de frecuencia cardíaca (1 byte)
#define CSAFE_GETMETS_CMD           0xB3  ///< Equivalente metabólico METs (2 bytes)
#define CSAFE_GETPOWER_CMD          0xB4  ///< Potencia en Vatios (2 bytes watts, 1 byte unit)
#define CSAFE_GETHRAVG_CMD          0xB5  ///< Frecuencia cardíaca promedio (1 byte BPM)
#define CSAFE_GETHRMAX_CMD          0xB6  ///< Frecuencia cardíaca máxima (1 byte BPM)

// =============================================================================
// Comandos Largos de Configuración y Control (Long Commands: 0x20 - 0x7F)
// =============================================================================
#define CSAFE_AUTOUPLOAD_CMD        0x10  ///< Configurar subida automática de datos
#define CSAFE_IDDIGITS_CMD          0x11  ///< Longitud de dígitos de ID
#define CSAFE_SETTIME_CMD           0x12  ///< Configurar hora del reloj
#define CSAFE_SETDATE_CMD           0x13  ///< Configurar fecha
#define CSAFE_SETTIMEOUT_CMD        0x14  ///< Configurar timeout de inactividad
#define CSAFE_SETUSERCFG1_CMD       0x20  ///< Configuración de usuario 1
#define CSAFE_SETUSERINFO_CMD       0x21  ///< Configurar peso y edad del usuario
#define CSAFE_SETTARGETHR_CMD       0x22  ///< Configurar FC objetivo
#define CSAFE_SETCALORIES_CMD       0x23  ///< Configurar calorías objetivo
#define CSAFE_SETPROGRAM_CMD        0x24  ///< Configurar programa de entrenamiento
#define CSAFE_SETSPEED_CMD          0x25  ///< Establecer velocidad objetivo (2 bytes + unit)
#define CSAFE_SETGRADE_CMD          0x28  ///< Establecer inclinación objetivo (2 bytes + unit)

// =============================================================================
// Máscaras y Enums del Byte de Estado del Esclavo (Slave Status Byte)
// =============================================================================
#define CSAFE_STATUS_STATE_MASK     0x0F  ///< Bits 0-3: Estado de la máquina
#define CSAFE_STATUS_PREV_MASK      0x30  ///< Bits 4-5: Estado de la trama previa
#define CSAFE_STATUS_TOGGLE_MASK    0x80  ///< Bit 7: Alternador de trama

/**
 * @brief Estados posibles de la máquina de estados de la caminadora.
 */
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

/**
 * @brief Estado de procesamiento de la trama anterior reportado por la caminadora.
 */
typedef enum {
    CSAFE_PREV_OK           = 0x00,  ///< Trama anterior aceptada y procesada OK
    CSAFE_PREV_REJECT       = 0x01,  ///< Trama anterior rechazada
    CSAFE_PREV_BAD          = 0x02,  ///< Trama anterior con formato o checksum inválido
    CSAFE_PREV_NOT_READY    = 0x03   ///< Caminadora ocupada, no lista
} CSAFE_PrevFrameStatus_t;

/**
 * @brief Códigos de Unidades de Distancia / Velocidad estándar CSAFE.
 */
typedef enum {
    CSAFE_UNIT_MILE         = 0x00,  ///< Millas / mph
    CSAFE_UNIT_KM           = 0x01,  ///< Kilómetros / km/h
    CSAFE_UNIT_METER        = 0x02,  ///< Metros
    CSAFE_UNIT_FEET         = 0x03   ///< Pies
} CSAFE_UnitCode_t;

// =============================================================================
// Estructura de Telemetría Completa de la Caminadora
// =============================================================================
typedef struct {
    // Métricas de Rendimiento en Tiempo Real
    float speed_kmh;                 ///< Velocidad en km/h
    float speed_mph;                 ///< Velocidad en mph
    float incline_percent;           ///< Inclinación en porcentaje (%)
    float distance_km;               ///< Distancia acumulada en km
    float distance_miles;            ///< Distancia acumulada en millas
    uint32_t distance_meters;        ///< Distancia acumulada en metros
    
    // Tiempo de Entrenamiento
    uint8_t time_hours;              ///< Horas transcurridas
    uint8_t time_minutes;            ///< Minutos transcurridos
    uint8_t time_seconds;            ///< Segundos transcurridos
    uint32_t total_time_seconds;     ///< Tiempo total en segundos
    
    // Calorías y Biometría
    uint16_t calories;               ///< Calorías quemadas (kcal)
    uint8_t heart_rate_bpm;          ///< Frecuencia cardíaca actual (BPM)
    uint16_t cadence_spm;            ///< Cadencia / Pasos por minuto (SPM)
    uint16_t power_watts;            ///< Potencia en Watts
    uint8_t program_id;              ///< Programa de entrenamiento activo
    
    // Estado Operativo de la Caminadora
    CSAFE_MachineState_t state;      ///< Estado actual de la máquina
    CSAFE_PrevFrameStatus_t prev_status; ///< Estado de la trama previa
    bool frame_toggle;               ///< Bit toggle de trama
    const char* state_str;           ///< Representación en texto legible del estado
    
    // Diagnóstico del Enlace Serial
    bool is_connected;               ///< Enlace de comunicación activo con la caminadora
    uint32_t last_packet_time_ms;    ///< Timestamp millis() del último paquete válido recibido
    uint32_t frames_sent;            ///< Contador de tramas transmitidas
    uint32_t frames_received;        ///< Contador de tramas válidas recibidas
    uint32_t checksum_errors;        ///< Contador de errores de checksum
    uint32_t timeouts;               ///< Contador de timeouts sin respuesta
} TreadmillTelemetry_t;

/**
 * @brief Convierte un código de estado de máquina a texto descriptivo.
 */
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
