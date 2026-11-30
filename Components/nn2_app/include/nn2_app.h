#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Deklarasi fungsi utama
void nn2_app_start(void);

// Struct data (sebenarnya bisa ditaruh di sini atau di nn2_app.c)
typedef struct {
    float suhu;
    float hum;
    float vib_x, vib_y, vib_z;
} sensor_data_t;

#ifdef __cplusplus
}
#endif