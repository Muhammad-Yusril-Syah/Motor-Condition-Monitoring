#pragma once
#include "esp_err.h"
#include "driver/spi_master.h"
esp_err_t sd_card_init(spi_device_handle_t handle);
esp_err_t sd_card_append_csv(const char* filename, const char* data_row);