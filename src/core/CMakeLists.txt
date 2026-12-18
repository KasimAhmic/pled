set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS header_pins.json)
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/header_pins.json pin_json)
set(pin_numbers)
foreach(gpio RANGE 0 28)
    string(JSON pin GET "${pin_json}" ${gpio})
    list(APPEND pin_numbers ${pin})
endforeach()
list(JOIN pin_numbers "," HEADER_NUMBERS)
configure_file(header_pins.hpp.in generated/header_pins.hpp @ONLY)

set(PLED_FS_OFFSET 0x333000 CACHE INTERNAL "Pico 2 W LittleFS start offset")
configure_file(flash_geometry.hpp.in generated/flash_geometry.hpp @ONLY)

get_filename_component(littlefs_dir "${CMAKE_CURRENT_SOURCE_DIR}/../../external/littlefs" ABSOLUTE)
add_library(lfs STATIC ${littlefs_dir}/lfs.c ${littlefs_dir}/lfs_util.c)
target_include_directories(lfs PUBLIC ${littlefs_dir})
target_compile_features(lfs PRIVATE c_std_11)
if(MSVC)
    # LittleFS log macros forward variadic arguments using standard expansion.
    target_compile_options(lfs PRIVATE /Zc:preprocessor)
endif()

add_library(pled_core STATIC
    ../application.cpp
    ../settings.cpp
    animation.cpp
    config_parser.cpp
    configuration.cpp
    http.cpp
    power.cpp
    provisioning.cpp
    record_store.cpp
    usb_protocol.cpp
)
target_include_directories(pled_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}/generated
)
target_link_libraries(pled_core PUBLIC lfs)
target_compile_features(pled_core PUBLIC cxx_std_23)
target_include_directories(pled_core SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../external/json/include)
