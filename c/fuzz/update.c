#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/sign.h"
#include "corely/status.h"
#include "corely/update.h"

#define VERSION_BYTES 40U

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static const uint8_t key[CORELY_SIGN_PUBLIC_BYTES] = {
        0x03U, 0xa1U, 0x07U, 0xbfU, 0xf3U, 0xceU, 0x10U, 0xbeU, 0x1dU, 0x70U, 0xddU,
        0x18U, 0xe7U, 0x4bU, 0xc0U, 0x99U, 0x67U, 0xe4U, 0xd6U, 0x30U, 0x9bU, 0xa5U,
        0x0dU, 0x5fU, 0x1dU, 0xdcU, 0x86U, 0x64U, 0x12U, 0x55U, 0x31U, 0xb8U};
    static const corely_release_t nothing = {0};
    corely_release_t release;
    corely_version_t version;
    char text[VERSION_BYTES] = {0};
    size_t length = (size < (sizeof(text) - 1U)) ? size : (sizeof(text) - 1U);

    memcpy(text, data, length);
    (void)corely_version_parse(text, &version);
    if (corely_release_parse(&release, (const char *)data, size, key) == CORELY_OK)
    {
        (void)corely_release_newer(&release, text);
        if ((release.size == 0U) || (release.path[0] == '\0'))
        {
            __builtin_trap();
        }
    }
    else if (memcmp(&release, &nothing, sizeof(release)) != 0)
    {
        __builtin_trap();
    }
    else
    {
    }
    return 0;
}
