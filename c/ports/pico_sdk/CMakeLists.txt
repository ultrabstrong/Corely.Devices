include(${CMAKE_CURRENT_LIST_DIR}/../../sources.cmake)

add_library(corely_devices STATIC ${CORELY_CORE_SOURCES} ${CORELY_THIRD_PARTY_SOURCES})
target_include_directories(corely_devices PUBLIC ${CORELY_CORE_INCLUDE_DIRS})
target_include_directories(corely_devices SYSTEM PUBLIC ${CORELY_THIRD_PARTY_INCLUDE_DIRS})
target_compile_definitions(corely_devices PUBLIC ${CORELY_DEFINITIONS})
corely_apply_warnings()
set_target_properties(corely_devices PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
