#include "nn2_app.h"
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_err.h"
#include "nn2_board.h"
#include "nn2_board_wiring.h"
#include "esp_log.h"

// Panggil header teman-temanmu
#include "adxl345.h"
#include "htu21d.h"
#include "sd_card.h"
#include "oled.h"

// BUAT DUA QUEUE AGAR TIDAK REBUTAN
QueueHandle_t queue_for_sd;
QueueHandle_t queue_for_oled;


// TASK 1: Baca Sensor
void task_read_sensors(void *pvParameters)
{
    sensor_data_t data;

    while (1)
    {
        // Data dummy untuk pengujian
        data.suhu = 25.5;
        data.hum = 60.0;

        data.vib_x = 0.1;
        data.vib_y = 0.2;
        data.vib_z = 1.0;

        // Kirim data ke SD Card
        if (xQueueSend(queue_for_sd, &data, 0) != pdPASS)
        {
            ESP_LOGW("SENSOR", "SD Queue penuh!");
        }

        // Kirim data terbaru ke OLED
        xQueueOverwrite(queue_for_oled, &data);

        // Interval pembacaan sensor 1 detik
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}


// TASK 2: Tulis ke SD Card
void task_write_sd(void *pvParameters) {
    sensor_data_t data;
    char csv_row[128];
    while(1) {
        if(xQueueReceive(queue_for_sd, &data, portMAX_DELAY) == pdTRUE) {
            snprintf(csv_row, sizeof(csv_row), "%.2f,%.2f,%.2f,%.2f,%.2f",
                     data.suhu, data.hum, data.vib_x, data.vib_y, data.vib_z);

            // Nanti buka komentar ini:
            // sd_card_append_csv("/sdcard/log.csv", csv_row);

            printf("Logging to SD: %s\n", csv_row);
        }
    }
}

// TASK 3: Update OLED

void task_update_display(void *pvParameters)
{
    sensor_data_t data;
    char text_buf[32];

    while (1)
    {
        // Menunggu data terbaru dari Queue OLED
        if (xQueueReceive(
                queue_for_oled,
                &data,
                portMAX_DELAY
            ) == pdTRUE)
        {
            // 1. Bersihkan framebuffer
            ESP_ERROR_CHECK(oled_clear());

            // 2. Tampilkan judul
            ESP_ERROR_CHECK(
                oled_print_string(0, 0, "MOTOR MONITOR")
            );

            // 3. Tampilkan suhu
            snprintf(
                text_buf,
                sizeof(text_buf),
                "T: %.1f C",
                data.suhu
            );

            ESP_ERROR_CHECK(
                oled_print_string(0, 8, text_buf)
            );

            // 4. Tampilkan kelembapan
            snprintf(
                text_buf,
                sizeof(text_buf),
                "H: %.1f %%",
                data.hum
            );

            ESP_ERROR_CHECK(
                oled_print_string(0, 16, text_buf)
            );

            // 5. Tampilkan getaran sumbu X
            snprintf(
                text_buf,
                sizeof(text_buf),
                "X: %.2f g",
                data.vib_x
            );

            ESP_ERROR_CHECK(
                oled_print_string(0, 24, text_buf)
            );

            // 6. Tampilkan getaran sumbu Y
            snprintf(
                text_buf,
                sizeof(text_buf),
                "Y: %.2f g",
                data.vib_y
            );

            ESP_ERROR_CHECK(
                oled_print_string(0, 32, text_buf)
            );

            // 7. Tampilkan getaran sumbu Z
            snprintf(
                text_buf,
                sizeof(text_buf),
                "Z: %.2f g",
                data.vib_z
            );

            ESP_ERROR_CHECK(
                oled_print_string(0, 40, text_buf)
            );

            // 8. Kirim framebuffer ke layar OLED
            ESP_ERROR_CHECK(oled_update());
        }
    }
}


// FUNGSI UTAMA YANG DIPANGGIL OLEH main.c
void nn2_app_start(void) {
    // 1. Init Bus (Hanya sekali!)
    board_spi_init();
    board_i2c_init();

    // 2. Init Device
    // OLED pakai bus dari nn2_board (sesuai library Yusril)
    ESP_ERROR_CHECK(oled_init_with_bus(i2c_bus_handle));

    // HTU21D menumpang di bus I2C yang sama (alamat 0x40)
    ESP_ERROR_CHECK(htu21d_init_with_bus(i2c_bus_handle));

    // (Nanti kalau Farrel, Abizar, Shidqi udah jadi, tambahkan init mereka di sini)

    // 3. Buat Queue (Length-nya 1 aja karena kita pakai xQueueOverwrite)
    // 3. Buat Queue

    // Queue SD: kapasitas 20
    queue_for_sd = xQueueCreate(
        20,
        sizeof(sensor_data_t)
    );

    // Queue OLED: kapasitas 1
    queue_for_oled = xQueueCreate(
        1,
        sizeof(sensor_data_t)
    );

    // Periksa keberhasilan pembuatan Queue
    if (queue_for_sd == NULL || queue_for_oled == NULL)
    {
        ESP_LOGE("APP", "Queue creation failed!");
        return;
    }

    // 4. Buat Task
    xTaskCreate(task_read_sensors, "ReadSensors", 4096, NULL, 5, NULL);
    xTaskCreate(task_write_sd, "WriteSD", 4096, NULL, 4, NULL);
    xTaskCreate(task_update_display, "Display", 4096, NULL, 3, NULL);
}