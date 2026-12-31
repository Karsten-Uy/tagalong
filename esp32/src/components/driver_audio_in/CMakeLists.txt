idf_component_register(SRCS "driver_audio_in.c"
                       INCLUDE_DIRS "include"
                       PRIV_REQUIRES esp_adc)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wall -Wextra -Wdouble-promotion -Wshadow)
