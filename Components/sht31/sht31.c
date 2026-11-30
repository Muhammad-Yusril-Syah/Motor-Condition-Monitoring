#include "sht31.h"
esp_err_t sht31_init(i2c_master_bus_handle_t bus) { return ESP_OK; }
esp_err_t sht31_read(float *temp, float *hum) { 
    *temp = 0; *hum = 0; return ESP_OK; 
}