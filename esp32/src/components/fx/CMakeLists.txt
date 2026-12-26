idf_component_register(SRCS "fx_delay.c"
                       INCLUDE_DIRS "include")

target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wall -Wextra -Wdouble-promotion -Wshadow)
