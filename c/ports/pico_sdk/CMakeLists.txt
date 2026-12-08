include(${CMAKE_CURRENT_LIST_DIR}/../../sources.cmake)

add_library(corely_devices STATIC ${CORELY_CORE_SOURCES})
target_include_directories(corely_devices PUBLIC ${CORELY_CORE_INCLUDE_DIRS})
target_compile_options(corely_devices PRIVATE ${CORELY_WARNINGS})
set_target_properties(corely_devices PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
