# The C ABI and the OM format are still evolving. Pin the reviewed MIT
# implementation, including its headers, and build it entirely offline.
include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(omcore
    URL https://codeload.github.com/open-meteo/om-file-format-core-rs/tar.gz/fdf8670c60c31132ab838a804d635c892deec9ae
    URL_HASH SHA256=027e8645c64d0797021eba7f6a7855eb0e552ad5f66fc7a5c9b4410534f7295d
)
FetchContent_MakeAvailable(omcore)
set(omlib "${omcore_BINARY_DIR}/release/${CMAKE_STATIC_LIBRARY_PREFIX}om_file_format_core${CMAKE_STATIC_LIBRARY_SUFFIX}")
add_custom_command(OUTPUT "${omlib}"
    COMMAND "${CARGO_EXECUTABLE}" build --locked --offline --release --lib
        --target-dir "${omcore_BINARY_DIR}"
    WORKING_DIRECTORY "${omcore_SOURCE_DIR}"
    DEPENDS "${omcore_SOURCE_DIR}/Cargo.toml" "${omcore_SOURCE_DIR}/Cargo.lock"
    VERBATIM)
add_custom_target(omcore_build DEPENDS "${omlib}")
add_dependencies(dwdwind omcore_build)
target_include_directories(dwdwind PRIVATE "${omcore_SOURCE_DIR}/include")
target_compile_definitions(dwdwind PRIVATE HAVE_OMCORE)
target_link_libraries(dwdwind PRIVATE "${omlib}" ${CMAKE_DL_LIBS})
if(APPLE)
    target_link_libraries(dwdwind PRIVATE iconv "-framework Security" "-framework CoreFoundation")
endif()
