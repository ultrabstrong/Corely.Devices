include(${CMAKE_CURRENT_LIST_DIR}/../../../../sources.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/../../../../../devicelink/c/sources.cmake)

set(CORELY_ESP_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
set(CORELY_ESP_FILES
    device.c
    flash.c
    https.c
    os.c
    ota.c
    power.c
    rand.c
    records.c
    return_address.c
    security.c
    seed.c
    sha256.c
    sntp.c
    store.c
    watchdog.c
)
list(TRANSFORM CORELY_ESP_FILES PREPEND "${CORELY_ESP_DIR}/" OUTPUT_VARIABLE CORELY_ESP_SOURCES)

idf_component_register(
    SRCS
        ${CORELY_CORE_SOURCES}
        ${DL_SOURCES}
        ${CORELY_THIRD_PARTY_SOURCES}
        ${CORELY_ESP_SOURCES}
    INCLUDE_DIRS
        ${CORELY_CORE_INCLUDE_DIRS}
        ${DL_INCLUDE_DIRS}
        "${CORELY_ESP_DIR}/include"
    PRIV_REQUIRES
        app_update
        bootloader_support
        efuse
        esp_driver_usb_serial_jtag
        esp_hw_support
        esp_netif
        esp_partition
        esp_pm
        esp_security
        esp_system
        esp_timer
        espcoredump
        freertos
        lwip
        mbedtls
        nvs_flash
)

if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    target_include_directories(${COMPONENT_LIB} SYSTEM PUBLIC ${CORELY_THIRD_PARTY_INCLUDE_DIRS})
    target_compile_definitions(${COMPONENT_LIB} PUBLIC ${CORELY_DEFINITIONS})
    target_compile_options(${COMPONENT_LIB} PRIVATE -std=c11)
    corely_apply_warnings()
    dl_apply_warnings()
    set_source_files_properties(${CORELY_ESP_SOURCES} PROPERTIES
        COMPILE_OPTIONS "-std=gnu11;${CORELY_WARNINGS}")
endif()
