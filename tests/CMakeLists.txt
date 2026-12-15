# Synthetic regular lat/lon grids generated with ecCodes. Both editions
# contain 10 m wind components, with u = index % 7 and v = u + 1.
# GRIB2 repeats the fields at +3 h to exercise timeline navigation.
foreach(edition IN ITEMS 1 2)
    set(test_name "startup_grib${edition}")
    set(home "${CMAKE_CURRENT_BINARY_DIR}/${test_name}")
    file(MAKE_DIRECTORY "${home}")
    add_test(NAME ${test_name} COMMAND XyGrib --check-startup --check-meteotable -Ini:appLanguage=nl
        "${CMAKE_CURRENT_SOURCE_DIR}/wind.grib${edition}")
    set_tests_properties(${test_name} PROPERTIES
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        ENVIRONMENT "HOME=${home};XDG_CONFIG_HOME=${home}/config;XDG_DATA_HOME=${home}/data;QT_QPA_PLATFORM=offscreen"
        TIMEOUT 30)
endforeach()

add_test(NAME version_info COMMAND XyGrib --version)
set_tests_properties(version_info PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    PASS_REGULAR_EXPRESSION "XyGrib-${XYGRIB_VERSION} ${XYGRIB_VERSION_DATE} Qt 6[.][0-9.]+ · [A-Za-z0-9_]+")

add_executable(version_test version.cpp)
target_link_libraries(version_test PRIVATE Qt6::Core)
add_test(NAME version_order COMMAND version_test)
