cmake_minimum_required(VERSION 3.24)

project(corely_devices LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(CORELY_TESTS "Build the host tests" OFF)
option(CORELY_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(CORELY_COVERAGE "Build with clang source based coverage" OFF)
option(CORELY_FUZZ "Build the libFuzzer targets" OFF)

include(sources.cmake)

if(CORELY_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

if(CORELY_FUZZ)
    add_compile_options(-fsanitize=fuzzer-no-link,address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

if(CORELY_COVERAGE)
    add_compile_options(-fprofile-instr-generate -fcoverage-mapping)
    add_link_options(-fprofile-instr-generate)
endif()

add_library(corely_core STATIC ${CORELY_CORE_SOURCES} ${CORELY_THIRD_PARTY_SOURCES})
target_include_directories(corely_core PUBLIC ${CORELY_CORE_INCLUDE_DIRS})
target_include_directories(corely_core SYSTEM PUBLIC ${CORELY_THIRD_PARTY_INCLUDE_DIRS})
target_compile_definitions(corely_core PUBLIC ${CORELY_DEFINITIONS})
corely_apply_warnings()

find_library(MBEDCRYPTO_LIBRARY NAMES tfpsacrypto mbedcrypto REQUIRED)
find_path(MBEDTLS_INCLUDE_DIR mbedtls/sha256.h REQUIRED)

add_library(corely_port_host STATIC ${CORELY_HOST_PORT_SOURCES})
target_include_directories(corely_port_host PRIVATE ${MBEDTLS_INCLUDE_DIR})
target_include_directories(corely_port_host PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/ports/host/include")
target_link_libraries(corely_port_host PUBLIC corely_core ${MBEDCRYPTO_LIBRARY})
target_link_libraries(corely_core INTERFACE corely_port_host)

if(CORELY_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(CORELY_FUZZ)
    add_subdirectory(fuzz)
endif()

add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../devicelink/c" devicelink)
