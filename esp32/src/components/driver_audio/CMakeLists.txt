idf_component_register(SRCS "driver_audio.c"
                       INCLUDE_DIRS "include"
                       PRIV_REQUIRES esp_driver_i2s)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wall -Wextra -Wdouble-promotion -Wshadow)
