cmake_minimum_required(VERSION 3.16)
# only main and what it requires (lc3, esp_timer, ...): the default is to build every ESP-IDF component
set(COMPONENTS main)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(c6_encode)
