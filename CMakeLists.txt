# The following lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.16)

# Pull in the ESP-IDF build system.
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# Project name (also used for the output .bin file).
project(motor_condition_monitoring)
