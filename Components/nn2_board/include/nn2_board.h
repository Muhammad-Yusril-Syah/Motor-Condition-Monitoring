
#ifndef NN2_BOARD_H
#define NN2_BOARD_H

#include "esp_err.h"
#include "driver/i2c_master.h"

#include "nn2_board_wiring.h"

/* =====================================================
 * BOARD INITIALIZATION
 * ===================================================== */

esp_err_t board_spi_init(void);

esp_err_t board_i2c_init(void);

/* =====================================================
 * I2C BUS HANDLE
 * ===================================================== */

i2c_master_bus_handle_t board_get_i2c_bus_handle(void);

/* Temporary compatibility for existing nn2_app */
extern i2c_master_bus_handle_t i2c_bus_handle;

#endif