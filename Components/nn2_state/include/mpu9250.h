#ifndef MPU9250_H
#define MPU9250_H

#include <stdint.h>

#include "esp_err.h"
#include "driver/spi_common.h"
#include "hal/gpio_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* FIFO holds 512 bytes. Accel-only packets are 6 bytes (X/Y/Z int16). */
#define MPU9250_FIFO_BYTES          512U
#define MPU9250_ACCEL_SENSITIVITY    2048.0f /* LSB/g at +/-16 g */

/**
 * @brief Attach to an already initialized SPI bus and initialize the IMU.
 *
 * The board layer must initialize the SPI bus before this function is called.
 * The driver registers the MPU as an SPI device using 500 kHz, mode 3, and
 * falls back to mode 0 if WHO_AM_I cannot be read in mode 3.
 */
esp_err_t mpu9250_init(spi_host_device_t host, gpio_num_t cs_pin);

/** Read one current accelerometer sample. Returned values are in g and include offsets. */
esp_err_t mpu9250_read_xyz(float *x, float *y, float *z);

/**
 * @brief Drain the accelerometer FIFO and return the sample with maximum
 *        vector magnitude in the current FIFO window.
 *
 * @param peak_g  Maximum sqrt(x*x + y*y + z*z), in g.
 * @param x       X value belonging to the peak sample, in g.
 * @param y       Y value belonging to the peak sample, in g.
 * @param z       Z value belonging to the peak sample, in g.
 * @param samples Number of complete 6-byte samples processed.
 */
esp_err_t mpu9250_read_fifo_peak(
    float *peak_g,
    float *x,
    float *y,
    float *z,
    uint8_t *samples
);

/**
 * @brief Measure the stationary gravity vector and calculate offsets.
 *
 * Keep the board still and in its final mounting orientation during this
 * approximately 600 ms operation. Offsets are returned in g and are not
 * persisted by this driver; the application should save them in NVS and call
 * mpu9250_set_offset() after successful calibration.
 */
esp_err_t mpu9250_measure_rest(float *offset_x, float *offset_y, float *offset_z);

/** Apply previously calculated accelerometer offsets, in g. */
void mpu9250_set_offset(float x, float y, float z);

/** Return the WHO_AM_I value read during initialization (0 if not initialized). */
uint8_t mpu9250_who_am_i(void);

/** Return the number of FIFO overflow events observed since the last FIFO reset. */
uint32_t mpu9250_fifo_overflow_count(void);

/** Reset the FIFO, clear the latched interrupt status, and reset overflow count. */
void mpu9250_fifo_reset(void);

#ifdef __cplusplus
}
#endif

#endif /* MPU9250_H */
