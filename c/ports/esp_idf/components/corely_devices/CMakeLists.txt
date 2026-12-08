include(${CMAKE_CURRENT_LIST_DIR}/../../../../sources.cmake)

idf_component_register(
    SRCS ${CORELY_CORE_SOURCES}
    INCLUDE_DIRS ${CORELY_CORE_INCLUDE_DIRS}
)

target_compile_options(${COMPONENT_LIB} PRIVATE ${CORELY_WARNINGS} -std=c11)
