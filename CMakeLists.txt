# Generated Cmake Pico project file

cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Initialise pico_sdk from installed location
# (note this can come from environment, CMake cache etc)

# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.3.1)
set(toolchainVersion 15_2_Rel1)
set(picotoolVersion 2.3.1)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================
set(PICO_BOARD pico2_w CACHE STRING "Board type")

# Pull in Raspberry Pi Pico SDK (must be before project)
include(pico_sdk_import.cmake)

project(pled C CXX ASM)

# Initialise the Raspberry Pi Pico SDK
pico_sdk_init()

# Add executable. Default name is the project name, version 0.1

add_library(lfs
    STATIC
        external/littlefs/lfs.c
        external/littlefs/lfs_util.c
)

target_include_directories(lfs PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/external/littlefs)

add_executable(pled
    src/main.cpp
    src/application.cpp
    src/file_system.cpp
    src/wifi.cpp
    src/http_server.cpp
)

pico_set_program_name(pled "pled")
pico_set_program_version(pled "0.1")

# Generate PIO header
pico_generate_pio_header(pled ${CMAKE_CURRENT_LIST_DIR}/src/ws2812.pio)

# Modify the below lines to enable/disable output over UART/USB
pico_enable_stdio_uart(pled 0)
pico_enable_stdio_usb(pled 1)

pico_set_lwip_httpd_content(pled PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}/web/index.html
	${CMAKE_CURRENT_SOURCE_DIR}/web/style.css
	${CMAKE_CURRENT_SOURCE_DIR}/web/script.js
)

# Add the standard library to the build
target_link_libraries(pled
    pico_stdlib
    hardware_pio
    hardware_flash
    pico_flash
    pico_cyw43_arch_lwip_threadsafe_background
    pico_lwip_http
    lfs
)

pico_add_linker_script_override_path(
	pled
	${CMAKE_CURRENT_SOURCE_DIR}/linker
	FILES pico_flash_region.ld
)

target_link_options(pled PRIVATE
	-Wl,--print-memory-usage
)

# Add the standard include files to the build
target_include_directories(pled PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/src
)

pico_add_extra_outputs(pled)
