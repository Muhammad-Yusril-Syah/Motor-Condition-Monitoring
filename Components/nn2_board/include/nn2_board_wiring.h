
#ifndef NN2_BOARD_WIRING_H
#define NN2_BOARD_WIRING_H

#include "driver/spi_common.h"

/* =====================================================
 * I2C BUS
 * ===================================================== */

#define BOARD_I2C_SPEED_HZ       400000

#define PIN_I2C_SDA              8
#define PIN_I2C_SCL              9

/* =====================================================
 * SPI HOST CONFIGURATION
 * ===================================================== */

#define BOARD_SPI_MPU_HOST       SPI2_HOST
#define BOARD_SPI_SD_HOST        SPI3_HOST

/* =====================================================
 * MPU9250 / MPU9255 - SPI2
 * ===================================================== */

#define PIN_MPU_CS               15
#define PIN_MPU_MOSI             16
#define PIN_MPU_MISO             18
#define PIN_MPU_SCK              17

#define BOARD_MPU_SPI_FREQ_HZ    500000
#define BOARD_MPU_SPI_MODE       3

/* =====================================================
 * MICRO SD - SPI3
 * ===================================================== */

#define PIN_SD_CS                14
#define PIN_SD_MOSI              5
#define PIN_SD_MISO              7
#define PIN_SD_SCK               6

#define BOARD_SD_SPI_FREQ_HZ     4000000
#define BOARD_SD_SPI_MODE        0

/* =====================================================
 * REAL-TIME STATUS GPIO
 * ===================================================== */

#define PIN_RT_STATUS0           21
#define PIN_RT_STATUS1           47
#define PIN_RT_STATUS2           4
#define PIN_RT_STATUS3           10
#define PIN_RT_TRACE             13

/* =====================================================
 * TEMPORARY COMPATIBILITY
 * For legacy components during migration.
 * Remove after ADXL345 is retired.
 * ===================================================== */

#define BOARD_SPI_HOST           BOARD_SPI_MPU_HOST

#define PIN_SPI_SCK              PIN_MPU_SCK
#define PIN_SPI_MOSI             PIN_MPU_MOSI
#define PIN_SPI_MISO             PIN_MPU_MISO

#define PIN_ADXL_CS              PIN_MPU_CS

#endif