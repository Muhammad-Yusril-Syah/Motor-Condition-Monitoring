#include "rt_prof.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "driver/dedic_gpio.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_cpu.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hal/dedic_gpio_cpu_ll.h"
#include "nn2_board_wiring.h"
#include "soc/gpio_struct.h"

static const char *TAG = "rt_prof";

/* ----------------------- Job statistics ----------------------- */

static portMUX_TYPE s_job_lock = portMUX_INITIALIZER_UNLOCKED;
static rt_job_t *s_jobs[RT_MAX_JOBS];
static size_t s_job_count;

esp_err_t rt_job_init(rt_job_t *job,
                      const char *name,
                      uint32_t period_ms,
                      uint32_t deadline_ms,
                      int trace_channel)
{
    if (job == NULL || name == NULL || name[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }

    taskENTER_CRITICAL(&s_job_lock);
    if (s_job_count >= RT_MAX_JOBS) {
        taskEXIT_CRITICAL(&s_job_lock);
        return ESP_ERR_NO_MEM;
    }

    memset(job, 0, sizeof(*job));
    (void)snprintf(job->name, sizeof(job->name), "%s", name);
    job->period_ms = period_ms;
    job->deadline_ms = deadline_ms;
    job->trace_channel = trace_channel;
    job->min_us = UINT32_MAX;
    s_jobs[s_job_count++] = job;
    taskEXIT_CRITICAL(&s_job_lock);

    return ESP_OK;
}

void rt_job_start(rt_job_t *job)
{
    if (job == NULL) {
        return;
    }

    const int64_t now_us = esp_timer_get_time();
    bool trace = false;

    taskENTER_CRITICAL(&s_job_lock);
    if (job->period_ms > 0U && job->last_start_us != 0) {
        const int64_t expected_us = (int64_t)job->period_ms * 1000LL;
        const int64_t interval_us = now_us - job->last_start_us;
        const int64_t diff_us = interval_us - expected_us;
        const uint32_t jitter_us = (uint32_t)(diff_us < 0 ? -diff_us : diff_us);
        if (jitter_us > job->max_jitter_us) {
            job->max_jitter_us = jitter_us;
        }
    }

    job->last_start_us = now_us;
    job->start_us = now_us;
    job->started = true;
    trace = (job->trace_channel >= 0);
    taskEXIT_CRITICAL(&s_job_lock);

    if (trace) {
        rt_trace_set(job->trace_channel, true);
    }
}

void rt_job_end(rt_job_t *job)
{
    if (job == NULL) {
        return;
    }

    const int64_t now_us = esp_timer_get_time();
    int64_t start_us = 0;
    bool was_started = false;
    bool trace = false;

    taskENTER_CRITICAL(&s_job_lock);
    was_started = job->started;
    if (was_started) {
        start_us = job->start_us;
        job->started = false;
        trace = (job->trace_channel >= 0);
    }
    taskEXIT_CRITICAL(&s_job_lock);

    if (!was_started) {
        return;
    }

    const uint32_t duration_us = (uint32_t)(now_us - start_us);

    /* End the trace as close as possible to the actual job completion. */
    if (trace) {
        rt_trace_set(job->trace_channel, false);
    }

    taskENTER_CRITICAL(&s_job_lock);
    job->jobs++;
    job->last_us = duration_us;
    job->total_us += duration_us;
    if (duration_us > job->max_us) {
        job->max_us = duration_us;
    }
    if (duration_us < job->min_us) {
        job->min_us = duration_us;
    }
    if (job->deadline_ms > 0U &&
        duration_us > (job->deadline_ms * 1000U)) {
        job->deadline_misses++;
    }
    taskEXIT_CRITICAL(&s_job_lock);
}

void rt_job_suspend(rt_job_t *job)
{
    if (job == NULL) {
        return;
    }

    bool trace = false;
    taskENTER_CRITICAL(&s_job_lock);
    trace = (job->trace_channel >= 0);
    job->started = false;
    job->last_start_us = 0;
    job->start_us = 0;
    taskEXIT_CRITICAL(&s_job_lock);

    if (trace) {
        rt_trace_set(job->trace_channel, false);
    }
}

void rt_job_report(void)
{
    rt_job_t snapshot[RT_MAX_JOBS];
    size_t count = 0;

    taskENTER_CRITICAL(&s_job_lock);
    count = s_job_count;
    for (size_t i = 0; i < count; ++i) {
        snapshot[i] = *s_jobs[i];
    }
    taskEXIT_CRITICAL(&s_job_lock);

    ESP_LOGI(TAG, "---- RT JOB STATS (core %d, %u MHz) ----",
             (int)xPortGetCoreID(), (unsigned)RT_CPU_MHZ);

    for (size_t i = 0; i < count; ++i) {
        const rt_job_t *job = &snapshot[i];
        if (job->jobs == 0U) {
            ESP_LOGI(TAG, "%-8s no jobs yet", job->name);
            continue;
        }

        const uint32_t avg_us = (uint32_t)(job->total_us / job->jobs);
        if (job->period_ms > 0U) {
            ESP_LOGI(TAG,
                     "%-8s p=%" PRIu32 "ms d=%" PRIu32
                     "ms jobs=%" PRIu64 " avg=%" PRIu32
                     "us max=%" PRIu32 "us min=%" PRIu32
                     "us miss=%" PRIu32 " jitter=%" PRIu32 "us",
                     job->name, job->period_ms, job->deadline_ms,
                     job->jobs, avg_us, job->max_us,
                     job->min_us == UINT32_MAX ? 0U : job->min_us,
                     job->deadline_misses, job->max_jitter_us);
        } else {
            ESP_LOGI(TAG,
                     "%-8s sporadic jobs=%" PRIu64 " avg=%" PRIu32
                     "us max=%" PRIu32 "us",
                     job->name, job->jobs, avg_us, job->max_us);
        }
    }

#if (configGENERATE_RUN_TIME_STATS == 1)
    {
        char runtime_table[2048] = {0};
        vTaskGetRunTimeStats(runtime_table);
        ESP_LOGI(TAG, "FreeRTOS runtime stats (absolute us / percent):\n%s",
                 runtime_table);
    }
#else
    ESP_LOGW(TAG, "FreeRTOS runtime statistics are disabled in sdkconfig");
#endif
}

/* ----------------------- Dedicated GPIO ----------------------- */

#define RT_GPIO_STATUS_MASK  0x0FU
#define RT_GPIO_TRACE_MASK   (1U << 4)
#define RT_GPIO_ALL_MASK     0x1FU
#define RT_GPIO_BENCH_ITERS  100000U
#define RT_GPIO_BENCH_RUNS   3U

static const int s_rt_pins[5] = {
    PIN_RT_STATUS0,
    PIN_RT_STATUS1,
    PIN_RT_STATUS2,
    PIN_RT_STATUS3,
    PIN_RT_TRACE,
};

static dedic_gpio_bundle_handle_t s_bundle;
static bool s_bundle_ready;
static BaseType_t s_bundle_core = (BaseType_t)-1;
static uint32_t s_ll_mask;
static uint32_t s_ll_offset;
static SemaphoreHandle_t s_init_done;
static esp_err_t s_init_result = ESP_FAIL;

static void standard_gpio_setup(void)
{
    for (size_t i = 0; i < 5U; ++i) {
        (void)gpio_reset_pin((gpio_num_t)s_rt_pins[i]);
        (void)gpio_set_direction((gpio_num_t)s_rt_pins[i], GPIO_MODE_OUTPUT);
        (void)gpio_set_level((gpio_num_t)s_rt_pins[i], 0);
    }
}

static uint32_t bench_standard_or_register(int variant, uint32_t iterations)
{
    const uint32_t start = esp_cpu_get_cycle_count();
    volatile uint32_t sink = 0;

    switch (variant) {
    case 0: /* Baseline loop. */
        for (uint32_t i = 0; i < iterations; ++i) {
            sink ^= i;
        }
        break;

    case 1: /* Four standard GPIO driver calls. */
        for (uint32_t i = 0; i < iterations; ++i) {
            const uint32_t bits = i & 0x0FU;
            (void)gpio_set_level((gpio_num_t)PIN_RT_STATUS0, (bits >> 0) & 1U);
            (void)gpio_set_level((gpio_num_t)PIN_RT_STATUS1, (bits >> 1) & 1U);
            (void)gpio_set_level((gpio_num_t)PIN_RT_STATUS2, (bits >> 2) & 1U);
            (void)gpio_set_level((gpio_num_t)PIN_RT_STATUS3, (bits >> 3) & 1U);
        }
        break;

    case 2: { /* Direct registers: GPIO47 is in the upper GPIO bank. */
        const uint32_t low_mask = (1U << PIN_RT_STATUS0) |
                                  (1U << PIN_RT_STATUS2) |
                                  (1U << PIN_RT_STATUS3);
        const uint32_t high_mask = 1U << (PIN_RT_STATUS1 - 32);
        for (uint32_t i = 0; i < iterations; ++i) {
            const uint32_t bits = i & 0x0FU;
            const uint32_t low_value =
                ((bits & 0x01U) ? (1U << PIN_RT_STATUS0) : 0U) |
                ((bits & 0x04U) ? (1U << PIN_RT_STATUS2) : 0U) |
                ((bits & 0x08U) ? (1U << PIN_RT_STATUS3) : 0U);
            const uint32_t high_value =
                (bits & 0x02U) ? (1U << (PIN_RT_STATUS1 - 32)) : 0U;

            GPIO.out_w1ts = low_value;
            GPIO.out_w1tc = low_mask & ~low_value;
            GPIO.out1_w1ts.val = high_value;
            GPIO.out1_w1tc.val = high_mask & ~high_value;
        }
        break;
    }

    default:
        break;
    }

    const uint32_t elapsed = esp_cpu_get_cycle_count() - start;
    (void)sink;
    return elapsed;
}

static uint32_t bench_dedicated(int variant, uint32_t iterations)
{
    const uint32_t start = esp_cpu_get_cycle_count();
    volatile uint32_t sink = 0;

    if (variant == 3) {
        for (uint32_t i = 0; i < iterations; ++i) {
            dedic_gpio_bundle_write(s_bundle, RT_GPIO_STATUS_MASK, i & 0x0FU);
        }
    } else if (variant == 4) {
        for (uint32_t i = 0; i < iterations; ++i) {
            dedic_gpio_cpu_ll_write_mask(s_ll_mask, (i & 0x0FU) << s_ll_offset);
        }
    } else {
        sink = 1U;
    }

    const uint32_t elapsed = esp_cpu_get_cycle_count() - start;
    (void)sink;
    return elapsed;
}

static uint32_t best_of_three(uint32_t (*fn)(int, uint32_t), int variant)
{
    uint32_t best = UINT32_MAX;
    for (uint32_t run = 0; run < RT_GPIO_BENCH_RUNS; ++run) {
        const uint32_t value = fn(variant, RT_GPIO_BENCH_ITERS);
        if (value < best) {
            best = value;
        }
    }
    return best;
}

void rt_gpio_benchmark(void)
{
    if (!s_bundle_ready || xPortGetCoreID() != s_bundle_core) {
        ESP_LOGW(TAG, "GPIO benchmark skipped: bundle not ready or wrong CPU core");
        return;
    }

    const uint32_t values[5] = {
        best_of_three(bench_standard_or_register, 0),
        best_of_three(bench_standard_or_register, 1),
        best_of_three(bench_standard_or_register, 2),
        best_of_three(bench_dedicated, 3),
        best_of_three(bench_dedicated, 4),
    };

    static const char *names[5] = {
        "empty loop", "gpio_set_level x4", "direct registers",
        "dedic_gpio_bundle_write", "dedicated LL write_mask"
    };

    ESP_LOGI(TAG, "GPIO benchmark: %u iterations, best of %u runs",
             (unsigned)RT_GPIO_BENCH_ITERS, (unsigned)RT_GPIO_BENCH_RUNS);
    for (size_t i = 0; i < 5U; ++i) {
        const uint32_t cycles_per_update = values[i] / RT_GPIO_BENCH_ITERS;
        const float ns_per_update =
            ((float)cycles_per_update * 1000.0f) / (float)RT_CPU_MHZ;
        ESP_LOGI(TAG, "%-26s %" PRIu32 " cycles/update (%.1f ns)",
                 names[i], cycles_per_update, ns_per_update);
    }

    /* Leave the status and trace outputs low after benchmarking. */
    dedic_gpio_bundle_write(s_bundle, RT_GPIO_ALL_MASK, 0U);
}

static esp_err_t bundle_create_on_current_core(void)
{
    if (s_bundle_ready) {
        return ESP_OK;
    }

    for (size_t i = 0; i < 5U; ++i) {
        esp_err_t err = gpio_reset_pin((gpio_num_t)s_rt_pins[i]);
        if (err != ESP_OK) {
            return err;
        }
    }

    const dedic_gpio_bundle_config_t config = {
        .gpio_array = s_rt_pins,
        .array_size = sizeof(s_rt_pins) / sizeof(s_rt_pins[0]),
        .flags = {
            .out_en = 1,
        },
    };

    esp_err_t err = dedic_gpio_new_bundle(&config, &s_bundle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "dedic_gpio_new_bundle failed: %s", esp_err_to_name(err));
        return err;
    }

    err = dedic_gpio_get_out_mask(s_bundle, &s_ll_mask);
    if (err == ESP_OK) {
        err = dedic_gpio_get_out_offset(s_bundle, &s_ll_offset);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "cannot query dedicated GPIO mask/offset: %s",
                 esp_err_to_name(err));
        (void)dedic_gpio_del_bundle(s_bundle);
        s_bundle = NULL;
        return err;
    }

    /* Limit the low-level fast path to the four status channels. */
    s_ll_mask &= (RT_GPIO_STATUS_MASK << s_ll_offset);
    s_bundle_core = xPortGetCoreID();
    s_bundle_ready = true;

    ESP_LOGI(TAG, "dedicated GPIO ready on core %d: STATUS=%d/%d/%d/%d TRACE=%d",
             (int)s_bundle_core, PIN_RT_STATUS0, PIN_RT_STATUS1,
             PIN_RT_STATUS2, PIN_RT_STATUS3, PIN_RT_TRACE);
    ESP_LOGI(TAG, "dedicated GPIO LL mask=0x%08" PRIX32 " offset=%" PRIu32,
             s_ll_mask, s_ll_offset);

    return ESP_OK;
}

