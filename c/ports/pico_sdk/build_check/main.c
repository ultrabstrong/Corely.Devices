#include <stdio.h>

#include "corely/status.h"
#include "pico/stdlib.h"

int main(void)
{
    stdio_init_all();
    printf("corely %s\n", corely_status_name(CORELY_OK));
    return 0;
}
