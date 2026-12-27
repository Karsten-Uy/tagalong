idf_component_register(SRCS "driver_controls.c"
                       INCLUDE_DIRS "include"
                       PRIV_REQUIRES dsp_math esp_adc esp_driver_gpio esp_driver_ledc)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wall -Wextra -Wdouble-promotion -Wshadow)
