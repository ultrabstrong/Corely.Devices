#ifndef CORELY_DL_TEXT_H
#define CORELY_DL_TEXT_H

#include <stdbool.h>
#include <stddef.h>

#define DL_TEXT_MOST 256U

typedef struct
{
    const char *data;
    size_t length;
} dl_text_t;

char dl_text_lower(char symbol);

dl_text_t dl_text_of(const char *value);

bool dl_text_is(dl_text_t text, const char *value);

#endif
