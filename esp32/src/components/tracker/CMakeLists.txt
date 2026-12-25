idf_component_register(SRCS "tracker.c"
                            "tracker_enable_fsm.c"
                            "tracker_energy.c"
                            "tracker_nco.c"
                            "tracker_phase_detector.c"
                       INCLUDE_DIRS "include"
                       PRIV_REQUIRES dsp_math)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wall -Wextra -Wdouble-promotion -Wshadow)
