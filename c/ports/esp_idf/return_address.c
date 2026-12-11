#include "return_address.h"

#include <stdbool.h>
#include <stdint.h>

#define CALL_BYTES 4U
#define OPCODE_MASK 0x7FU
#define OPCODE_JAL 0x6FU
#define OPCODE_JALR 0x67U
#define SHORT_JAL_MASK 0xE003U
#define SHORT_JAL 0x2001U
#define SHORT_JALR_MASK 0xF07FU
#define SHORT_JALR 0x9002U
#define SHORT_BREAK 0x9002U

extern const char _text_start;
extern const char _text_end;

static bool is_code(uint32_t address)
{
    return (address >= ((uint32_t)(uintptr_t)&_text_start + CALL_BYTES)) &&
           (address < (uint32_t)(uintptr_t)&_text_end);
}

static uint16_t half_word(uint32_t address)
{
    uint32_t word = *(const volatile uint32_t *)(uintptr_t)(address & ~3U);

    return (uint16_t)(((address & 2U) != 0U) ? (word >> 16U) : word);
}

bool esp_is_return_address(uint32_t address)
{
    if (((address & 1U) != 0U) || !is_code(address))
    {
        return false;
    }
    uint16_t before = half_word(address - 2U);
    uint16_t opcode = half_word(address - CALL_BYTES) & OPCODE_MASK;
    bool is_short = ((before & SHORT_JAL_MASK) == SHORT_JAL) ||
                    (((before & SHORT_JALR_MASK) == SHORT_JALR) && (before != SHORT_BREAK));
    return is_short || (opcode == OPCODE_JAL) || (opcode == OPCODE_JALR);
}
