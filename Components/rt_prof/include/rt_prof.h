#ifndef RT_PROF_H
#define RT_PROF_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Four-bit status bus encoding (bundle order: STATUS0..STATUS3, TRACE). */
#define RT_STATUS_OK       (1U << 0)
#define RT_STATUS_TEMP     (1U << 1)
#define RT_STATUS_SHOCK    (1U << 2)
#define RT_STATUS_FAULT    (1U << 3)

/* Single trace channel used by the impact task. */
#define RT_GPIO_CH_TRACE   0

#ifndef RT_MAX_JOBS
#define RT_MAX_JOBS        8
#endif

#ifndef RT_CPU_MHZ
/* Keep this aligned with the configured ESP32-S3 CPU frequency. */
#define RT_CPU_MHZ         160U
#endif

typedef struct {
    char name[16];
    uint32_t period_ms;
    uint32_t deadline_ms;
    int trace_channel;

    int64_t last_start_us;
    int64_t start_us;
    bool started;

    uint64_t jobs;
    uint64_t total_us;
    uint32_t last_us;
    uint32_t min_us;
    uint32_t max_us;
    uint32_t deadline_misses;
    uint32_t max_jitter_us;
} rt_job_t;

/* Job statistics API. Initialize each job once before creating its task. */
esp_err_t rt_job_init(rt_job_t *job,
                      const char *name,
                      uint32_t period_ms,
                      uint32_t deadline_ms,
                      int trace_channel);
void rt_job_start(rt_job_t *job);
void rt_job_end(rt_job_t *job);
void rt_job_suspend(rt_job_t *job);
void rt_job_report(void);

/*
 * Dedicated GPIO bundles are CPU-core-specific. This helper creates the
 * 5-channel bundle on a temporary task pinned to app_core, then returns.
 * All later rt_status_write()/rt_trace_set() calls must run on that same core.
 */
esp_err_t rt_gpio_init_on_core(BaseType_t app_core);
bool rt_gpio_is_ready(void);
BaseType_t rt_gpio_owner_core(void);
void rt_status_write(uint32_t bits);
void rt_trace_set(int channel, bool active);

/* Runs a local register readback self-test and returns ESP_OK on pass. */
esp_err_t rt_gpio_self_test(void);

/* Benchmark 5 status-update methods; called automatically during init. */
void rt_gpio_benchmark(void);

#ifdef __cplusplus
}
#endif

#endif /* RT_PROF_H */
