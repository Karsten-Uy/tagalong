cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# Only build what main needs, not all of ESP-IDF. Everything that main uses must then be
# in its PRIV_REQUIRES
idf_build_set_property(MINIMAL_BUILD ON)
project(automd)
