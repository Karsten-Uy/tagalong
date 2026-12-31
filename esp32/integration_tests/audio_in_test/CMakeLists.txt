cmake_minimum_required(VERSION 3.16)

# Test the real components with the real board settings
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../src/components")
set(SDKCONFIG_DEFAULTS   "${CMAKE_CURRENT_LIST_DIR}/../../src/sdkconfig.defaults")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# Only build what main needs, not all of ESP-IDF. Everything that main uses must then be
# in its PRIV_REQUIRES
idf_build_set_property(MINIMAL_BUILD ON)
project(audio_in_test)
