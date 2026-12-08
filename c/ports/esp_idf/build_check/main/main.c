#include <stdio.h>

#include "corely/status.h"

void app_main(void)
{
    printf("corely %s\n", corely_status_name(CORELY_OK));
}
