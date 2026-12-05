#include "nn2_state.h"

#include <string.h>

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "freertos/semphr.h"

static SemaphoreHandle_t s_mutex;
static cold_status_t s_status;
static bool s_clear_impact_pending;
static bool s_calibration_pending;
static int64_t s_boot_time_us;

/* Epoch base may be updated by the HTTP task while other tasks read it. */
static portMUX_TYPE s_epoch_mux = portMUX_INITIALIZER_UNLOCKED;
static int64_t s_epoch_base_s;
static int64_t s_epoch_base_us;

esp_err_t nn2_state_init(void)
{
    if (s_mutex != NULL) {
        return ESP_OK;
    }

    s_mutex = xSemaphoreCreateMutex();
    if (s_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }

    memset(&s_status, 0, sizeof(s_status));
    s_status.profile = PROFILE_CHILLED;
    s_status.cal = COLD_CAL_IDLE;

    s_clear_impact_pending = false;
    s_calibration_pending = false;
    s_boot_time_us = esp_timer_get_time();

    portENTER_CRITICAL(&s_epoch_mux);
    s_epoch_base_s = 0;
    s_epoch_base_us = 0;
    portEXIT_CRITICAL(&s_epoch_mux);

    return ESP_OK;
}

void nn2_state_lock(void)
{
    if (s_mutex != NULL) {
        (void)xSemaphoreTake(s_mutex, portMAX_DELAY);
    }
}

void nn2_state_unlock(void)
{
    if (s_mutex != NULL) {
        (void)xSemaphoreGive(s_mutex);
    }
}

cold_status_t *nn2_state_mut(void)
{
    return &s_status;
}

void nn2_state_get(cold_status_t *out)
{
    if (out == NULL || s_mutex == NULL) {
        return;
    }

    nn2_state_lock();
    *out = s_status;
    nn2_state_unlock();
}

void nn2_state_set_epoch(int64_t epoch_s)
{
    if (epoch_s <= 0) {
        return;
    }

    const int64_t now_us = esp_timer_get_time();
    portENTER_CRITICAL(&s_epoch_mux);
    s_epoch_base_s = epoch_s;
    s_epoch_base_us = now_us;
    portEXIT_CRITICAL(&s_epoch_mux);
}

int64_t nn2_state_now_epoch(void)
{
    int64_t base_s;
    int64_t base_us;

    portENTER_CRITICAL(&s_epoch_mux);
    base_s = s_epoch_base_s;
    base_us = s_epoch_base_us;
    portEXIT_CRITICAL(&s_epoch_mux);

    if (base_s == 0) {
        return 0;
    }

    const int64_t elapsed_s = (esp_timer_get_time() - base_us) / 1000000LL;
    return base_s + elapsed_s;
}

uint32_t nn2_state_uptime_s(void)
{
    if (s_boot_time_us == 0) {
        return 0;
    }

    const int64_t elapsed_us = esp_timer_get_time() - s_boot_time_us;
    if (elapsed_us <= 0) {
        return 0;
    }

    return (uint32_t)(elapsed_us / 1000000LL);
}

void nn2_state_request_clear_impact(void)
{
    if (s_mutex == NULL) {
        return;
    }

    nn2_state_lock();
    s_clear_impact_pending = true;
    nn2_state_unlock();
}

bool nn2_state_take_clear_impact(void)
{
    if (s_mutex == NULL) {
        return false;
    }

    nn2_state_lock();
    const bool pending = s_clear_impact_pending;
    s_clear_impact_pending = false;
    nn2_state_unlock();

    return pending;
}

void nn2_state_request_calibration(void)
{
    if (s_mutex == NULL) {
        return;
    }

    nn2_state_lock();
    s_calibration_pending = true;
    s_status.cal = COLD_CAL_RUNNING;
    nn2_state_unlock();
}

bool nn2_state_take_calibration(void)
{
    if (s_mutex == NULL) {
        return false;
    }

    nn2_state_lock();
    const bool pending = s_calibration_pending;
    s_calibration_pending = false;
    nn2_state_unlock();

    return pending;
}
