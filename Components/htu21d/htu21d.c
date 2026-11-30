#include "htu21d.h"

esp_err_t htu21d_init_with_bus(i2c_master_bus_handle_t bus_handle) { return ESP_OK; }

esp_err_t htu21d_read(float *temp, float *hum) {
    *temp = 0;
    *hum = 0;
    return ESP_OK;
}
