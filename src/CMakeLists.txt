#add_subdirectory(openjpeg-2.3.0)
add_subdirectory(g2clib-1.6.0)
set(CMAKE_AUTOMOC ON)
add_subdirectory(GUI)
add_subdirectory(util)
add_subdirectory(map)

set(XYGRIB_HDRS
Astro.h
BoardPanel.h
ColorScale.h
ColorScaleWidget.h
DataColors.h
DataDefines.h
DataMeteoAbstract.h
DataPointInfo.h
DataQString.h
DateChooser.h
DialogBoxBase.h
DialogBoxColumn.h
DialogFonts.h
DialogGraphicsParams.h
DialogLoadGRIB.h
DialogProxy.h
DialogSelectMetar.h
DialogServerStatus.h
DialogUnits.h
FileLoader.h
FileLoaderGRIB.h
Grib2Record.h
GribAnimator.h
GribPlot.h
GribReader.h
GribRecord.h
GriddedPlotter.h
GriddedReader.h
GriddedRecord.h
ImageWriter.h
IrregularGridded.h
IsoLine.h
LonLatGrid.h
LongTaskMessage.h
LongTaskProgress.h
MainWindow.h
MapDrawer.h
MenuBar.h
Metar.h
MeteoTable.h
ForecastView.h
MeteoTableWidget.h
MeteotableOptionsDialog.h
RegularGridded.h
RegularGriddedPlot.h
SkewT.h
Stylesheet.h
Terrain.h
Therm.h
#Version.h
)

set(XYGRIB_SRCS
Astro.cpp
BoardPanel.cpp
ColorScale.cpp
ColorScaleWidget.cpp
DataColors.cpp
DataMeteoAbstract.cpp
DataPointInfo.cpp
DataQString.cpp
DateChooser.cpp
DialogBoxColumn.cpp
DialogFonts.cpp
DialogGraphicsParams.cpp
DialogLoadGRIB.cpp
DownloadCatalog.cpp
DownloadDialog.cpp
DownloadMap.cpp
RegionalDownload.cpp
DownloadTransfer.cpp
DialogProxy.cpp
DialogSelectMetar.cpp
DialogServerStatus.cpp
DialogUnits.cpp
FileLoaderGRIB.cpp
Grib2Record.cpp
GribAnimator.cpp
GribPlot.cpp
GribReader.cpp
GribRecord.cpp
GriddedPlotter.cpp
GriddedReader.cpp
GriddedRecord.cpp
ImageWriter.cpp
IrregularGridded.cpp
IsoLine.cpp
LonLatGrid.cpp
LongTaskMessage.cpp
LongTaskProgress.cpp
MainWindow.cpp
MapDrawer.cpp
MarineTile.cpp
MarineMap.cpp
OfflineNL.cpp
MapCredits.cpp
MenuBar.cpp
Metar.cpp
MeteoTable.cpp
ForecastView.cpp
MeteoTableWidget.cpp
MeteotableOptionsDialog.cpp
SkewT.cpp
SkewTWindow.cpp
Terrain.cpp
Therm.cpp
main.cpp
)
IF(WIN32)
  SET(XYGRIB_SRCS ${XYGRIB_SRCS} ../data/img/resource.rc)
ENDIF()


add_executable(${CMAKE_PROJECT_NAME} WIN32 MACOSX_BUNDLE ${XYGRIB_SRCS} ${XYGRIB_HDRS})

install(TARGETS
    ${CMAKE_PROJECT_NAME}
    BUNDLE DESTINATION ${PREFIX_BIN} RUNTIME DESTINATION ${PREFIX_BIN} PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

include_directories(${CMAKE_CURRENT_SOURCE_DIR}/util)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/map ${MAP_GENERATED_HEADERS})
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/GUI ${GUI_GENERATED_HEADERS})

target_link_libraries(${CMAKE_PROJECT_NAME} g2clib gui util map ${LIBNOVA_LIBRARY} ${OPENJPEG_LIBRARIES} Qt6::Widgets Qt6::Network Qt6::Xml Qt6::PrintSupport ${BZIP2_LIBRARIES} ${ZLIB_LIBRARIES} ${PROJ_LIBRARIES} ${PNG_LIBRARIES})

# Homebrew installs QtSvg separately. Make its framework and rpath visible
# to macdeployqt before it starts processing the SVG icon plugin.
if(APPLE)
    enable_language(OBJCXX)
    set_property(TARGET ${CMAKE_PROJECT_NAME} PROPERTY OBJCXX_STANDARD 17)
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE ForecastGlass.mm MetalShadow.mm WindMetal.cpp WindKernel.mm ParticleMetal.mm)
    set_source_files_properties(ForecastGlass.mm MetalShadow.mm WindKernel.mm ParticleMetal.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    find_package(Qt6 REQUIRED COMPONENTS Svg)
    target_link_libraries(${CMAKE_PROJECT_NAME} "-framework AppKit" "-framework Metal")
else()
    find_package(Qt6Svg QUIET)
endif()
if(TARGET Qt6::Svg)
    target_link_libraries(${CMAKE_PROJECT_NAME} Qt6::Svg)
endif()

# Sanitizers, part 2/2
if ( CMAKE_VERSION VERSION_GREATER 3.4 )
  if (NOT "${ENABLE_SANITIZER}" MATCHES "none")
     target_link_libraries(${CMAKE_PROJECT_NAME} -fsanitize=${ENABLE_SANITIZER})
  endif()
endif()

# Optional on platforms without a libaec package. OpenSkiron still works
# independently of the DWD decoder.
add_library(dwdwind STATIC DwdWind.cpp Ewam.cpp)
target_link_libraries(dwdwind PUBLIC Qt6::Core PRIVATE ${BZIP2_LIBRARIES})
find_path(AEC_INCLUDE_DIR libaec.h)
find_library(AEC_LIBRARY NAMES aec)
if(AEC_INCLUDE_DIR AND AEC_LIBRARY)
    target_include_directories(dwdwind PRIVATE ${AEC_INCLUDE_DIR})
    target_link_libraries(dwdwind PRIVATE ${AEC_LIBRARY})
    target_compile_definitions(dwdwind PRIVATE HAVE_LIBAEC)
else()
    message(STATUS "libaec not found, disabling direct ICON-D2 downloads from DWD")
endif()
target_link_libraries(${CMAKE_PROJECT_NAME} dwdwind)

target_sources(dwdwind PRIVATE OpenMeteo.cpp)
find_program(CARGO_EXECUTABLE cargo)
set(om_default OFF)
if(CARGO_EXECUTABLE AND AEC_INCLUDE_DIR AND AEC_LIBRARY AND (APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Linux") AND NOT CMAKE_CROSSCOMPILING)
    set(om_default ON)
endif()
option(MYGRIB_OPEN_METEO "Enable selective ICON-D2 downloads via Open-Meteo" ${om_default})
if(MYGRIB_OPEN_METEO)
    if(NOT CARGO_EXECUTABLE OR NOT AEC_INCLUDE_DIR OR NOT AEC_LIBRARY)
        message(FATAL_ERROR "Open-Meteo requires Cargo and libaec")
    endif()
    include(../cmake/OpenMeteo.cmake)
endif()
message(STATUS "Open-Meteo ICON-D2: ${MYGRIB_OPEN_METEO}")
