# The following five lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.16)

if(DEFINED CONFIG_CASE)
    add_compile_definitions(CONFIG_CASE=${CONFIG_CASE})
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(m1-2-rt)
