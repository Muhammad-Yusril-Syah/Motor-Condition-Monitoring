#pragma once
#include "esp_err.h"
#include "driver/spi_master.h"
#include "driver/i2c_master.h" 

void board_spi_init(void);
void board_i2c_init(void);

// Handle SPI
extern spi_device_handle_t spi_handle_adxl;
extern spi_device_handle_t spi_handle_sd;

// Handle I2C
extern i2c_master_bus_handle_t i2c_bus_handle; 