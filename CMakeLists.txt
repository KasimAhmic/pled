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

# Pico-specific application and hardware integration.
add_executable(${PROJECT_NAME}
    src/main.cpp
    src/platform/pico/led_outputs.cpp
    src/platform/pico/file_system.cpp
    src/platform/pico/wifi.cpp
    src/platform/pico/ntp_client.cpp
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
    hardware_pwm
    hardware_dma
    hardware_pio
    hardware_flash
    pico_flash
    pico_cyw43_arch_lwip_poll
    pico_lwip_sntp
)

pico_set_program_name(${PROJECT_NAME} "pled")
pico_set_program_version(${PROJECT_NAME} "0.1")

# Generate PIO header.
pico_generate_pio_header(${PROJECT_NAME}
    ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/pico/ws2812.pio
)

pico_generate_pio_header(${PROJECT_NAME} ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/pico/apa102.pio)
pico_generate_pio_header(${PROJECT_NAME} ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/pico/sk6812.pio)

# Reserve the last 16 KiB of main SRAM for core 0's parser/SDK stack.
target_compile_definitions(pled PRIVATE PICO_STACK_SIZE=16384 PICO_STDIO_USB_STDOUT_TIMEOUT_US=2000)
# Configure standard I/O.
pico_enable_stdio_uart(${PROJECT_NAME} 0)
pico_enable_stdio_usb(${PROJECT_NAME} 1)

# Embed the web interface.
find_program(NODE_EXECUTABLE node REQUIRED)
set(asset_dir ${CMAKE_CURRENT_BINARY_DIR}/generated/web)
add_custom_command(
    OUTPUT ${asset_dir}/web_assets.hpp
    COMMAND ${NODE_EXECUTABLE} node_modules/typescript/bin/tsc -p tsconfig.build.json
    COMMAND ${NODE_EXECUTABLE} tools/assets.mjs ${asset_dir}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    DEPENDS tools/assets.mjs web/index.html web/style.css web/app.ts web/schema.ts
            web/schedule.ts external/tzdb/zones.json web/profiles.ts web/power.ts web/preview.ts web/session.ts src/core/header_pins.json
            tsconfig.build.json package-lock.json
    VERBATIM
)
target_sources(pled PRIVATE ${asset_dir}/web_assets.hpp)
target_include_directories(pled PRIVATE ${asset_dir})

# Use the same partition boundary in the linker and block-device address checks.
configure_file(linker/pico_flash_region.ld generated/linker/pico_flash_region.ld @ONLY)
pico_add_linker_script_override_path(
    ${PROJECT_NAME}
    ${CMAKE_CURRENT_BINARY_DIR}/generated/linker
    FILES pico_flash_region.ld
)

target_link_options(${PROJECT_NAME} PRIVATE
    -Wl,--defsym,RAM_LENGTH=0x7C000
    -Wl,--defsym,SCRATCH_Y_ORIGIN=0x2007C000
    -Wl,--defsym,SCRATCH_Y_LENGTH=0x4000
    -Wl,--print-memory-usage
)

pico_add_extra_outputs(${PROJECT_NAME})
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_program(NPM_EXECUTABLE NAMES npm.cmd npm REQUIRED)
add_custom_target(format
    COMMAND ${Python3_EXECUTABLE} tools/quality.py format
    COMMAND ${NPM_EXECUTABLE} run format
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    VERBATIM
)
add_custom_target(format-check
    COMMAND ${Python3_EXECUTABLE} tools/quality.py format-check
    COMMAND ${NPM_EXECUTABLE} run format:check
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    VERBATIM
)
add_custom_target(lint
    COMMAND ${Python3_EXECUTABLE} tools/quality.py tidy ${CMAKE_CURRENT_BINARY_DIR}
    COMMAND ${NPM_EXECUTABLE} run lint
    DEPENDS pled
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    VERBATIM
)
foreach(task IN ITEMS typecheck test)
    add_custom_target(web-${task}
        COMMAND ${NPM_EXECUTABLE} run ${task}
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        VERBATIM
    )
endforeach()
add_custom_target(test-native
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_CURRENT_SOURCE_DIR}/tests -B ${CMAKE_CURRENT_BINARY_DIR}/native
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_CURRENT_BINARY_DIR}/native --config Debug
    COMMAND ${CMAKE_CTEST_COMMAND} --test-dir ${CMAKE_CURRENT_BINARY_DIR}/native -C Debug --output-on-failure --no-tests=error
    VERBATIM
)
add_custom_target(verify-firmware
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_firmware.py ${CMAKE_CURRENT_BINARY_DIR} ${PLED_FS_OFFSET}
    DEPENDS pled
    VERBATIM
)
add_custom_target(check DEPENDS verify-firmware format-check lint web-typecheck web-test test-native)
