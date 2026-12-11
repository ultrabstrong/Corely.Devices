idf_component_register(
    SRCS main.c network.c port_tests.c
    REQUIRES corely_devices esp_partition app_update esp_eth esp_event esp_netif unity
    EMBED_TXTFILES "$ENV{QEMU_CERTS}/pinned.pem"
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)
