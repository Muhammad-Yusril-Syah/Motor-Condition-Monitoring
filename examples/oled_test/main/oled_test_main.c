#include "oled.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "OLED_TEST";

void app_main(void)
{
    ESP_LOGI(TAG, "Memulai pengujian OLED");

    // SDA GPIO 8 dan SCL GPIO 9
    esp_err_t err = oled_init(I2C_NUM_0, 8, 9);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Inisialisasi OLED gagal: %s",
                 esp_err_to_name(err));
        return;
    }

    ESP_LOGI(TAG, "OLED berhasil diinisialisasi");

    while (1) {
        ESP_ERROR_CHECK(oled_clear());

        ESP_ERROR_CHECK(
            oled_print_string(0, 0, "COLD CHAIN")
        );

        ESP_ERROR_CHECK(
            oled_print_string(0, 16, "TEMP: 4.5 C")
        );

        ESP_ERROR_CHECK(
            oled_print_string(0, 24, "HUM: 65.0%")
        );

        ESP_ERROR_CHECK(
            oled_print_string(0, 40, "OLED TEST OK")
        );

        ESP_ERROR_CHECK(oled_update());

        ESP_LOGI(TAG, "Tampilan OLED diperbarui");

        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}
