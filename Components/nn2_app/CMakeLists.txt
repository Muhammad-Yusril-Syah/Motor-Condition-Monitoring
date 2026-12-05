idf_component_register(
    SRCS
        "nn2_app.c"

    INCLUDE_DIRS
        "include"

    REQUIRES
        nn2_board
        nn2_types
        mpu9250
        htu21d
        oled
        sd_card
)