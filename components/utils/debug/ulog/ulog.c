#include <stddef.h>
#include <ctype.h>
#include <utils/debug/ulog/ulog.h>

void log_hex(const char *name, size_t width, const void *buf, size_t size)
{
    const unsigned char *byte = (const unsigned char *)buf;
    size_t i, j;

    LOG_RAW("[Hex Dump %s]:\r\n", name);
    for (i = 0; i < size; i += 16)
    {
        // Print the memory address
        LOG_RAW("%08X  ", i);

        // Print the hex values
        for (j = 0; j < 16; j++)
        {
            if (i + j < size)
            {
                LOG_RAW("%02x ", byte[i + j]);
            }
            else
            {
                LOG_RAW("   ");
            }
        }

        // Print the ASCII representation
        LOG_RAW(" ");
        for (j = 0; j < 16; j++)
        {
            if (i + j < size)
            {
                unsigned char c = byte[i + j];
                LOG_RAW("%c", isprint(c) ? c : '.');
            }
        }

        LOG_RAW("\r\n");
    }
}
