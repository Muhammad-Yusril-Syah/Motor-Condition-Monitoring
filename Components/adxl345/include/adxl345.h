#pragma once
#include "esp_err.h"
#include "driver/spi_master.h"
esp_err_t adxl345_init(spi_device_handle_t handle);
esp_err_t adxl345_read_xyz(float *x, float *y, float *z);