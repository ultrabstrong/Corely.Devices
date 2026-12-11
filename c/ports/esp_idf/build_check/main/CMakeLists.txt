idf_component_register(
    SRCS main.c
    REQUIRES corely_devices corely_hardware
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)
