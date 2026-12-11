idf_component_register(
    SRCS emulator_tests.c main.c network.c port_tests.c
    REQUIRES corely_devices corely_emulator esp_partition app_update bootloader_support efuse unity
    EMBED_TXTFILES "$ENV{QEMU_CERTS}/pinned.pem"
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)
