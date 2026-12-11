idf_component_register(
    SRCS main.c port_tests.c
    REQUIRES corely_devices esp_partition app_update unity
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)
