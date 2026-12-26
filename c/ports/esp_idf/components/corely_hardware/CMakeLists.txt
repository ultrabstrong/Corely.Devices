include(${CMAKE_CURRENT_LIST_DIR}/../../../../sources.cmake)

set(CORELY_HARDWARE_SOURCES ble.c gpio.c i2c.c wifi.c)

idf_component_register(
    SRCS ${CORELY_HARDWARE_SOURCES}
    INCLUDE_DIRS include
    PRIV_INCLUDE_DIRS ../..
    REQUIRES corely_devices
    PRIV_REQUIRES
        bt
        esp_adc
        esp_driver_gpio
        esp_driver_i2c
        esp_driver_ledc
        esp_event
        esp_hw_support
        esp_netif
        esp_pm
        esp_timer
        esp_wifi
        freertos
)

if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    target_include_directories(${COMPONENT_LIB} SYSTEM PRIVATE
        $<TARGET_PROPERTY:idf::bt,INTERFACE_INCLUDE_DIRECTORIES>)
    set_source_files_properties(${CORELY_HARDWARE_SOURCES} PROPERTIES
        COMPILE_OPTIONS "-std=gnu11;${CORELY_WARNINGS}")
    target_link_libraries(__idf_corely_devices INTERFACE ${COMPONENT_LIB})
endif()
