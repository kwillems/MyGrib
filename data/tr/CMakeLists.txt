find_package(Qt6 REQUIRED COMPONENTS LinguistTools)
file(GLOB TRANSLATION_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.ts")

add_custom_target(translations_update
    COMMAND Qt6::lupdate "${PROJECT_SOURCE_DIR}/src" -ts ${TRANSLATION_FILES}
    VERBATIM)
qt6_add_translation(TRANSLATION_QM ${TRANSLATION_FILES})
add_custom_target(translations ALL DEPENDS ${TRANSLATION_QM})
