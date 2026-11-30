idf_component_register(SRCS "nn2_board.c"
                       INCLUDE_DIRS "include"
                       REQUIRES driver spi_master esp_driver_i2c)