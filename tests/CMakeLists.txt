# Synthetic regular lat/lon grids generated with ecCodes. Both editions
# contain 10 m wind components, with u = index % 7 and v = u + 1.
# GRIB2 repeats the fields at +3 h to exercise timeline navigation.
foreach(edition IN ITEMS 1 2)
    set(test_name "startup_grib${edition}")
    set(home "${CMAKE_CURRENT_BINARY_DIR}/${test_name}")
    file(MAKE_DIRECTORY "${home}")
    add_test(NAME ${test_name} COMMAND MyGrib --check-startup --check-meteotable -Ini:appLanguage=nl
        "${CMAKE_CURRENT_SOURCE_DIR}/wind.grib${edition}")
    set_tests_properties(${test_name} PROPERTIES
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        ENVIRONMENT "HOME=${home};XDG_CONFIG_HOME=${home}/config;XDG_DATA_HOME=${home}/data;QT_QPA_PLATFORM=offscreen"
        TIMEOUT 30)
endforeach()

add_test(NAME version_info COMMAND MyGrib --version)
set_tests_properties(version_info PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    PASS_REGULAR_EXPRESSION "MyGrib-${XYGRIB_VERSION} ${XYGRIB_VERSION_DATE} Qt 6[.][0-9.]+ · [A-Za-z0-9_]+")

add_executable(version_test version.cpp)
target_link_libraries(version_test PRIVATE Qt6::Core)
add_test(NAME version_order COMMAND version_test)

# Synthetic ecCodes GRIB2 with two forecast times. Wind 5 m/s, eastward
# current 1 m/s, waves 2 m, water 13 C, cloud 80%, dew point 5 C, snow 15 cm.
set(home "${CMAKE_CURRENT_BINARY_DIR}/forecast_units")
file(MAKE_DIRECTORY "${home}")
set(rows)
foreach(row RANGE 0 36)
    list(APPEND rows "-Ini:forecast/row${row}=true")
endforeach()
add_test(NAME forecast_units COMMAND MyGrib --check-startup --check-meteotable
    --check-forecast-units -Ini:appLanguage=nl -Ini:forecast/timeZone=UTC+3
    -Ini:forecast/unitsTemp=°F -Ini:forecast/unitsWindSpeed=km/h
    -Ini:forecast/waveHeightUnit=ft -Ini:forecast/unitsCurrentSpeed=m/s
    -Ini:forecast/almanac=true ${rows} "${CMAKE_CURRENT_SOURCE_DIR}/marine.grib2")
set_tests_properties(forecast_units PROPERTIES
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    ENVIRONMENT "HOME=${home};XDG_CONFIG_HOME=${home}/config;XDG_DATA_HOME=${home}/data;QT_QPA_PLATFORM=offscreen"
    TIMEOUT 30)

set(home "${CMAKE_CURRENT_BINARY_DIR}/forecast_profiles")
file(MAKE_DIRECTORY "${home}")
add_test(NAME forecast_profiles COMMAND MyGrib --check-startup --check-meteotable
    --check-profiles -Ini:appLanguage=nl -Ini:forecast/profile=personal
    -Ini:forecast/unitsTemp=°C "${CMAKE_CURRENT_SOURCE_DIR}/marine.grib2")
set_tests_properties(forecast_profiles PROPERTIES
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    ENVIRONMENT "HOME=${home};XDG_CONFIG_HOME=${home}/config;XDG_DATA_HOME=${home}/data;QT_QPA_PLATFORM=offscreen"
    TIMEOUT 30)

set(home "${CMAKE_CURRENT_BINARY_DIR}/main_window")
file(MAKE_DIRECTORY "${home}")
add_test(NAME main_window COMMAND MyGrib --check-startup --check-window -Ini:marineOffline=true
    -Ini:appLanguage=nl -Ini:showIsotherms=true --check-wind-default "${CMAKE_CURRENT_SOURCE_DIR}/marine.grib2")
set_tests_properties(main_window PROPERTIES
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    ENVIRONMENT "HOME=${home};XDG_CONFIG_HOME=${home}/config;XDG_DATA_HOME=${home}/data;QT_QPA_PLATFORM=offscreen"
    TIMEOUT 30)

add_executable(marine_tile_test marine_tile.cpp ../src/MarineTile.cpp)
target_include_directories(marine_tile_test PRIVATE ../src)
target_link_libraries(marine_tile_test PRIVATE Qt6::Gui ${ZLIB_LIBRARIES})
add_test(NAME marine_tile COMMAND marine_tile_test)

