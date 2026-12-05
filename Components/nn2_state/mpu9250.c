#include "mpu9250.h"

#include <math.h>
#include <stdbool.h>
#include <string.h>

#include "driver/spi_master.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define TAG "mpu9250"

/* MPU-9250/MPU-9255 register map. */
#define REG_SMPLRT_DIV       0x19
#define REG_CONFIG           0x1A
#define REG_GYRO_CONFIG      0x1B
#define REG_ACCEL_CONFIG     0x1C
#define REG_ACCEL_CONFIG2    0x1D
#define REG_FIFO_EN          0x23
#define REG_INT_ENABLE       0x38
#define REG_INT_STATUS       0x3A
#define REG_ACCEL_XOUT_H     0x3B
#define REG_USER_CTRL        0x6A
#define REG_PWR_MGMT_1       0x6B
#define REG_PWR_MGMT_2       0x6C
#define REG_FIFO_COUNT_H     0x72
#define REG_FIFO_R_W         0x74
#define REG_WHO_AM_I         0x75

#define USER_CTRL_FIFO_EN    0x40
#define USER_CTRL_FIFO_RST   0x04
#define INT_FIFO_OFLOW       0x10

#define MPU_SPI_CLOCK_HZ     500000
#define MPU_SPI_MODE         3
#define MPU_SPI_FALLBACK     0
#define MPU_SPI_MAX_DATA     MPU9250_FIFO_BYTES

/* Calibration follows the documented 600 ms pause: 60 samples at 10 ms. */
#define CAL_SAMPLE_COUNT     60U
#define CAL_SAMPLE_PERIOD_MS 10U
/* Implementation threshold for rejecting obvious movement during calibration. */
#define CAL_MAX_MAG_STD_G  0.08f

static spi_device_handle_t s_spi = NULL;
static SemaphoreHandle_t s_mutex = NULL;
static bool s_ready = false;
static bool s_has_accel_config2 = true;
static uint8_t s_who_am_i = 0;
static uint8_t s_spi_mode = MPU_SPI_MODE;
static uint32_t s_overflow_count = 0;
static float s_offset_x = 0.0f;
static float s_offset_y = 0.0f;
static float s_offset_z = 0.0f;

/* DMA-capable, 4-byte-aligned scratch buffers. Access is protected by s_mutex. */
DMA_ATTR static uint8_t s_tx_buf[MPU_SPI_MAX_DATA + 1U] __attribute__((aligned(4)));
DMA_ATTR static uint8_t s_rx_buf[MPU_SPI_MAX_DATA + 1U] __attribute__((aligned(4)));
DMA_ATTR static uint8_t s_fifo_buf[MPU9250_FIFO_BYTES] __attribute__((aligned(4)));

