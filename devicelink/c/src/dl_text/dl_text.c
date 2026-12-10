#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "corely/dl_text.h"

char dl_text_lower(char symbol)
{
    static const char letters[] = "abcdefghijklmnopqrstuvwxyz";

    if ((symbol >= 'A') && (symbol <= 'Z'))
    {
        return letters[symbol - 'A'];
    }
    return symbol;
}

dl_text_t dl_text_of(const char *value)
{
    dl_text_t text = {value, 0U};

    if (value != NULL)
    {
        const char *end = memchr(value, '\0', DL_TEXT_MOST);
        text.length = (end == NULL) ? DL_TEXT_MOST : (size_t)(end - value);
    }
    return text;
}

bool dl_text_is(dl_text_t text, const char *value)
{
    dl_text_t other = dl_text_of(value);

    return (text.data != NULL) && (other.data != NULL) && (text.length == other.length) &&
           (memcmp(text.data, other.data, text.length) == 0);
}
