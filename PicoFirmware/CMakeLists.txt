# Generated Cmake Pico project file

cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Initialise pico_sdk from installed location
# (note this can come from environment, CMake cache etc)

# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.2.0)
set(toolchainVersion 14_2_Rel1)
set(picotoolVersion 2.2.0-a4)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================
set(PICO_BOARD pico2_w CACHE STRING "Board type")

# Pull in Raspberry Pi Pico SDK (must be before project)
include(pico_sdk_import.cmake)

project(PicoFirmware C CXX ASM)

# Initialise the Raspberry Pi Pico SDK
pico_sdk_init()

# Add executable. Default name is the project name, version 0.1

add_executable(PicoFirmware
        src/main.c
        src/display/display.c
        src/display/canvas.c
        src/display/sprite.c
        src/display/font/font8.c
        src/display/font/font16.c
        src/display/font/font20.c
        src/display/font/font24.c
        src/display/font/inter16.c
        src/display/font/inter24.c
        src/display/font/font5x7.c
        src/input/input.c
        src/input/input_hw.c
        src/input/touch.c
        src/input/touch_hw.c
)

pico_set_program_name(PicoFirmware "PicoFirmware")
pico_set_program_version(PicoFirmware "0.1")

# Modify the below lines to enable/disable output over UART/USB
pico_enable_stdio_uart(PicoFirmware 0)
pico_enable_stdio_usb(PicoFirmware 1)

# Add the standard library to the build
target_link_libraries(PicoFirmware
        pico_stdlib hardware_spi hardware_dma hardware_gpio hardware_adc)

# Add the standard include files to the build
target_include_directories(PicoFirmware PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}
        ${CMAKE_CURRENT_LIST_DIR}/include
)

pico_add_extra_outputs(PicoFirmware)