static esp_err_t driver_lock(void)
{
    if (!s_ready || s_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    return ESP_OK;
}

static void driver_unlock(void)
{
    if (s_mutex != NULL) {
        (void)xSemaphoreGive(s_mutex);
    }
}

static esp_err_t attach(spi_host_device_t host, gpio_num_t cs_pin, uint8_t mode)
{
    spi_device_interface_config_t dev_cfg = {
        .clock_speed_hz = MPU_SPI_CLOCK_HZ,
        .mode = mode,
        .spics_io_num = cs_pin,
        .queue_size = 1,
    };

    esp_err_t err = spi_bus_add_device(host, &dev_cfg, &s_spi);
    if (err == ESP_OK) {
        s_spi_mode = mode;
    }
    return err;
}

static void detach(void)
{
    if (s_spi != NULL) {
        (void)spi_bus_remove_device(s_spi);
        s_spi = NULL;
    }
}

/* Caller must hold s_mutex after initialization, or be inside init. */
static esp_err_t mpu_read_unlocked(uint8_t reg, uint8_t *dst, size_t len)
{
    if (s_spi == NULL || dst == NULL || len == 0U || len > MPU_SPI_MAX_DATA) {
        return ESP_ERR_INVALID_ARG;
    }

    s_tx_buf[0] = (uint8_t)(reg | 0x80U);
    memset(&s_tx_buf[1], 0, len);
    memset(s_rx_buf, 0, len + 1U);

    spi_transaction_t trans = {0};
    trans.length = (len + 1U) * 8U;
    trans.tx_buffer = s_tx_buf;
    trans.rx_buffer = s_rx_buf;

    esp_err_t err = spi_device_transmit(s_spi, &trans);
    if (err != ESP_OK) {
        return err;
    }

    memcpy(dst, &s_rx_buf[1], len);
    return ESP_OK;
}

/* Caller must hold s_mutex after initialization, or be inside init. */
static esp_err_t mpu_write_unlocked(uint8_t reg, uint8_t value)
{
    if (s_spi == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    s_tx_buf[0] = (uint8_t)(reg & 0x7FU);
    s_tx_buf[1] = value;

    spi_transaction_t trans = {0};
    trans.length = 16U;
    trans.tx_buffer = s_tx_buf;

    return spi_device_transmit(s_spi, &trans);
}

static bool who_is_valid(uint8_t who)
{
    return (who == 0x68U || who == 0x70U || who == 0x71U ||
            who == 0x73U || who == 0x98U);
}

static void decode_raw_sample(const uint8_t *data, float *x, float *y, float *z)
{
    const int16_t raw_x = (int16_t)(((uint16_t)data[0] << 8) | data[1]);
    const int16_t raw_y = (int16_t)(((uint16_t)data[2] << 8) | data[3]);
    const int16_t raw_z = (int16_t)(((uint16_t)data[4] << 8) | data[5]);

    *x = ((float)raw_x / MPU9250_ACCEL_SENSITIVITY) - s_offset_x;
    *y = ((float)raw_y / MPU9250_ACCEL_SENSITIVITY) - s_offset_y;
    *z = ((float)raw_z / MPU9250_ACCEL_SENSITIVITY) - s_offset_z;
}

static esp_err_t read_xyz_raw_unlocked(float *x, float *y, float *z)
{
    uint8_t data[6];
    esp_err_t err = mpu_read_unlocked(REG_ACCEL_XOUT_H, data, sizeof(data));
    if (err != ESP_OK) {
        return err;
    }

    const int16_t raw_x = (int16_t)(((uint16_t)data[0] << 8) | data[1]);
    const int16_t raw_y = (int16_t)(((uint16_t)data[2] << 8) | data[3]);
    const int16_t raw_z = (int16_t)(((uint16_t)data[4] << 8) | data[5]);

    *x = (float)raw_x / MPU9250_ACCEL_SENSITIVITY;
    *y = (float)raw_y / MPU9250_ACCEL_SENSITIVITY;
    *z = (float)raw_z / MPU9250_ACCEL_SENSITIVITY;
    return ESP_OK;
}

/* Caller must hold s_mutex. */
static esp_err_t fifo_reset_unlocked(void)
{
    esp_err_t err = mpu_write_unlocked(
        REG_USER_CTRL,
        (uint8_t)(USER_CTRL_FIFO_EN | USER_CTRL_FIFO_RST)
    );
    if (err != ESP_OK) {
        return err;
    }

    vTaskDelay(pdMS_TO_TICKS(1));

    err = mpu_write_unlocked(REG_USER_CTRL, USER_CTRL_FIFO_EN);
    if (err != ESP_OK) {
        return err;
    }

    /* INT_STATUS is cleared by reading it. */
    uint8_t status = 0;
    err = mpu_read_unlocked(REG_INT_STATUS, &status, 1U);
    if (err != ESP_OK) {
        return err;
    }

    s_overflow_count = 0;
    return ESP_OK;
}

static esp_err_t configure_chip(void)
{
    esp_err_t err;

    /* Device reset, then wake using the gyro-X PLL as clock reference. */
    err = mpu_write_unlocked(REG_PWR_MGMT_1, 0x80U);
    if (err != ESP_OK) return err;
    vTaskDelay(pdMS_TO_TICKS(100));

    err = mpu_write_unlocked(REG_PWR_MGMT_1, 0x01U);
    if (err != ESP_OK) return err;
    vTaskDelay(pdMS_TO_TICKS(20));

    /* Keep gyro X running as PLL reference; gyro Y/Z off. */
    err = mpu_write_unlocked(REG_PWR_MGMT_2, 0x06U);
    if (err != ESP_OK) return err;

    /* DLPF enabled; base sample rate is 1 kHz. */
    err = mpu_write_unlocked(REG_CONFIG, 0x03U);
    if (err != ESP_OK) return err;

    err = mpu_write_unlocked(REG_SMPLRT_DIV, 0x00U);
    if (err != ESP_OK) return err;

    /* Gyroscope +/-2000 dps (not used by this project). */
    err = mpu_write_unlocked(REG_GYRO_CONFIG, 0x18U);
    if (err != ESP_OK) return err;

    /* Accelerometer +/-16 g: 2048 LSB/g. */
    err = mpu_write_unlocked(REG_ACCEL_CONFIG, 0x18U);
    if (err != ESP_OK) return err;

    if (s_has_accel_config2) {
        /* 218 Hz accel bandwidth while retaining 1 kHz sampling. */
        err = mpu_write_unlocked(REG_ACCEL_CONFIG2, 0x00U);
        if (err != ESP_OK) return err;
    }

    /* FIFO is polled; no interrupt output pin is required. */
    err = mpu_write_unlocked(REG_INT_ENABLE, 0x00U);
    if (err != ESP_OK) return err;

    /* FIFO source: accelerometer only (6 bytes per sample). */
    err = mpu_write_unlocked(REG_FIFO_EN, 0x08U);
    if (err != ESP_OK) return err;

    return fifo_reset_unlocked();
}

esp_err_t mpu9250_init(spi_host_device_t host, gpio_num_t cs_pin)
{
    if ((int)cs_pin < 0) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_ready) {
        ESP_LOGW(TAG, "already initialized");
        return ESP_OK;
    }

    if (s_mutex == NULL) {
        s_mutex = xSemaphoreCreateMutex();
        if (s_mutex == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }

    /* Datasheet mode is 3. Retry mode 0 for modules/clones that require it. */
    esp_err_t err = attach(host, cs_pin, MPU_SPI_MODE);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "SPI device attach failed: %s", esp_err_to_name(err));
        return err;
    }

    s_who_am_i = 0;
    err = mpu_read_unlocked(REG_WHO_AM_I, &s_who_am_i, 1U);
    if (err != ESP_OK || !who_is_valid(s_who_am_i)) {
        ESP_LOGW(TAG,
                 "no valid WHO_AM_I in SPI mode 3 (err=%s, id=0x%02X); retry mode 0",
                 esp_err_to_name(err), s_who_am_i);
        detach();

        err = attach(host, cs_pin, MPU_SPI_FALLBACK);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "SPI mode 0 attach failed: %s", esp_err_to_name(err));
            return err;
        }

        s_who_am_i = 0;
        err = mpu_read_unlocked(REG_WHO_AM_I, &s_who_am_i, 1U);
        if (err != ESP_OK || !who_is_valid(s_who_am_i)) {
            ESP_LOGE(TAG,
                     "no valid WHO_AM_I in SPI mode 3 or 0 (err=%s, id=0x%02X)",
                     esp_err_to_name(err), s_who_am_i);
            detach();
            return ESP_ERR_NOT_FOUND;
        }
        ESP_LOGW(TAG, "module responds only in SPI mode 0");
    }

    switch (s_who_am_i) {
        case 0x68U: /* MPU-6000 / some clones: no ACCEL_CONFIG2 register. */
            s_has_accel_config2 = false;
            break;
        case 0x70U: /* MPU-6500 */
        case 0x71U: /* MPU-9250 */
        case 0x73U: /* MPU-9255 */
        case 0x98U: /* Common clone identifier. */
            s_has_accel_config2 = true;
            break;
        default:
            s_has_accel_config2 = true;
            break;
    }

    err = configure_chip();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "chip configuration failed: %s", esp_err_to_name(err));
        detach();
        return err;
    }

    s_ready = true;
    ESP_LOGI(TAG,
             "IMU ready: CS=%d WHO_AM_I=0x%02X ACCEL_CONFIG2=%s SPI mode=%d @%d Hz",
             (int)cs_pin,
             s_who_am_i,
             s_has_accel_config2 ? "yes" : "no",
             s_spi_mode,
             MPU_SPI_CLOCK_HZ);
    return ESP_OK;
}

