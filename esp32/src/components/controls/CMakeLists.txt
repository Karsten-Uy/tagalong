idf_component_register(SRCS "controls_buttons.c"
                            "controls_display.c"
                            "controls_knobs.c"
                            "controls_status.c"
                            "controls_tempo.c"
                       INCLUDE_DIRS "include"
                       PRIV_REQUIRES dsp_math)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wall -Wextra -Wdouble-promotion -Wshadow)
