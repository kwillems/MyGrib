# Synthetic regular lat/lon grids generated with ecCodes. Both editions
# contain 10 m wind components, with u = index % 7 and v = u + 1.
foreach(edition IN ITEMS 1 2)
    set(test_name "startup_grib${edition}")
    set(home "${CMAKE_CURRENT_BINARY_DIR}/${test_name}")
    file(MAKE_DIRECTORY "${home}")
    add_test(NAME ${test_name} COMMAND XyGrib --check-startup -Ini:appLanguage=nl
        "${CMAKE_CURRENT_SOURCE_DIR}/wind.grib${edition}")
    set_tests_properties(${test_name} PROPERTIES
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        ENVIRONMENT "HOME=${home};XDG_CONFIG_HOME=${home}/config;XDG_DATA_HOME=${home}/data;QT_QPA_PLATFORM=offscreen"
        TIMEOUT 30)
endforeach()
