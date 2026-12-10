cmake_minimum_required(VERSION 3.24)

set(PICO_BOARD pico2_w)

include($ENV{PICO_SDK_PATH}/pico_sdk_init.cmake)

project(corely_devices_build_check C CXX ASM)

pico_sdk_init()
include($ENV{FREERTOS_KERNEL_PATH}/portable/ThirdParty/GCC/RP2350_ARM_NTZ/FreeRTOS_Kernel_import.cmake)

add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/.. corely_devices)

add_executable(build_check main.c)
target_link_libraries(build_check PRIVATE corely_devices pico_stdlib)
pico_enable_stdio_usb(build_check 1)
pico_enable_stdio_uart(build_check 0)
pico_add_extra_outputs(build_check)
