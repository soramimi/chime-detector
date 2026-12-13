cmake_minimum_required(VERSION 3.12)

# Pull in SDK (must be before project)
include(pico_sdk_import.cmake)

project($ENV{NAME} C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

# Initialize the SDK
pico_sdk_init()



add_executable($ENV{NAME}
        main.cpp
        ToneDetector.cpp
        )

# Pull in our (to be renamed) simple get you started dependencies
target_link_libraries($ENV{NAME} pico_stdlib hardware_i2c hardware_adc hardware_sync)

if(PICO_BOARD STREQUAL "pico_w")
    if(NOT TARGET pico_cyw43_arch_lwip_poll)
        message(FATAL_ERROR "Initialize the Pico SDK lib/cyw43-driver and lib/lwip submodules")
    endif()
    target_sources($ENV{NAME} PRIVATE Multicast.cpp)
    target_include_directories($ENV{NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions($ENV{NAME} PRIVATE CHIME_WIFI=1)
    target_link_libraries($ENV{NAME} pico_cyw43_arch_lwip_poll)
endif()

# create map/bin/hex file etc.
pico_add_extra_outputs($ENV{NAME})

