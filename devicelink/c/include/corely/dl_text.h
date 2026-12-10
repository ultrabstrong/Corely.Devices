#ifndef CORELY_DL_TEXT_H
#define CORELY_DL_TEXT_H

#include <stddef.h>

typedef struct
{
    const char *data;
    size_t length;
} dl_text_t;

char dl_text_lower(char symbol);

#endif
