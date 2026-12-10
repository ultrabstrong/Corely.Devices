find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(CASES_JSON "${CMAKE_CURRENT_SOURCE_DIR}/../../conformance/cases.json")
set(CASES_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/../../../scripts/conformance.py")
set(CASES_HEADER "${CMAKE_CURRENT_BINARY_DIR}/generated/conformance.h")

add_custom_command(
    OUTPUT ${CASES_HEADER}
    COMMAND Python3::Interpreter ${CASES_SCRIPT} ${CASES_JSON} ${CASES_HEADER}
    DEPENDS ${CASES_JSON} ${CASES_SCRIPT}
)
add_custom_target(dl_conformance DEPENDS ${CASES_HEADER})

foreach(component IN LISTS DL_COMPONENTS ITEMS versions)
    set(target "test_${component}")
    add_executable(${target} ${CMAKE_CURRENT_SOURCE_DIR}/${component}/${target}.c)
    add_dependencies(${target} dl_conformance)
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
    target_link_libraries(${target} PRIVATE corely_devicelink corely_port_host unity)
    target_compile_options(${target} PRIVATE ${CORELY_WARNINGS})
    set_target_properties(${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
    add_test(NAME ${target} COMMAND ${target})
    set_tests_properties(${target} PROPERTIES
        TIMEOUT 60
        ENVIRONMENT "LLVM_PROFILE_FILE=${CMAKE_BINARY_DIR}/profiles/${target}.profraw")
endforeach()
