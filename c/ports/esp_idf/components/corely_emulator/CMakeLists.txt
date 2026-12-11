include(${CMAKE_CURRENT_LIST_DIR}/../../../../sources.cmake)

set(CORELY_EMULATOR_SOURCES ble.c gpio.c i2c.c wifi.c)

idf_component_register(
    SRCS ${CORELY_EMULATOR_SOURCES}
    INCLUDE_DIRS include
    REQUIRES corely_devices
    PRIV_REQUIRES esp_eth esp_event esp_netif esp_timer freertos
)

if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    set_source_files_properties(${CORELY_EMULATOR_SOURCES} PROPERTIES
        COMPILE_OPTIONS "-std=gnu11;${CORELY_WARNINGS}")
    target_link_libraries(__idf_corely_devices INTERFACE ${COMPONENT_LIB})
endif()
