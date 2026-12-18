cmake_minimum_required(VERSION 3.20)

project(pled_tests LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# This is a standalone native-host project. Do not import the Pico SDK here.
if(CMAKE_CROSSCOMPILING)
    message(FATAL_ERROR
        "pled_tests must be configured with a native host compiler."
    )
endif()

option(PLED_SANITIZERS "Instrument all native code with ASan and UBSan (Clang or GCC)" OFF)
if(PLED_SANITIZERS)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU" OR CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
        message(FATAL_ERROR "Use clang++ or g++ with GNU-style flags for PLED_SANITIZERS")
    endif()
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined -fno-sanitize-recover=all)
endif()

enable_testing()

add_subdirectory(
    ../src/core
    ${CMAKE_CURRENT_BINARY_DIR}/core
)

if(MSVC)
    set(gtest_force_shared_crt ON CACHE BOOL
        "Use the same C runtime as the host test executable."
    )
endif()

add_subdirectory(
    ../external/googletest
    ${CMAKE_CURRENT_BINARY_DIR}/googletest
    EXCLUDE_FROM_ALL
)

add_subdirectory(
    ../external/json
    ${CMAKE_CURRENT_BINARY_DIR}/json
    EXCLUDE_FROM_ALL
)

add_executable(${PROJECT_NAME}
    power_test.cpp
    schedule_test.cpp
    application_test.cpp
    ../src/platform/pico/http_server.cpp
    ../src/platform/pico/ntp_client.cpp
    ntp_client_test.cpp
    http_transport_test.cpp
    http_test.cpp
    config_parser_test.cpp
    configuration_test.cpp
    usb_test.cpp
    animation_test.cpp
    record_store_test.cpp
    flash_geometry.cpp
    test_main.cpp
)

target_include_directories(${PROJECT_NAME} PRIVATE fakes ../src)

target_link_libraries(${PROJECT_NAME} PRIVATE
    pled_core
    GTest::gtest
    nlohmann_json::nlohmann_json
)

include(GoogleTest)

gtest_discover_tests(${PROJECT_NAME})
target_compile_definitions(pled_tests PRIVATE PLED_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
