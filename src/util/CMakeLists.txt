set(UTIL_HDRS
Font.h
Orthodromie.h
Settings.h
SylkFile.h
Util.h
zuFile.h
)

set(UTIL_SRCS
Font.cpp
Orthodromie.cpp
Settings.cpp
Util.cpp
zuFile.cpp
)


add_library(util STATIC ${UTIL_SRCS} ${UTIL_HDRS})

target_include_directories (util PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

include_directories(${CMAKE_CURRENT_SOURCE_DIR}/.. ${CMAKE_CURRENT_SOURCE_DIR}/../map)
target_link_libraries(util Qt6::Widgets Qt6::Network Qt6::PrintSupport Qt6::Xml)
