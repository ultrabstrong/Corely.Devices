include(${CMAKE_CURRENT_LIST_DIR}/../../sources.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/../../../devicelink/c/sources.cmake)

add_library(corely_devices STATIC ${CORELY_CORE_SOURCES} ${DL_SOURCES} ${CORELY_THIRD_PARTY_SOURCES})
target_include_directories(corely_devices PUBLIC ${CORELY_CORE_INCLUDE_DIRS} ${DL_INCLUDE_DIRS})
target_include_directories(corely_devices SYSTEM PUBLIC ${CORELY_THIRD_PARTY_INCLUDE_DIRS})
target_compile_definitions(corely_devices PUBLIC ${CORELY_DEFINITIONS})
corely_apply_warnings()
dl_apply_warnings()
set_target_properties(corely_devices PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)

set(CORELY_PICO_SOURCES
    ble.c
    device.c
    files.c
    flash.c
    gpio.c
    https.c
    i2c.c
    os.c
    ota.c
    partition.c
    power.c
    radio.c
    rand.c
    sha256.c
    sntp.c
    store.c
    watchdog.c
    wifi.c
)
set(CORELY_LITTLEFS ${CMAKE_CURRENT_LIST_DIR}/../../third_party/littlefs)
set(CORELY_LITTLEFS_SOURCES ${CORELY_LITTLEFS}/lfs.c ${CORELY_LITTLEFS}/lfs_util.c)
add_library(corely_port_pico STATIC ${CORELY_PICO_SOURCES} ${CORELY_LITTLEFS_SOURCES})
set_source_files_properties(${CORELY_LITTLEFS_SOURCES} PROPERTIES COMPILE_OPTIONS "-w")
set_source_files_properties(${CORELY_PICO_SOURCES} PROPERTIES
    COMPILE_OPTIONS "${CORELY_WARNINGS}")
set_target_properties(corely_port_pico PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
target_include_directories(corely_port_pico PUBLIC include config ${CORELY_CORE_INCLUDE_DIRS})
target_compile_definitions(corely_port_pico PUBLIC
    PICO_FLASH_ASSUME_CORE1_SAFE=1
    PICO_PANIC_FUNCTION=corely_pico_panic
    PICO_RAND_ENTROPY_SRC_TRNG=1
    PICO_RUNTIME_SKIP_INIT_LOW_POWER_REBOOT_CHECK=1
)
target_include_directories(corely_port_pico SYSTEM PRIVATE
    $<TARGET_PROPERTY:FreeRTOS-Kernel,INTERFACE_INCLUDE_DIRECTORIES>
    $<TARGET_PROPERTY:pico_low_power,INTERFACE_INCLUDE_DIRECTORIES>
    $<TARGET_PROPERTY:pico_low_power_headers,INTERFACE_INCLUDE_DIRECTORIES>
)
target_include_directories(corely_port_pico SYSTEM PRIVATE ${CORELY_LITTLEFS})
target_compile_definitions(corely_port_pico PRIVATE
    LFS_NO_ASSERT
    LFS_NO_DEBUG
    LFS_NO_ERROR
    LFS_NO_MALLOC
    LFS_NO_WARN
    $<TARGET_PROPERTY:FreeRTOS-Kernel,INTERFACE_COMPILE_DEFINITIONS>
)
target_link_libraries(corely_port_pico
    PRIVATE
        hardware_adc_headers
        hardware_flash_headers
        hardware_gpio_headers
        hardware_i2c_headers
        hardware_irq_headers
        hardware_powman_headers
        hardware_pwm_headers
        hardware_watchdog_headers
        pico_cyw43_arch_lwip_sys_freertos_headers
        pico_aon_timer_headers
        pico_bootrom_headers
        pico_btstack_ble_headers
        pico_btstack_cyw43_headers
        pico_flash_headers
        pico_mbedtls_headers
        pico_rand_headers
        pico_stdlib_headers
    INTERFACE
        $<LINK_ONLY:corely_devices>
        FreeRTOS-Kernel-Heap3
        FreeRTOS-Kernel-Static
        hardware_adc
        hardware_flash
        hardware_i2c
        hardware_powman
        hardware_pwm
        hardware_watchdog
        pico_cyw43_arch_lwip_sys_freertos
        pico_aon_timer
        pico_bootrom
        pico_btstack_ble
        pico_btstack_cyw43
        pico_flash
        pico_low_power
        pico_mbedtls
        pico_mbedtls_headers
        pico_rand
        pico_stdlib
)
target_link_libraries(corely_devices INTERFACE corely_port_pico)
