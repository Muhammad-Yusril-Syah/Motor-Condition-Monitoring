
idf_component_register(
    SRCS "nn2_board.c"

    INCLUDE_DIRS
        "include"

    REQUIRES
        esp_driver_spi
        esp_driver_i2c

    PRIV_REQUIRES
        log
)