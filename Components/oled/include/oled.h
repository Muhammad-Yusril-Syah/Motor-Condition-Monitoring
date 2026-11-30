#ifndef OLED_H
#define OLED_H

#include <stdint.h>
#include "esp_err.h"
#include "driver/i2c_master.h"
#include "driver/i2c_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Default 7-bit I2C address for most SSD1306 modules. Set to 0x3D if needed. */
#ifndef OLED_I2C_ADDRESS
#define OLED_I2C_ADDRESS       0x3C
#endif

#ifndef OLED_I2C_SPEED_HZ
#define OLED_I2C_SPEED_HZ      400000
#endif

#define OLED_WIDTH             128
#define OLED_HEIGHT            64
#define OLED_FRAMEBUFFER_SIZE  ((OLED_WIDTH * OLED_HEIGHT) / 8)

/**
 * @brief Initialize OLED and create its I2C master bus.
 *
 * This is the standalone/test convenience function. The library owns the
 * bus it creates and oled_deinit() will delete that bus.
 * SDA/SCL are supplied by the caller; no GPIO pin is fixed in the library.
 *
 * @param port I2C controller/port selected by the application.
 * @param sda  SDA GPIO number selected by the application.
 * @param scl  SCL GPIO number selected by the application.
 */
esp_err_t oled_init(i2c_port_num_t port, int sda, int scl);

/**
 * @brief Attach OLED to an I2C master bus initialized by the application.
 *
 * Use this in the final project when OLED and SHT31 share one I2C bus.
 * The bus remains owned by the application; oled_deinit() removes only the
 * OLED device handle and does not delete the shared bus.
 */
esp_err_t oled_init_with_bus(i2c_master_bus_handle_t bus_handle);

/** @brief Clear the RAM framebuffer. Call oled_update() to show the change. */
esp_err_t oled_clear(void);

/**
 * @brief Draw a null-terminated string into the framebuffer.
 *
 * Coordinates are pixel coordinates (x: 0..127, y: 0..63), not text rows.
 * Font is 5x7 pixels plus one blank column and one blank row.
 * Printable ASCII is supported; unsupported bytes are rendered as '?'.
 * Call oled_update() after one or more drawing operations.
 */
esp_err_t oled_print_string(int x, int y, const char *text);

/** @brief Transmit the entire framebuffer to the SSD1306 over I2C. */
esp_err_t oled_update(void);

/**
 * @brief Release OLED resources.
 *
 * If initialized using oled_init(), the library also deletes its I2C bus.
 * If initialized using oled_init_with_bus(), the caller-owned bus is kept.
 */
esp_err_t oled_deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* OLED_H */
