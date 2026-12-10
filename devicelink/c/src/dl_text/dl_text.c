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
