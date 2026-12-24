cmake_minimum_required(VERSION 3.16)

# Test the real components with the real board settings
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../src/components")
set(SDKCONFIG_DEFAULTS   "${CMAKE_CURRENT_LIST_DIR}/../../src/sdkconfig.defaults")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(sine_test)
