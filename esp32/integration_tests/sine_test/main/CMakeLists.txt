# src/main is included for app_config.h, so the test uses the firmware's pins
idf_component_register(SRCS "main.c"
                       INCLUDE_DIRS "." "../../../src/main")

target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wall -Wextra -Wdouble-promotion -Wshadow)
