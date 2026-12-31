# esp_psram is not called directly, but without it the external memory is silently off
idf_component_register(SRCS "main.c"
                            "audio_source.c"
                            "task_audio.c"
                            "task_controls.c"
                            "task_display.c"
                            "task_novelty.c"
                            "task_tempogram.c"
                            "tasks.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES beat_clock click controls denoise driver_audio driver_audio_in
                                     driver_control driver_display driver_midi fx
                                     midi_clock novelty output tempogram tracker
                                     esp_partition esp_psram esp_timer)
target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wall -Wextra -Wdouble-promotion -Wshadow)
