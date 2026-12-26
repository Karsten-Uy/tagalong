idf_component_register(SRCS "driver_midi.c"
                       INCLUDE_DIRS "include"
                       PRIV_REQUIRES esp_timer)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wall -Wextra -Wdouble-promotion -Wshadow)