if(APPLE)
    add_test(NAME metal_shadow COMMAND MyGrib --check-metal)
    add_test(NAME metal_wind COMMAND MyGrib --check-metal-wind)
    set_tests_properties(metal_wind PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
    set_tests_properties(metal_shadow metal_wind PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 30)
endif()

add_executable(gribtools_test gribtools.cpp)
target_link_libraries(gribtools_test PRIVATE Qt6::Core)
add_test(NAME gribtools COMMAND gribtools_test)

add_executable(wind_projection_test wind_projection.cpp ../src/map/Projection.cpp
    ../src/map/Projection_libproj.cpp ../src/map/Projection.h)
set_target_properties(wind_projection_test PROPERTIES AUTOMOC ON)
target_include_directories(wind_projection_test PRIVATE ../src ../src/map ${PROJ_INCLUDE_DIRS})
target_link_libraries(wind_projection_test PRIVATE Qt6::Core ${PROJ_LIBRARIES})
add_test(NAME wind_projection COMMAND wind_projection_test)

add_executable(download_test downloads.cpp ../src/DownloadCatalog.cpp
    ../src/DownloadDialog.cpp ../src/DownloadMap.cpp)
target_link_libraries(download_test PRIVATE dwdwind map util ${LIBNOVA_LIBRARY} ${PROJ_LIBRARIES}
    ${ZLIB_LIBRARIES} ${BZIP2_LIBRARIES})
add_test(NAME downloads COMMAND download_test)
set_tests_properties(downloads PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)

if(AEC_INCLUDE_DIR AND AEC_LIBRARY)
    add_executable(dwd_wind_test dwdwind.cpp ../src/DownloadCatalog.cpp)
    target_include_directories(dwd_wind_test PRIVATE ../src ${AEC_INCLUDE_DIR})
    target_link_libraries(dwd_wind_test PRIVATE dwdwind ${AEC_LIBRARY})
    add_test(NAME dwd_wind COMMAND dwd_wind_test)
endif()

add_executable(transfer_test transfer.cpp ../src/DownloadTransfer.cpp)
target_include_directories(transfer_test PRIVATE ../src)
target_link_libraries(transfer_test PRIVATE Qt6::Widgets Qt6::Network)
add_test(NAME transfer COMMAND transfer_test)
set_tests_properties(transfer PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)

if(MYGRIB_OPEN_METEO)
    add_executable(open_meteo_test openmeteo.cpp ../src/DownloadCatalog.cpp)
    target_include_directories(open_meteo_test PRIVATE ../src ${AEC_INCLUDE_DIR})
    target_include_directories(open_meteo_test PRIVATE $<TARGET_PROPERTY:dwdwind,INCLUDE_DIRECTORIES>)
    add_dependencies(open_meteo_test omcore_build)
    target_link_libraries(open_meteo_test PRIVATE dwdwind)
    add_test(NAME open_meteo COMMAND open_meteo_test)
endif()

add_executable(ewam_test ewam.cpp ../src/DownloadCatalog.cpp)
target_include_directories(ewam_test PRIVATE ../src)
target_link_libraries(ewam_test PRIVATE dwdwind ${BZIP2_LIBRARIES})
set(ewam_file "${CMAKE_CURRENT_BINARY_DIR}/ewam.grib2")
add_test(NAME ewam COMMAND ewam_test "${ewam_file}")
set_tests_properties(ewam PROPERTIES FIXTURES_SETUP wave_file)
set(home "${CMAKE_CURRENT_BINARY_DIR}/startup_ewam")
file(MAKE_DIRECTORY "${home}")
add_test(NAME startup_ewam COMMAND MyGrib --check-startup --check-ewam
    -Ini:marineOffline=true -Ini:appLanguage=nl "${ewam_file}")
set_tests_properties(startup_ewam PROPERTIES FIXTURES_REQUIRED wave_file
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    ENVIRONMENT "HOME=${home};XDG_CONFIG_HOME=${home}/config;XDG_DATA_HOME=${home}/data;QT_QPA_PLATFORM=offscreen"
    TIMEOUT 30)

add_executable(map_credits_test map_credits.cpp ../src/MapCredits.cpp)
target_include_directories(map_credits_test PRIVATE ../src)
target_link_libraries(map_credits_test PRIVATE Qt6::Widgets)
add_test(NAME map_credits COMMAND map_credits_test)
set_tests_properties(map_credits PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 15)

add_test(NAME offline_nl COMMAND MyGrib --benchmark-nl)
set_tests_properties(offline_nl PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
add_test(NAME offline_world COMMAND MyGrib --benchmark-world)
set_tests_properties(offline_world PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
add_test(NAME offline_nl_original COMMAND MyGrib --benchmark-nl --original-contours)
set_tests_properties(offline_nl_original PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
add_test(NAME offline_auto COMMAND MyGrib --check-offline-auto)
set_tests_properties(offline_auto PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
