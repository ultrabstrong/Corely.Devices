set(CORELY_CORE_COMPONENTS
    ao
    base64
    bootguard
    button
    bytes
    crc
    fmt
    http
    json
    light
    log
    logring
    record
    ring
    sensors
    sign
    status
    time
    update
)

set(CORELY_CORE_FILES
    ao/ao.c
    base64/base64.c
    bootguard/bootguard.c
    button/button.c
    bytes/bytes.c
    crc/crc.c
    fmt/fmt.c
    http/reader.c
    http/request.c
    json/reader.c
    json/validate.c
    json/writer.c
    light/light.c
    log/log.c
    logring/logring.c
    record/record.c
    ring/ring.c
    sensors/bosch.c
    sensors/gas_index.c
    sensors/sampler.c
    sensors/sensirion.c
    sensors/sensirion_hal.c
    sensors/tsl2591.c
    sensors/veml7700.c
    sign/sign.c
    status/status.c
    time/time.c
    update/update.c
)

set(CORELY_CORE_SOURCES "")
foreach(file IN LISTS CORELY_CORE_FILES)
    list(APPEND CORELY_CORE_SOURCES "${CMAKE_CURRENT_LIST_DIR}/src/${file}")
endforeach()

set(CORELY_THIRD_PARTY_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/third_party/jsmn/jsmn.c"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/monocypher/monocypher.c"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/monocypher/monocypher-ed25519.c"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/bme280/bme280.c"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/bmp5/bmp5.c"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/sensirion_gas_index/sensirion_gas_index_algorithm.c"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/sensirion_i2c/sensirion_common.c"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/sensirion_i2c/sensirion_i2c.c"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/sgp40/sgp40_i2c.c"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/sgp41/sgp41_i2c.c"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/sht4x/sht4x_i2c.c"
)

if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    set_source_files_properties(
        "${CMAKE_CURRENT_LIST_DIR}/third_party/sensirion_gas_index/sensirion_gas_index_algorithm.c"
        PROPERTIES COMPILE_FLAGS "-fwrapv -fno-sanitize=signed-integer-overflow")
endif()

set(CORELY_HOST_PORT_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/ports/host/ble.c"
    "${CMAKE_CURRENT_LIST_DIR}/ports/host/device.c"
    "${CMAKE_CURRENT_LIST_DIR}/ports/host/flash.c"
    "${CMAKE_CURRENT_LIST_DIR}/ports/host/gpio.c"
    "${CMAKE_CURRENT_LIST_DIR}/ports/host/https.c"
    "${CMAKE_CURRENT_LIST_DIR}/ports/host/i2c.c"
    "${CMAKE_CURRENT_LIST_DIR}/ports/host/os.c"
    "${CMAKE_CURRENT_LIST_DIR}/ports/host/ota.c"
    "${CMAKE_CURRENT_LIST_DIR}/ports/host/power.c"
    "${CMAKE_CURRENT_LIST_DIR}/ports/host/rand.c"
    "${CMAKE_CURRENT_LIST_DIR}/ports/host/sha256.c"
    "${CMAKE_CURRENT_LIST_DIR}/ports/host/sntp.c"
    "${CMAKE_CURRENT_LIST_DIR}/ports/host/store.c"
    "${CMAKE_CURRENT_LIST_DIR}/ports/host/watchdog.c"
    "${CMAKE_CURRENT_LIST_DIR}/ports/host/wifi.c"
)

set(CORELY_CORE_INCLUDE_DIRS
    "${CMAKE_CURRENT_LIST_DIR}/include"
    "${CMAKE_CURRENT_LIST_DIR}/port/include"
)

set(CORELY_THIRD_PARTY_INCLUDE_DIRS
    "${CMAKE_CURRENT_LIST_DIR}/third_party/bme280"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/bmp5"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/jsmn"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/monocypher"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/sensirion_gas_index"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/sensirion_i2c"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/sgp40"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/sgp41"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/sht4x"
)

set(CORELY_DEFINITIONS
    BME280_32BIT_ENABLE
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
