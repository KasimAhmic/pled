cmake_minimum_required(VERSION 3.20)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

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

include(pico_sdk_import.cmake)

project(pled C CXX ASM)

pico_sdk_init()

# Portable application logic.
add_subdirectory(src/core)

# LittleFS.
add_library(lfs STATIC
    external/littlefs/lfs.c
    external/littlefs/lfs_util.c
)

target_include_directories(lfs PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/external/littlefs
)

# Pico-specific application and hardware integration.
add_executable(${PROJECT_NAME}
    src/main.cpp
    src/application.cpp
    src/platform/pico/file_system.cpp
    src/platform/pico/wifi.cpp
    src/platform/pico/http_server.cpp
)

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/pico
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    pled_core
    lfs
    pico_stdlib
    hardware_pio
    hardware_flash
    pico_flash
    pico_cyw43_arch_lwip_threadsafe_background
    pico_lwip_http
)

pico_set_program_name(${PROJECT_NAME} "pled")
pico_set_program_version(${PROJECT_NAME} "0.1")

# Generate PIO header.
pico_generate_pio_header(${PROJECT_NAME}
    ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/pico/ws2812.pio
)

# Configure standard I/O.
pico_enable_stdio_uart(${PROJECT_NAME} 0)
pico_enable_stdio_usb(${PROJECT_NAME} 1)

# Embed the web interface.
pico_set_lwip_httpd_content(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/web/index.html
    ${CMAKE_CURRENT_SOURCE_DIR}/web/style.css
    ${CMAKE_CURRENT_SOURCE_DIR}/web/script.js
)

# Retain the existing flash partition layout.
pico_add_linker_script_override_path(
    ${PROJECT_NAME}
    ${CMAKE_CURRENT_SOURCE_DIR}/linker
    FILES pico_flash_region.ld
)

target_link_options(${PROJECT_NAME} PRIVATE
    -Wl,--print-memory-usage
)

pico_add_extra_outputs(${PROJECT_NAME})
