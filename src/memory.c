#include "port.h"
void *memcpy(void *destination, const void *source, size_t size)
{
    unsigned char *out = destination;
    const unsigned char *in = source;
    for (size_t i = 0; i < size; ++i)
        out[i] = in[i];
    return destination;
}

void *memset(void *destination, int value, size_t size)
{
    unsigned char *out = destination;
    for (size_t i = 0; i < size; ++i)
        out[i] = (unsigned char)value;
    return destination;
}

void *memmove(void *destination, const void *source, size_t size)
{
    unsigned char *out = destination;
    const unsigned char *in = source;
    if ((uintptr_t)out <= (uintptr_t)in) {
        for (size_t i = 0; i < size; ++i)
            out[i] = in[i];
    } else {
        while (size) {
            --size;
            out[size] = in[size];
        }
    }
    return destination;
}

int memcmp(const void *left, const void *right, size_t size)
{
    const unsigned char *a = left;
    const unsigned char *b = right;
    for (size_t i = 0; i < size; ++i) {
        if (a[i] != b[i])
            return a[i] - b[i];
    }
    return 0;
}

size_t strlen(const char *text)
{
    size_t length = 0;
    while (text[length])
        ++length;
    return length;
}
