# OLED SSD1306 Driver

Library untuk mengendalikan OLED berbasis SSD1306 beresolusi 128 × 64 menggunakan I2C pada ESP-IDF.

## Fitur

- Inisialisasi SSD1306 dengan I2C master driver ESP-IDF.
- Mendukung dua mode penggunaan:
  - **Standalone bus**: library membuat dan memiliki I2C bus melalui `oled_init()`.
  - **Shared bus**: library menggunakan I2C bus yang sudah dibuat aplikasi melalui `oled_init_with_bus()`.
- Framebuffer 1024 byte untuk layar 128 × 64 monochrome.
- Rendering teks menggunakan font ASCII 5 × 7.
- Mutex FreeRTOS untuk melindungi akses framebuffer dan proses update.

## Konfigurasi bawaan

| Parameter | Nilai bawaan |
|---|---|
| Controller | SSD1306 |
| Resolusi | 128 × 64 pixel |
| Alamat I2C | `0x3C` |
| Kecepatan I2C | `400000` Hz (400 kHz) |
| Ukuran framebuffer | 1024 byte |
| Font | ASCII `0x20`–`0x7E`, pola 5 × 7 |
| Ukuran cell karakter | 6 × 8 pixel |

Alamat dan kecepatan I2C dapat diubah melalui macro `OLED_I2C_ADDRESS` dan `OLED_I2C_SPEED_HZ` di `oled.h` sebelum kompilasi.

## API

Deklarasi API tersedia di `include/oled.h`.

| Fungsi | Kegunaan |
|---|---|
| `oled_init(i2c_port_num_t port, int sda, int scl)` | Membuat I2C bus dan menginisialisasi OLED. Bus dibuat dan dimiliki library. |
| `oled_init_with_bus(i2c_master_bus_handle_t bus_handle)` | Menginisialisasi OLED menggunakan I2C bus yang sudah dibuat aplikasi. |
| `oled_clear(void)` | Mengosongkan framebuffer di RAM; belum mengirim perubahan ke layar. |
| `oled_print_string(int x, int y, const char *text)` | Menggambar teks ke framebuffer pada koordinat pixel `(x, y)`. |
| `oled_update(void)` | Mengirim framebuffer ke OLED. |
| `oled_deinit(void)` | Melepaskan device OLED dan sumber daya yang dimiliki library. |

Semua fungsi mengembalikan `esp_err_t`; periksa nilai balik untuk mengetahui apakah operasi berhasil.

## Integrasi dengan `nn2_board` (shared I2C bus)

Untuk aplikasi Cold Chain, `nn2_board` menginisialisasi I2C bus yang juga digunakan sensor HTU21D. OLED harus menggunakan handle bus yang sama, bukan membuat bus I2C kedua.

Contoh pola inisialisasi:

```c
#include "esp_check.h"
#include "nn2_board.h"
#include "oled.h"

void display_init(void)
{
    ESP_ERROR_CHECK(board_i2c_init());

    i2c_master_bus_handle_t bus = board_get_i2c_bus_handle();
    ESP_ERROR_CHECK(oled_init_with_bus(bus));
}
```

Pada konfigurasi board Cold Chain yang digunakan saat ini, I2C bus memakai SDA GPIO 8 dan SCL GPIO 9. Pastikan konfigurasi board dan wiring perangkat sesuai sebelum pengujian hardware.

**Penting:** Jangan memanggil `oled_init()` ketika menggunakan shared bus dari `nn2_board`. Gunakan `oled_init_with_bus()` agar OLED tidak membuat bus kedua. Pada mode shared bus, kepemilikan dan penghapusan bus tetap menjadi tanggung jawab aplikasi/`nn2_board`.

## Contoh menampilkan teks

Contoh berikut dapat ditempatkan di task aplikasi setelah OLED berhasil diinisialisasi:

```c
#include "esp_check.h"
#include "oled.h"

void display_example(void)
{
    ESP_ERROR_CHECK(oled_clear());
    ESP_ERROR_CHECK(oled_print_string(0, 0,  "COLD CHAIN"));
    ESP_ERROR_CHECK(oled_print_string(0, 16, "TEMP: 4.5 C"));
    ESP_ERROR_CHECK(oled_print_string(0, 24, "HUM: 65.0%"));
    ESP_ERROR_CHECK(oled_update());
}
```

`oled_clear()` dan `oled_print_string()` hanya mengubah framebuffer di RAM. Panggil `oled_update()` untuk mengirim hasil gambar ke layar.

## Perilaku rendering teks

- Koordinat `(x, y)` dinyatakan dalam pixel, dengan titik awal di sudut kiri atas.
- Setiap karakter memakai cell 6 × 8 pixel: glyph 5 × 7 pixel ditambah ruang pemisah.
- Rentang karakter yang didukung adalah ASCII `0x20` sampai `0x7E`. Karakter di luar rentang tersebut diganti dengan `?`.
- Karakter newline (`\n`) memulai baris berikutnya pada koordinat x awal dan y bertambah 8 pixel.
- Tidak ada automatic word wrapping. Rendering berhenti ketika karakter berikutnya melewati batas kanan layar atau baris berikutnya melewati batas bawah layar.

## Sinkronisasi dan lifecycle

- Implementasi menggunakan mutex FreeRTOS untuk melindungi operasi framebuffer dan update.
- Pastikan task lain sudah berhenti memanggil API OLED sebelum `oled_deinit()` dipanggil.
- Pada mode standalone (`oled_init()`), `oled_deinit()` juga menghapus I2C bus yang dibuat library.
- Pada mode shared bus (`oled_init_with_bus()`), `oled_deinit()` hanya melepas device OLED; bus bersama tidak dihapus oleh library.

## Kompilasi dan status pengujian

Komponen OLED dan proyek uji mandiri di `examples/oled_test` telah berhasil dikompilasi menggunakan ESP-IDF 5.5.6.

Build berhasil hanya memverifikasi kompilasi dan linking. Pengujian fisik komunikasi I2C serta tampilan pada modul OLED belum dilakukan karena perangkat keras belum tersedia.
