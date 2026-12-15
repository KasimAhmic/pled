# Initially header-only so the project can be configured before portable
# implementations have been extracted from the existing firmware.
#
# Once the first portable .cpp file exists, use a STATIC library with the
# real source list and replace both INTERFACE usage scopes below with PUBLIC.
add_library(pled_core INTERFACE)

target_include_directories(pled_core INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_features(pled_core INTERFACE
    cxx_std_23
)
