#pragma once
#include "esp_err.h"
#include "driver/i2c_master.h"

/* Default 7-bit address of the HTU21D (fixed, no solder jumper). */
#define HTU21D_I2C_ADDRESS 0x40

/* Attach the sensor to an I2C master bus already created by nn2_board. */
esp_err_t htu21d_init_with_bus(i2c_master_bus_handle_t bus_handle);

/* Read temperature (Celsius) and relative humidity (percent). */
esp_err_t htu21d_read(float *temp, float *hum);
