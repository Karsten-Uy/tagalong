idf_component_register(SRCS "fx_chain.c"
                            "fx_delay.c"
                            "fx_tremolo.c"
                       INCLUDE_DIRS "include"
                       PRIV_REQUIRES dsp_math)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wall -Wextra -Wdouble-promotion -Wshadow)
