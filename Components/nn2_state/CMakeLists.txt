idf_component_register(
    SRCS "nn2_state.c"
    INCLUDE_DIRS "include"
    REQUIRES
        nn2_types
        esp_timer
        freertos
)
