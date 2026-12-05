
#ifndef OLED_H
#define OLED_H

#include <stdint.h>
#include "esp_err.h"
#include "driver/i2c_master.h"
#include "driver/i2c_types.h"

#ifdef __cplusplus
extern "C" {
#endif

// Konfigurasi OLED SSD1306
#ifndef OLED_I2C_ADDRESS
#define OLED_I2C_ADDRESS 0x3C
#endif

#ifndef OLED_I2C_SPEED_HZ
#define OLED_I2C_SPEED_HZ 400000
#endif

#define OLED_WIDTH 128
#define OLED_HEIGHT 64

#define OLED_FRAMEBUFFER_SIZE \
    ((OLED_WIDTH * OLED_HEIGHT) / 8)

// Inisialisasi mandiri untuk pengujian OLED
esp_err_t oled_init(
    i2c_port_num_t port,
    int sda,
    int scl
);

// Inisialisasi untuk integrasi dengan nn2_board
esp_err_t oled_init_with_bus(
    i2c_master_bus_handle_t bus_handle
);

// Menghapus framebuffer
esp_err_t oled_clear(void);

// Menggambar tulisan pada framebuffer
esp_err_t oled_print_string(
    int x,
    int y,
    const char *text
);

// Mengirim framebuffer ke layar OLED
esp_err_t oled_update(void);

// Melepaskan sumber daya OLED
esp_err_t oled_deinit(void);

#ifdef __cplusplus
}
#endif

#endif