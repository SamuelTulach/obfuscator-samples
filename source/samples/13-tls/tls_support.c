#include <Windows.h>

/*
 * TLS directory. The CRT usually supplies it.
 * The linker sorts sections by name: .tls$ZZZ follows all TLS data, and .CRT$XLA/.CRT$XLZ enclose the callbacks.
 */

ULONG _tls_index = 0;

#pragma data_seg(".tls")
char _tls_start = 0;
#pragma data_seg(".tls$ZZZ")
char _tls_end = 0;
#pragma data_seg()

#pragma section(".CRT$XLA", long, read)
#pragma section(".CRT$XLZ", long, read)
__declspec(allocate(".CRT$XLA")) const PIMAGE_TLS_CALLBACK __xl_a = NULL;
__declspec(allocate(".CRT$XLZ")) const PIMAGE_TLS_CALLBACK __xl_z = NULL;

#pragma comment(linker, "/merge:.CRT=.rdata")
#pragma comment(linker, "/include:_tls_used")

/* Nothing refers to __xl_z, so /OPT:REF removes the NULL at the end of the callback list. */
#pragma comment(linker, "/include:__xl_z")

const IMAGE_TLS_DIRECTORY64 _tls_used =
{
    .StartAddressOfRawData = (ULONGLONG)&_tls_start,
    .EndAddressOfRawData = (ULONGLONG)&_tls_end,
    .AddressOfIndex = (ULONGLONG)&_tls_index,
    .AddressOfCallBacks = (ULONGLONG)(&__xl_a + 1),
    .SizeOfZeroFill = 0,
};
