# src/main is included for app_config.h, so the test uses the firmware's settings
# esp_psram is not called directly, but without it the external memory is silently off
idf_component_register(SRCS "main.c"
                       INCLUDE_DIRS "." "../../../src/main"
                       PRIV_REQUIRES fx midi_clock novelty tempogram tracker
                                     esp_timer esp_psram)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wall -Wextra -Wdouble-promotion -Wshadow)
