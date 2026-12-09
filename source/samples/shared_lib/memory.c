#include <stddef.h>
#include <intrin.h>

/*
 * The compiler can change copy loops and struct copies into calls to memcpy and memset.
 * The CRT usually supplies them. The rep movsb/stosb intrinsics cannot change back into calls.
 */
#pragma function(memcpy, memset)

void* memcpy(void* destination, const void* source, size_t size)
{
    __movsb((unsigned char*)destination, (const unsigned char*)source, size);
    return destination;
}

void* memset(void* destination, int value, size_t size)
{
    __stosb((unsigned char*)destination, (unsigned char)value, size);
    return destination;
}
