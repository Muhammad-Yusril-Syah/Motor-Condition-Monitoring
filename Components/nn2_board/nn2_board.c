
#include "nn2_board.h"

#include "driver/i2c_master.h"
#include "driver/spi_master.h"

#include "esp_log.h"
#include "esp_err.h"

/* =====================================================
 * LOG TAG
 * ===================================================== */

static const char *TAG = "nn2_board";

/* =====================================================
 * BUS STATE
 * ===================================================== */

i2c_master_bus_handle_t i2c_bus_handle = NULL;

static bool spi_mpu_ready = false;
static bool spi_sd_ready = false;

/* =====================================================
 * PRIVATE SPI INITIALIZATION
 * ===================================================== */

static esp_err_t init_one_spi(
    spi_host_device_t host,
    int sck,
    int mosi,
    int miso,
    const char *name
)
{
    spi_bus_config_t bus_config = {
        .mosi_io_num = mosi,
        .miso_io_num = miso,
        .sclk_io_num = sck,

        .quadwp_io_num = -1,
        .quadhd_io_num = -1,

        .max_transfer_sz = 4096,
    };

    esp_err_t err = spi_bus_initialize(
        host,
        &bus_config,
        SPI_DMA_CH_AUTO
    );

    if (err != ESP_OK) {
        ESP_LOGE(
            TAG,
            "%s initialization failed: %s",
            name,
            esp_err_to_name(err)
        );

        return err;
    }

    ESP_LOGI(
        TAG,
        "%s ready: SCK=%d MOSI=%d MISO=%d",
        name,
        sck,
        mosi,
        miso
    );

    return ESP_OK;
}

/* =====================================================
 * INITIALIZE SPI2 AND SPI3
 * ===================================================== */

esp_err_t board_spi_init(void)
{
    esp_err_t err;

    /* SPI2 for MPU9250 */

    if (!spi_mpu_ready) {

        err = init_one_spi(
            BOARD_SPI_MPU_HOST,
            PIN_MPU_SCK,
            PIN_MPU_MOSI,
            PIN_MPU_MISO,
            "SPI2 MPU"
        );

        if (err != ESP_OK) {
            return err;
        }

        spi_mpu_ready = true;
    }

    /* SPI3 for MicroSD */

    if (!spi_sd_ready) {

        err = init_one_spi(
            BOARD_SPI_SD_HOST,
            PIN_SD_SCK,
            PIN_SD_MOSI,
            PIN_SD_MISO,
            "SPI3 SD"
        );

        if (err != ESP_OK) {
            return err;
        }

        spi_sd_ready = true;
    }

    ESP_LOGI(
        TAG,
        "SPI buses initialized: MPU=SPI2, SD=SPI3"
    );

    ESP_LOGI(
        TAG,
        "CS pins: MPU=%d SD=%d",
        PIN_MPU_CS,
        PIN_SD_CS
    );

    return ESP_OK;
}

/* =====================================================
 * INITIALIZE I2C0
 * ===================================================== */

esp_err_t board_i2c_init(void)
{
    if (i2c_bus_handle != NULL) {
        ESP_LOGW(TAG, "I2C bus already initialized");
        return ESP_OK;
    }

    const i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,

        .sda_io_num = PIN_I2C_SDA,
        .scl_io_num = PIN_I2C_SCL,

        .clk_source = I2C_CLK_SRC_DEFAULT,

        .glitch_ignore_cnt = 7,

        .flags.enable_internal_pullup = true,
    };

    esp_err_t err = i2c_new_master_bus(
        &bus_config,
        &i2c_bus_handle
    );

    if (err != ESP_OK) {

        ESP_LOGE(
            TAG,
            "I2C initialization failed: %s",
            esp_err_to_name(err)
        );

        i2c_bus_handle = NULL;

        return err;
    }

    ESP_LOGI(
        TAG,
        "I2C0 ready: SDA=%d SCL=%d Speed=%d Hz",
        PIN_I2C_SDA,
        PIN_I2C_SCL,
        BOARD_I2C_SPEED_HZ
    );

    return ESP_OK;
}

/* =====================================================
 * GET I2C BUS HANDLE
 * ===================================================== */

i2c_master_bus_handle_t board_get_i2c_bus_handle(void)
{
    return i2c_bus_handle;
}