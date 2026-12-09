#include <Windows.h>
#include "shared_lib.h"

/* Necessary for floating-point code. The CRT usually supplies it. */
int _fltused = 0;

size_t str_len(const char* text)
{
    size_t length = 0;
    while (text[length] != '\0')
        length++;
    return length;
}

size_t wcs_len(const wchar_t* text)
{
    size_t length = 0;
    while (text[length] != L'\0')
        length++;
    return length;
}

int str_eq(const char* a, const char* b)
{
    while (*a != '\0' && *a == *b)
    {
        a++;
        b++;
    }
    return *a == *b;
}

int mem_eq(const void* a, const void* b, size_t length)
{
    const uint8_t* x = (const uint8_t*)a;
    const uint8_t* y = (const uint8_t*)b;
    for (size_t i = 0; i < length; i++)
    {
        if (x[i] != y[i])
            return 0;
    }
    return 1;
}

int str_cmp(const char* a, const char* b)
{
    while (*a != '\0' && *a == *b)
    {
        a++;
        b++;
    }
    return (int)(uint8_t)*a - (int)(uint8_t)*b;
}

static void write_out(const char* data, DWORD length)
{
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD written = 0;
    WriteFile(out, data, length, &written, NULL);
}

void print(const char* text)
{
    write_out(text, (DWORD)str_len(text));
}

void print_w(const wchar_t* text)
{
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD remaining = (DWORD)wcs_len(text);
    DWORD mode = 0;
    DWORD written = 0;

    if (GetConsoleMode(out, &mode))
    {
        WriteConsoleW(out, text, remaining, &written, NULL);
        return;
    }

    /* One UTF-16 unit becomes a maximum of 3 UTF-8 bytes. */
    char buffer[384];
    while (remaining > 0)
    {
        DWORD chunk = remaining < 128 ? remaining : 128;

        /* Do not divide a surrogate pair between two chunks. */
        if (chunk < remaining && text[chunk - 1] >= 0xD800 && text[chunk - 1] <= 0xDBFF)
            chunk--;

        int bytes = WideCharToMultiByte(CP_UTF8, 0, text, (int)chunk, buffer, sizeof(buffer), NULL, NULL);
        if (bytes > 0)
            WriteFile(out, buffer, (DWORD)bytes, &written, NULL);

        text += chunk;
        remaining -= chunk;
    }
}

void print_uint(uint64_t value)
{
    char buffer[20]; /* The largest uint64 value has 20 digits. */
    int pos = sizeof(buffer);

    do
    {
        buffer[--pos] = (char)('0' + value % 10);
        value /= 10;
    } while (value != 0);

    write_out(buffer + pos, sizeof(buffer) - pos);
}

void print_hex(uint64_t value, int digits)
{
    static const char hex_digits[] = "0123456789ABCDEF";
    char buffer[18];

    if (digits < 1)
        digits = 1;
    if (digits > 16)
        digits = 16;

    buffer[0] = '0';
    buffer[1] = 'x';
    for (int i = digits - 1; i >= 0; i--)
    {
        buffer[2 + i] = hex_digits[value & 0xF];
        value >>= 4;
    }

    write_out(buffer, 2 + digits);
}

void print_bytes(const uint8_t* data, size_t length)
{
    static const char hex_digits[] = "0123456789abcdef";
    char buffer[64];
    DWORD used = 0;

    for (size_t i = 0; i < length; i++)
    {
        buffer[used++] = hex_digits[data[i] >> 4];
        buffer[used++] = hex_digits[data[i] & 0xF];
        if (used == sizeof(buffer))
        {
            write_out(buffer, used);
            used = 0;
        }
    }
    write_out(buffer, used);
}

void print_int(int64_t value)
{
    if (value < 0)
    {
        print("-");
        print_uint(0 - (uint64_t)value);
        return;
    }
    print_uint((uint64_t)value);
}

void print_double(double value, int decimals)
{
    if (value != value)
    {
        print("nan");
        return;
    }

    if (value < 0)
    {
        print("-");
        value = -value;
    }

    if (decimals < 0)
        decimals = 0;
    if (decimals > 6)
        decimals = 6;

    if (value >= 1e12)
    {
        print("overflow");
        return;
    }

    int64_t scale = 1;
    for (int i = 0; i < decimals; i++)
        scale *= 10;

    int64_t total = (int64_t)(value * (double)scale + 0.5);
    print_uint((uint64_t)(total / scale));

    if (decimals <= 0)
        return;

    char buffer[20];
    int64_t fraction = total % scale;
    for (int i = decimals - 1; i >= 0; i--)
    {
        buffer[i] = (char)('0' + fraction % 10);
        fraction /= 10;
    }
    print(".");
    write_out(buffer, (DWORD)decimals);
}

int get_args(const char** argv, int max_args)
{
    static char storage[4096];

    const char* src = GetCommandLineA();
    size_t pos = 0;
    int count = 0;

    while (count < max_args)
    {
        while (*src == ' ' || *src == '\t')
            src++;
        if (*src == '\0')
            break;

        /* Keep space for one character and the terminator. */
        if (pos + 2 > sizeof(storage))
            break;

        argv[count++] = &storage[pos];

        int quoted = 0;
        while (*src != '\0')
        {
            if (*src == '"')
            {
                quoted = !quoted;
                src++;
                continue;
            }
            if (!quoted && (*src == ' ' || *src == '\t'))
                break;
            if (pos + 1 < sizeof(storage))
                storage[pos++] = *src;
            src++;
        }
        storage[pos++] = '\0';
    }

    return count;
}

static int hex_value(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

int parse_u32(const char* text, uint32_t* out)
{
    uint64_t value = 0;
    uint64_t base = 10;

    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
    {
        base = 16;
        text += 2;
    }

    if (*text == '\0')
        return 0;

    for (; *text != '\0'; text++)
    {
        int digit = hex_value(*text);
        if (digit < 0 || (uint64_t)digit >= base)
            return 0;

        value = value * base + (uint64_t)digit;
        if (value > 0xFFFFFFFFull)
            return 0;
    }

    *out = (uint32_t)value;
    return 1;
}

NOINLINE void xor_buffer(char* data, size_t length, uint8_t key)
{
    for (size_t i = 0; i < length; i++)
        data[i] ^= (char)key;
}
