idf_component_register(SRCS "novelty.c"
                            "novelty_fft.c"
                       INCLUDE_DIRS "include"
                       PRIV_REQUIRES dsp_math)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wall -Wextra -Wdouble-promotion -Wshadow)
