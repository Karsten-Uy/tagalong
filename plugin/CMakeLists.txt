# The tempo tracker as a VST3 plugin and a Windows program. See README.md.
cmake_minimum_required(VERSION 3.22)
project(TempoFlow VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11) # MSVC needs this for static_assert

# ---- Tempo tracker ----------------------------------------------------------
# The same files as the firmware, compiled where they are. No JUCE in here.
set(ESP32 ${CMAKE_CURRENT_SOURCE_DIR}/../esp32/src)
set(COMPONENTS ${ESP32}/components)

add_library(beat_follower STATIC
    src/BeatFollower.cpp
    ${COMPONENTS}/novelty/novelty.c
    ${COMPONENTS}/novelty/novelty_fft.c
    ${COMPONENTS}/tempogram/tempogram.c
    ${COMPONENTS}/tempogram/tempogram_acf.c
    ${COMPONENTS}/tempogram/tempogram_fourier.c
    ${COMPONENTS}/tempogram/tempogram_peak.c
    ${COMPONENTS}/tracker/tracker.c
    ${COMPONENTS}/tracker/tracker_enable_fsm.c
    ${COMPONENTS}/tracker/tracker_energy.c
    ${COMPONENTS}/tracker/tracker_nco.c
    ${COMPONENTS}/tracker/tracker_phase_detector.c)
target_include_directories(beat_follower
    PUBLIC src
    PRIVATE
        ${ESP32}/main
        ${COMPONENTS}/dsp_math/include
        ${COMPONENTS}/novelty/include
        ${COMPONENTS}/tempogram/include
        ${COMPONENTS}/tracker/include)

enable_testing()
add_executable(test_beat_follower tests/test_beat_follower.cpp)
target_link_libraries(test_beat_follower PRIVATE beat_follower)
add_test(NAME beat_follower COMMAND test_beat_follower)

# ---- Plugin and standalone program ------------------------------------------
if(MINGW)
    message(WARNING "JUCE does not support MinGW, so only the test is built. "
                    "The plugin needs Visual Studio's C++ tools: see README.md")
    return()
endif()

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# Saved songs find the plugin by these two codes, so do not change them
juce_add_plugin(TempoFlow
    PRODUCT_NAME "Tempo Flow"
    COMPANY_NAME "autoMD"
    PLUGIN_MANUFACTURER_CODE Atmd
    PLUGIN_CODE Tflw
    FORMATS VST3 Standalone
    VST3_CATEGORIES Fx Analyzer
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

target_sources(TempoFlow PRIVATE
    src/PluginProcessor.cpp
    src/PluginEditor.cpp)

target_compile_definitions(TempoFlow PUBLIC
    JUCE_ASIO=1 # low latency in the standalone program, with an audio interface
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(TempoFlow
    PRIVATE
        beat_follower
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
