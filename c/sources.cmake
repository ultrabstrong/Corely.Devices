set(CORELY_CORE_COMPONENTS
    ao
    button
    bytes
    fmt
    json
    light
    log
    sensors
    sign
    status
    time
)

set(CORELY_CORE_FILES
    ao/ao.c
    button/button.c
    bytes/bytes.c
    fmt/fmt.c
    json/reader.c
    json/validate.c
    json/writer.c
    light/light.c
    log/log.c
    sensors/gas_index.c
    sign/sign.c
    status/status.c
    time/time.c
)

set(CORELY_CORE_SOURCES "")
foreach(file IN LISTS CORELY_CORE_FILES)
    list(APPEND CORELY_CORE_SOURCES "${CMAKE_CURRENT_LIST_DIR}/src/${file}")
endforeach()

set(CORELY_THIRD_PARTY_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/third_party/jsmn/jsmn.c"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/monocypher/monocypher.c"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/monocypher/monocypher-ed25519.c"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/sensirion_gas_index/sensirion_gas_index_algorithm.c"
)

set(CORELY_HOST_PORT_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/ports/host/i2c.c"
    "${CMAKE_CURRENT_LIST_DIR}/ports/host/os.c"
    "${CMAKE_CURRENT_LIST_DIR}/ports/host/sha256.c"
)

set(CORELY_CORE_INCLUDE_DIRS
    "${CMAKE_CURRENT_LIST_DIR}/include"
    "${CMAKE_CURRENT_LIST_DIR}/port/include"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/jsmn"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/monocypher"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/sensirion_gas_index"
)

set(CORELY_WARNINGS
    -Wall
    -Wextra
    -Werror
    -Wconversion
    -Wsign-conversion
    -Wshadow
    -Wstrict-prototypes
    -Wcast-align
    -Wformat=2
    -Wnull-dereference
    -Wdouble-promotion
    -Wswitch-enum
)

function(corely_apply_warnings)
    set_source_files_properties(${CORELY_CORE_SOURCES} ${CORELY_HOST_PORT_SOURCES} PROPERTIES COMPILE_OPTIONS "${CORELY_WARNINGS}")
    set_source_files_properties(${CORELY_THIRD_PARTY_SOURCES} PROPERTIES COMPILE_OPTIONS "-w")
endfunction()
