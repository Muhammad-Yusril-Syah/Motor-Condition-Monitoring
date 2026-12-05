
#ifndef NN2_TYPES_H
#define NN2_TYPES_H

#include <stdbool.h>
#include <stdint.h>

/* =====================================================
 * SHARED CONSTANTS
 * ===================================================== */

#define COLD_DEVICE_ID_LEN 16
#define COLD_ACCEL_RANGE_G 16.0f

/* =====================================================
 * COLD CHAIN PROFILE
 * ===================================================== */

typedef enum {
    PROFILE_CHILLED = 0,  // 2 - 8 degC
    PROFILE_FROZEN = 1,   // -18 - -15 degC
    PROFILE_CUSTOM = 2    // User-defined
} cold_profile_t;

/* =====================================================
 * ACCELEROMETER CALIBRATION STATUS
 * ===================================================== */

typedef enum {
    COLD_CAL_IDLE = 0,
    COLD_CAL_RUNNING = 1,
    COLD_CAL_OK = 2,
    COLD_CAL_FAIL = 3
} cold_cal_t;

/* =====================================================
 * EVENT TYPE FOR CSV LOGGING
 * ===================================================== */

typedef enum {
    COLD_EVENT_PERIODIC = 0,
    COLD_EVENT_IMPACT = 1,
    COLD_EVENT_TEMP = 2,
    COLD_EVENT_BOOT = 3
} cold_event_t;

/* =====================================================
 * RUNTIME CONFIGURATION
 * Persisted by nn2_config using NVS
 * ===================================================== */

typedef struct {
    cold_profile_t profile;

    float temp_min_c;
    float temp_max_c;
    float impact_g;

    char device_id[COLD_DEVICE_ID_LEN];

} cold_cfg_t;

/* =====================================================
 * SHARED SYSTEM STATUS
 * Used by OLED and Web Dashboard
 * ===================================================== */

typedef struct {
    /* Sensor readings */
    float temp_c;
    float hum_pct;

    /* Accelerometer readings */
    float acc_x;
    float acc_y;
    float acc_z;

    float peak_g;

    /* Event counters */
    uint32_t impact_count;
    uint32_t temp_alarm_count;

    /* Alarm states */
    bool impact_latched;
    bool alarm_temp;
    bool alarm_impact;

    /* Peripheral states */
    bool sd_ok;
    bool wifi_ok;

    /* Calibration */
    cold_cal_t cal;

    /* System information */
    uint8_t clients;
    uint32_t uptime_s;

    /* Active configuration snapshot */
    cold_profile_t profile;
    float cfg_temp_min_c;
    float cfg_temp_max_c;
    float cfg_impact_g;

} cold_status_t;

/* =====================================================
 * ENUM TO STRING HELPERS
 * ===================================================== */

static inline const char *cold_profile_name(
    cold_profile_t profile)
{
    switch (profile) {
        case PROFILE_CHILLED:
            return "Chilled";

        case PROFILE_FROZEN:
            return "Frozen";

        case PROFILE_CUSTOM:
            return "Custom";

        default:
            return "Unknown";
    }
}

static inline const char *cold_event_name(
    cold_event_t event)
{
    switch (event) {
        case COLD_EVENT_PERIODIC:
            return "periodic";

        case COLD_EVENT_IMPACT:
            return "impact";

        case COLD_EVENT_TEMP:
            return "temp_alarm";

        case COLD_EVENT_BOOT:
            return "boot";

        default:
            return "unknown";
    }
}

#endif // NN2_TYPES_H