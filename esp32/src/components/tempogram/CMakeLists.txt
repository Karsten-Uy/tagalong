idf_component_register(SRCS "tempogram.c"
                            "tempogram_acf.c"
                            "tempogram_fourier.c"
                            "tempogram_peak.c"
                       INCLUDE_DIRS "include"
                       PRIV_REQUIRES dsp_math)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wall -Wextra -Wdouble-promotion -Wshadow)
