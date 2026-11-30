#include "adxl345.h"
esp_err_t adxl345_init(spi_device_handle_t handle) { return ESP_OK; }
esp_err_t adxl345_read_xyz(float *x, float *y, float *z) { 
    *x = 0; *y = 0; *z = 0; return ESP_OK; 
}