#include "nn2_board.h"
#include "nn2_board_wiring.h"
#include "driver/spi_master.h"
#include "driver/i2c_master.h"
#include "esp_log.h"

spi_device_handle_t spi_handle_adxl;
spi_device_handle_t spi_handle_sd;
i2c_master_bus_handle_t i2c_bus_handle = NULL;


void board_spi_init() {
    spi_bus_config_t buscfg = {
        .mosi_io_num = PIN_SPI_MOSI,
        .miso_io_num = PIN_SPI_MISO,
        .sclk_io_num = PIN_SPI_SCK,
        .quadwp_io_num = -1, .quadhd_io_num = -1,
        .max_transfer_sz = 4096
    };
    spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO);

    // Tambahkan device ADXL345 & SD Card ke bus yang sama
    spi_device_interface_config_t devcfg_adxl = { .clock_speed_hz = 5*1000*1000, .mode = 3, .spics_io_num = PIN_SPI_CS_ADXL, .queue_size = 1 };
    spi_bus_add_device(SPI2_HOST, &devcfg_adxl, &spi_handle_adxl);
    
    spi_device_interface_config_t devcfg_sd = { .clock_speed_hz = 10*1000*1000, .mode = 0, .spics_io_num = PIN_SPI_CS_SD, .queue_size = 1 };
    spi_bus_add_device(SPI2_HOST, &devcfg_sd, &spi_handle_sd);
}

void board_i2c_init() {
    // Gunakan API baru dari ESP-IDF 5.x
    const i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = PIN_I2C_SDA,
        .scl_io_num = PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &i2c_bus_handle));
}
