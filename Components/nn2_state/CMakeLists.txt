idf_component_register(
    SRCS "mpu9250.c"
    INCLUDE_DIRS "include"
    REQUIRES
        esp_driver_spi
        freertos
        log
)
