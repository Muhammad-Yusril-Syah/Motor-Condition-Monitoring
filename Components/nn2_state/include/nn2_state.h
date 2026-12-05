#ifndef NN2_STATE_H
#define NN2_STATE_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "nn2_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Create the shared-state mutex and initialize the default status. */
esp_err_t nn2_state_init(void);

/** Lock/unlock the shared status. Always pair these calls. */
void nn2_state_lock(void);
void nn2_state_unlock(void);

/**
 * Return the shared status pointer.
 * IMPORTANT: Call only while holding nn2_state_lock().
 */
cold_status_t *nn2_state_mut(void);

/** Copy a consistent snapshot of the shared status. */
void nn2_state_get(cold_status_t *out);

/** Set Unix epoch seconds received from the browser/dashboard. */
void nn2_state_set_epoch(int64_t epoch_s);

/** Return current Unix epoch seconds, or 0 before an epoch is supplied. */
int64_t nn2_state_now_epoch(void);

/** Return seconds elapsed since nn2_state_init(). */
uint32_t nn2_state_uptime_s(void);

/** Request that the impact latch and count be cleared by the impact task. */
void nn2_state_request_clear_impact(void);
bool nn2_state_take_clear_impact(void);

/** Request that the impact task performs stationary accelerometer calibration. */
void nn2_state_request_calibration(void);
bool nn2_state_take_calibration(void);

#ifdef __cplusplus
}
#endif

#endif /* NN2_STATE_H */
