idf_component_register(SRCS "driver_display.c"
                       INCLUDE_DIRS "include"
                       PRIV_REQUIRES esp_driver_gpio esp_rom)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wall -Wextra -Wdouble-promotion -Wshadow)
