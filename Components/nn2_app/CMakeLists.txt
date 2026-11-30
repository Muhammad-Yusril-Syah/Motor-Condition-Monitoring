idf_component_register(SRCS "nn2_app.c"
                       INCLUDE_DIRS "include"
                       REQUIRES nn2_board adxl345 sht31 sd_card oled freertos)