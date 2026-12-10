add_library(unity STATIC ${CMAKE_SOURCE_DIR}/third_party/unity/unity.c)
target_include_directories(unity PUBLIC ${CMAKE_SOURCE_DIR}/third_party/unity)

set(CORELY_TESTS "")
foreach(component IN LISTS CORELY_CORE_COMPONENTS)
    list(APPEND CORELY_TESTS "${component}/test_${component}")
endforeach()
list(APPEND CORELY_TESTS
    host/test_host_ble
    host/test_host_board
    host/test_host_network
    host/test_host_storage
    sensors/test_bosch
    sensors/test_sampler
    sensors/test_sensirion
    sensors/test_tsl2591
    sensors/test_veml7700
)

foreach(test IN LISTS CORELY_TESTS)
    get_filename_component(target ${test} NAME)
    add_executable(${target} ${CMAKE_CURRENT_SOURCE_DIR}/${test}.c)
    target_link_libraries(${target} PRIVATE corely_core corely_port_host unity)
    target_compile_options(${target} PRIVATE ${CORELY_WARNINGS})
    add_test(NAME ${target} COMMAND ${target})
    set_tests_properties(${target} PROPERTIES
        TIMEOUT 60
        ENVIRONMENT "LLVM_PROFILE_FILE=${CMAKE_BINARY_DIR}/profiles/${target}.profraw")
endforeach()

add_executable(json_accepts ${CMAKE_CURRENT_SOURCE_DIR}/json/json_accepts.c)
target_link_libraries(json_accepts PRIVATE corely_core corely_port_host)
target_compile_options(json_accepts PRIVATE ${CORELY_WARNINGS})
