#pragma once

/*
 * PROVISIONAL ESP32-S3 pin mapping.
 *
 * The exact board variant (DevKitC-1, DevKitM-1, XIAO, custom) has not been
 * confirmed yet. These pins are safe from the SoC side for every ESP32-S3
 * variant, but they must still be checked against the real board silkscreen
 * and wiring before flashing.
 * 
 *
 * ESP32-S3 GPIO rules used here:
 *   - valid range is 0-21 and 26-48 (GPIO 22-25 do not exist)
 *   - avoid 0, 3, 45, 46 (strapping pins)
 *   - avoid 19, 20 (native USB D-/D+)
 *   - avoid 26-32 (SPI flash)
 *   - avoid 33-37 (octal PSRAM on N16R8 style modules)
 */
#define PIN_I2C_SDA     8
#define PIN_I2C_SCL     9
#define PIN_SPI_SCK     12
#define PIN_SPI_MOSI    11
#define PIN_SPI_MISO    13
#define PIN_SPI_CS_ADXL 10
#define PIN_SPI_CS_SD   14