esp_err_t mpu9250_read_xyz(float *x, float *y, float *z)
{
    if (x == NULL || y == NULL || z == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = driver_lock();
    if (err != ESP_OK) return err;

    uint8_t data[6];
    err = mpu_read_unlocked(REG_ACCEL_XOUT_H, data, sizeof(data));
    if (err == ESP_OK) {
        decode_raw_sample(data, x, y, z);
    }

    driver_unlock();
    return err;
}

esp_err_t mpu9250_read_fifo_peak(
    float *peak_g,
    float *x,
    float *y,
    float *z,
    uint8_t *samples
)
{
    if (peak_g == NULL || x == NULL || y == NULL || z == NULL || samples == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = driver_lock();
    if (err != ESP_OK) return err;

    *peak_g = 0.0f;
    *x = 0.0f;
    *y = 0.0f;
    *z = 0.0f;
    *samples = 0;

    uint8_t status = 0;
    err = mpu_read_unlocked(REG_INT_STATUS, &status, 1U);
    if (err != ESP_OK) {
        driver_unlock();
        return err;
    }

    /* Read FIFO_COUNT_H and FIFO_COUNT_L in one SPI burst. */
    uint8_t count_buf[2] = {0};
    err = mpu_read_unlocked(REG_FIFO_COUNT_H, count_buf, sizeof(count_buf));
    if (err != ESP_OK) {
        driver_unlock();
        return err;
    }

    uint16_t count = (uint16_t)(((uint16_t)count_buf[0] << 8) | count_buf[1]);
    const bool fifo_full = (count >= MPU9250_FIFO_BYTES);

    if (count > MPU9250_FIFO_BYTES) {
        count = MPU9250_FIFO_BYTES;
    }

    /* FIFO stores complete 6-byte XYZ samples only. */
    count = (uint16_t)(count - (count % 6U));

    if (count == 0U) {
        if ((status & INT_FIFO_OFLOW) != 0U) {
            (void)fifo_reset_unlocked();
        }
        driver_unlock();
        return ESP_OK;
    }

    err = mpu_read_unlocked(REG_FIFO_R_W, s_fifo_buf, count);
    if (err != ESP_OK) {
        driver_unlock();
        return err;
    }

    float best_mag = 0.0f;
    float best_x = 0.0f;
    float best_y = 0.0f;
    float best_z = 0.0f;

    for (uint16_t i = 0; i < count; i = (uint16_t)(i + 6U)) {
        float sx, sy, sz;
        decode_raw_sample(&s_fifo_buf[i], &sx, &sy, &sz);

        const float magnitude = sqrtf(sx * sx + sy * sy + sz * sz);
        if (magnitude > best_mag) {
            best_mag = magnitude;
            best_x = sx;
            best_y = sy;
            best_z = sz;
        }
    }

    *peak_g = best_mag;
    *x = best_x;
    *y = best_y;
    *z = best_z;
    *samples = (uint8_t)(count / 6U);

    if ((status & INT_FIFO_OFLOW) != 0U) {
        s_overflow_count++;
        if ((s_overflow_count % 50U) == 1U) {
            ESP_LOGW(TAG, "FIFO overflow detected (%lu total); resetting FIFO",
                     (unsigned long)s_overflow_count);
        }
        (void)fifo_reset_unlocked();
    } else if (fifo_full) {
        /* Full FIFO without the overflow status bit: resynchronize as in the reference design. */
        ESP_LOGW(TAG, "FIFO reached capacity; resetting to resynchronize");
        (void)fifo_reset_unlocked();
    }

    driver_unlock();
    return ESP_OK;
}

esp_err_t mpu9250_measure_rest(float *offset_x, float *offset_y, float *offset_z)
{
    if (offset_x == NULL || offset_y == NULL || offset_z == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = driver_lock();
    if (err != ESP_OK) return err;

    float sum_x = 0.0f;
    float sum_y = 0.0f;
    float sum_z = 0.0f;
    float sum_mag = 0.0f;
    float sum_mag_sq = 0.0f;

    for (uint32_t i = 0; i < CAL_SAMPLE_COUNT; ++i) {
        float sx, sy, sz;
        err = read_xyz_raw_unlocked(&sx, &sy, &sz);
        if (err != ESP_OK) {
            driver_unlock();
            return err;
        }

        const float mag = sqrtf(sx * sx + sy * sy + sz * sz);
        sum_x += sx;
        sum_y += sy;
        sum_z += sz;
        sum_mag += mag;
        sum_mag_sq += mag * mag;

        vTaskDelay(pdMS_TO_TICKS(CAL_SAMPLE_PERIOD_MS));
    }

    const float inv_n = 1.0f / (float)CAL_SAMPLE_COUNT;
    const float mean_x = sum_x * inv_n;
    const float mean_y = sum_y * inv_n;
    const float mean_z = sum_z * inv_n;
    const float mean_mag = sum_mag * inv_n;
    const float variance = fmaxf(0.0f, (sum_mag_sq * inv_n) - (mean_mag * mean_mag));
    const float stddev = sqrtf(variance);
    const float mean_norm = sqrtf(mean_x * mean_x + mean_y * mean_y + mean_z * mean_z);

    /* Reject impossible/unstable rest measurements rather than saving bad offsets. */
    if (mean_norm < 0.5f || mean_norm > 1.5f || stddev > CAL_MAX_MAG_STD_G) {
        ESP_LOGW(TAG,
                 "calibration rejected: mean norm=%.3f g, magnitude stddev=%.3f g",
                 mean_norm, stddev);
        driver_unlock();
        return ESP_ERR_INVALID_STATE;
    }

    /* Offset = mean vector - unit gravity vector, as specified in the report. */
    const float unit_x = mean_x / mean_norm;
    const float unit_y = mean_y / mean_norm;
    const float unit_z = mean_z / mean_norm;

    *offset_x = mean_x - unit_x;
    *offset_y = mean_y - unit_y;
    *offset_z = mean_z - unit_z;

    driver_unlock();
    ESP_LOGI(TAG, "rest calibration offsets: %.4f, %.4f, %.4f g",
             *offset_x, *offset_y, *offset_z);
    return ESP_OK;
}

void mpu9250_set_offset(float x, float y, float z)
{
    if (s_mutex == NULL) {
        s_offset_x = x;
        s_offset_y = y;
        s_offset_z = z;
        return;
    }

    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
        s_offset_x = x;
        s_offset_y = y;
        s_offset_z = z;
        (void)xSemaphoreGive(s_mutex);
    } else {
        ESP_LOGW(TAG, "could not lock driver to update offsets");
    }
}

uint8_t mpu9250_who_am_i(void)
{
    return s_who_am_i;
}

uint32_t mpu9250_fifo_overflow_count(void)
{
    if (s_mutex == NULL) {
        return s_overflow_count;
    }

    uint32_t value = 0;
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
        value = s_overflow_count;
        (void)xSemaphoreGive(s_mutex);
    }
    return value;
}

void mpu9250_fifo_reset(void)
{
    if (!s_ready || s_mutex == NULL) {
        return;
    }

    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        ESP_LOGW(TAG, "could not lock driver to reset FIFO");
        return;
    }

    esp_err_t err = fifo_reset_unlocked();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "FIFO reset failed: %s", esp_err_to_name(err));
    }

    (void)xSemaphoreGive(s_mutex);
}
