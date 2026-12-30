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

# Lua 5.4.7 (lib/lua is the upstream source with LUA_32BITS switched on in luaconf.h, minus the
# command-line programs and the io, os, package and debug libraries a game has no use for)
file(GLOB LUA_SOURCES ${CMAKE_CURRENT_LIST_DIR}/lib/lua/*.c)

# FatFs R0.15 by ChaN, for the SD card (lib/fatfs, configured in ffconf.h)
set(FATFS_SOURCES lib/fatfs/ff.c lib/fatfs/ffunicode.c lib/fatfs/ffsystem.c)

# Turns a .lua file into a C array, so a script can be built into the firmware
function(embed_lua src symbol out)
    file(READ ${src} hex HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
    file(WRITE ${out} "#include <stddef.h>\nconst char ${symbol}[] = {${bytes}0};\nconst size_t ${symbol}_len = sizeof ${symbol} - 1;\n")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${src})
endfunction()
embed_lua(${CMAKE_CURRENT_LIST_DIR}/src/spike/bench.lua bench_lua ${CMAKE_CURRENT_BINARY_DIR}/bench_lua.c)

# Add executable. Default name is the project name, version 0.1

option(PFB_SPIKE "Build the C benchmark and Lua spike instead of the boot firmware" OFF)
if(PFB_SPIKE)
    set(ENTRY_SOURCES src/spike/spike_main.c src/spike/lua_spike.c ${CMAKE_CURRENT_BINARY_DIR}/bench_lua.c)
else()
    set(ENTRY_SOURCES src/main.c)
endif()

add_executable(PicoFirmware
        ${ENTRY_SOURCES}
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
        src/interface/lua_canvas.c
        src/interface/lua_input.c
        src/interface/lua_host.c
        src/storage/sd_spi.c
        src/storage/storage.c
        src/boot/boot.c
        src/boot/boot_verify.c
        src/boot/crc32.c
        src/boot/fault.c
        src/boot/fault_screen.c
        src/boot/supervisor.c
        ${LUA_SOURCES}
        ${FATFS_SOURCES}
)

pico_set_program_name(PicoFirmware "PicoFirmware")
pico_set_program_version(PicoFirmware "0.1")

# Modify the below lines to enable/disable output over UART/USB
pico_enable_stdio_uart(PicoFirmware 0)
pico_enable_stdio_usb(PicoFirmware 1)

# Add the standard library to the build
target_link_libraries(PicoFirmware
        pico_stdlib pico_multicore hardware_spi hardware_dma hardware_gpio hardware_adc)

# Add the standard include files to the build
target_include_directories(PicoFirmware PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}
        ${CMAKE_CURRENT_LIST_DIR}/include
        ${CMAKE_CURRENT_LIST_DIR}/lib/lua
        ${CMAKE_CURRENT_LIST_DIR}/lib/fatfs
        ${CMAKE_CURRENT_LIST_DIR}/src
)

pico_add_extra_outputs(PicoFirmware)

