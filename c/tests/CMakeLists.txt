add_library(unity STATIC ${CMAKE_SOURCE_DIR}/third_party/unity/unity.c)
target_include_directories(unity PUBLIC ${CMAKE_SOURCE_DIR}/third_party/unity)

foreach(component IN LISTS CORELY_CORE_COMPONENTS)
    set(target test_${component})
    add_executable(${target} ${CMAKE_CURRENT_SOURCE_DIR}/${component}/test_${component}.c)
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