static void rt_gpio_init_task(void *arg)
{
    (void)arg;
    s_init_result = bundle_create_on_current_core();
    if (s_init_result == ESP_OK) {
        /* These operations must run on the same core that created the bundle. */
        s_init_result = rt_gpio_self_test();
        if (s_init_result == ESP_OK) {
            rt_gpio_benchmark();
        }
    }
    xSemaphoreGive(s_init_done);
    vTaskDelete(NULL);
}

esp_err_t rt_gpio_init_on_core(BaseType_t app_core)
{
    if (app_core < 0 || app_core >= configNUMBER_OF_CORES) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_bundle_ready) {
        return (s_bundle_core == app_core) ? ESP_OK : ESP_ERR_INVALID_STATE;
    }

    if (s_init_done != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    /* Standard GPIO methods are benchmarked before pins are routed to DEDIC. */
    standard_gpio_setup();
    const uint32_t empty = best_of_three(bench_standard_or_register, 0);
    const uint32_t gpio4 = best_of_three(bench_standard_or_register, 1);
    const uint32_t regs = best_of_three(bench_standard_or_register, 2);
    ESP_LOGI(TAG, "GPIO benchmark (pre-dedicated): empty=%" PRIu32
             " gpio_set_level_x4=%" PRIu32 " direct_regs=%" PRIu32
             " cycles/100k updates", empty, gpio4, regs);

    s_init_done = xSemaphoreCreateBinary();
    if (s_init_done == NULL) {
        return ESP_ERR_NO_MEM;
    }

    s_init_result = ESP_FAIL;
    const BaseType_t task_ok = xTaskCreatePinnedToCore(
        rt_gpio_init_task,
        "rt_gpio_init",
        3072,
        NULL,
        tskIDLE_PRIORITY + 2,
        NULL,
        app_core
    );

    if (task_ok != pdPASS) {
        vSemaphoreDelete(s_init_done);
        s_init_done = NULL;
        return ESP_ERR_NO_MEM;
    }

    /* Wait until the bundle has been created on the requested core. */
    if (xSemaphoreTake(s_init_done, portMAX_DELAY) != pdTRUE) {
        vSemaphoreDelete(s_init_done);
        s_init_done = NULL;
        return ESP_FAIL;
    }

    vSemaphoreDelete(s_init_done);
    s_init_done = NULL;

    if (s_init_result != ESP_OK) {
        ESP_LOGE(TAG, "dedicated GPIO init/self-test failed: %s",
                 esp_err_to_name(s_init_result));
    }

    return s_init_result;
}

