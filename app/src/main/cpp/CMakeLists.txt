cmake_minimum_required(VERSION 3.22.1)
project(usblooper)

find_package(oboe REQUIRED CONFIG)

add_library(usblooper SHARED
    native-lib.cpp
    AudioEngine.cpp
)

target_include_directories(usblooper PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(usblooper
    oboe::oboe
    android
    log
)
