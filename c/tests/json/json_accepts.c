#include <stdint.h>
#include <stdio.h>

#include "corely/json.h"

#define MAX_INPUT 4096U

static char input[MAX_INPUT];

static int read_length(size_t *length)
{
    unsigned char header[2];

    if (fread(header, 1U, sizeof(header), stdin) != sizeof(header))
    {
        return 0;
    }
    *length = ((size_t)header[0] << 8U) | (size_t)header[1];
    return 1;
}

int main(void)
{
    size_t length = 0U;

    while (read_length(&length) != 0)
    {
        if ((length > MAX_INPUT) || (fread(input, 1U, length, stdin) != length))
        {
            return 2;
        }
        corely_status_t status = corely_json_validate(input, length);
        (void)fputc((status == CORELY_OK) ? '1' : '0', stdout);
    }
    return 0;
}