bool rt_gpio_is_ready(void)
{
    return s_bundle_ready;
}

BaseType_t rt_gpio_owner_core(void)
{
    return s_bundle_core;
}

void rt_status_write(uint32_t bits)
{
    if (!s_bundle_ready || xPortGetCoreID() != s_bundle_core) {
        return;
    }
    dedic_gpio_bundle_write(s_bundle, RT_GPIO_STATUS_MASK,
                            bits & RT_GPIO_STATUS_MASK);
}

void rt_trace_set(int channel, bool active)
{
    if (channel != RT_GPIO_CH_TRACE || !s_bundle_ready ||
        xPortGetCoreID() != s_bundle_core) {
        return;
    }
    dedic_gpio_bundle_write(s_bundle, RT_GPIO_TRACE_MASK,
                            active ? RT_GPIO_TRACE_MASK : 0U);
}

esp_err_t rt_gpio_self_test(void)
{
    if (!s_bundle_ready) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xPortGetCoreID() != s_bundle_core) {
        return ESP_ERR_INVALID_STATE;
    }

    dedic_gpio_bundle_write(s_bundle, RT_GPIO_ALL_MASK, 0x15U);
    const uint32_t readback = dedic_gpio_bundle_read_out(s_bundle) & RT_GPIO_ALL_MASK;
    dedic_gpio_bundle_write(s_bundle, RT_GPIO_ALL_MASK, 0U);

    ESP_LOGI(TAG, "dedicated GPIO self-test: wrote 0x15, read 0x%02" PRIX32,
             readback);
    return (readback == 0x15U) ? ESP_OK : ESP_FAIL;
}
