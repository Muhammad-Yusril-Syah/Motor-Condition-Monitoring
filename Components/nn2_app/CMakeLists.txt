idf_component_register(
    SRCS
        "nn2_app.c"

    INCLUDE_DIRS
        "include"

REQUIRES
    nn2_board
    nn2_types
    nn2_state
    nn2_config
    htu21d
    mpu9250
    oled
    sd_card
    rt_prof
)