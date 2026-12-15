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
    test_main.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    pled_core
    GTest::gtest
    nlohmann_json::nlohmann_json
)

include(GoogleTest)

gtest_discover_tests(${PROJECT_NAME})
