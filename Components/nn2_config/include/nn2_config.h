#ifndef NN2_CONFIG_H
#define NN2_CONFIG_H

#include "esp_err.h"
#include "nn2_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Load persisted runtime configuration from NVS, or initialize defaults. */
esp_err_t nn2_config_init(void);

/** Copy the current runtime configuration into out. */
esp_err_t nn2_config_get(cold_cfg_t *out);

/** Validate, persist, then activate a new runtime configuration. */
esp_err_t nn2_config_set(const cold_cfg_t *cfg);

/** Apply the built-in temperature limits for Chilled or Frozen profiles. */
void nn2_config_apply_preset(cold_cfg_t *cfg, cold_profile_t profile);

/** Read the saved accelerometer offsets (g). Missing keys return zero offsets. */
esp_err_t nn2_config_get_cal(float *ox, float *oy, float *oz);

/** Validate and persist accelerometer offsets (g), each limited to +/-4 g. */
esp_err_t nn2_config_set_cal(float ox, float oy, float oz);

#ifdef __cplusplus
}
#endif

#endif /* NN2_CONFIG_H */
