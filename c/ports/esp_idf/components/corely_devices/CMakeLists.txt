include(${CMAKE_CURRENT_LIST_DIR}/../../../../sources.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/../../../../../devicelink/c/sources.cmake)

idf_component_register(
    SRCS ${CORELY_CORE_SOURCES} ${DL_SOURCES} ${CORELY_THIRD_PARTY_SOURCES}
    INCLUDE_DIRS ${CORELY_CORE_INCLUDE_DIRS} ${DL_INCLUDE_DIRS}
)

if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    target_include_directories(${COMPONENT_LIB} SYSTEM PUBLIC ${CORELY_THIRD_PARTY_INCLUDE_DIRS})
    target_compile_definitions(${COMPONENT_LIB} PUBLIC ${CORELY_DEFINITIONS})
    target_compile_options(${COMPONENT_LIB} PRIVATE -std=c11)
    corely_apply_warnings()
    dl_apply_warnings()
endif()
