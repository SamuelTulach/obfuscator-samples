#include <Windows.h>
#include "shared_lib.h"

#define NAME_MIN 4u
#define NAME_MAX 32u
#define SERIAL_LENGTH 19u

static uint32_t rotl32(uint32_t value, int shift)
{
    return (value << shift) | (value >> (32 - shift));
}

NOINLINE int hex_digit(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    else if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    else if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    else
        return -1;
}

NOINLINE int parse_serial(const char* serial, uint16_t groups[4])
{
    if (str_len(serial) != SERIAL_LENGTH)
        return 0;

    for (uint32_t group = 0; group < 4; group++)
    {
        uint32_t value = 0;
        for (uint32_t i = 0; i < 4; i++)
        {
            int digit = hex_digit(serial[group * 5 + i]);
            if (digit < 0)
                return 0;
            value = (value << 4) | (uint32_t)digit;
        }
        groups[group] = (uint16_t)value;

        if (group < 3 && serial[group * 5 + 4] != '-')
            return 0;
    }
    return 1;
}

NOINLINE uint32_t name_hash(const char* name)
{
    uint32_t hash = 0x1337C0DEu;
    for (; *name != '\0'; name++)
    {
        uint32_t c = (uint8_t)*name;
        hash ^= c;
        hash *= 0x01000193u;
        hash = rotl32(hash, 5) + c * 0x9E37u;
    }
    return hash;
}

NOINLINE uint32_t mix(uint32_t value, uint32_t rounds)
{
    if (rounds == 0)
        return value;
    value = rotl32(value ^ 0xA5A5A5A5u, 7) * 0x2545F491u;
    return mix(value, rounds - 1) ^ rounds;
}

NOINLINE uint16_t checksum(uint16_t a, uint16_t b, uint16_t c, uint32_t mode)
{
    switch (mode)
    {
    case 0: return (uint16_t)(a + b + c);
    case 1: return (uint16_t)(a ^ b ^ c);
    case 2: return (uint16_t)(a * 3 + b * 5 + c * 7);
    case 3: return (uint16_t)((a | b) - c);
    default: return 0;
    }
}

NOINLINE void expected_serial(const char* name, uint16_t expected[4])
{
    uint32_t hash = name_hash(name);
    uint32_t rounds = (uint32_t)str_len(name) % 5 + 3;

    expected[0] = (uint16_t)(hash >> 16);
    expected[1] = (uint16_t)hash;
    expected[2] = (uint16_t)(mix(hash, rounds) >> 8);
    expected[3] = checksum(expected[0], expected[1], expected[2], hash & 3);
}

NOINLINE int check_license(const char* name, const char* serial)
{
    size_t length = str_len(name);
    if (length < NAME_MIN || length > NAME_MAX)
        return 0;

    uint16_t groups[4];
    if (!parse_serial(serial, groups))
        return 0;

    uint16_t expected[4];
    expected_serial(name, expected);

    int valid = 1;
    for (uint32_t i = 0; i < 4; i++)
        valid &= groups[i] == expected[i];
    return valid;
}

NOINLINE void print_success(void)
{
    char text[] =
    {
        XC('L'), XC('i'), XC('c'), XC('e'), XC('n'), XC('s'), XC('e'), XC(' '),
        XC('v'), XC('a'), XC('l'), XC('i'), XC('d'), XC('.'), XC(' '),
        XC('A'), XC('c'), XC('c'), XC('e'), XC('s'), XC('s'), XC(' '),
        XC('g'), XC('r'), XC('a'), XC('n'), XC('t'), XC('e'), XC('d'), XC('.'),
        XC('\n'), XC('\0'),
    };

    xor_buffer(text, sizeof(text), XOR_KEY);
    print(text);
    SecureZeroMemory(text, sizeof(text));
}

void entry(void)
{
    const char* argv[3];
    int argc = get_args(argv, 3);

    if (argc != 3)
    {
        print("usage: 08-crackme <name> <serial>\n");
        print("  name:   4 to 32 characters\n");
        print("  serial: XXXX-XXXX-XXXX-XXXX (hex digits)\n");
        ExitProcess(1);
    }

    if (check_license(argv[1], argv[2]))
    {
        print_success();
        ExitProcess(0);
    }
    else
    {
        print("Invalid license.\n");
        ExitProcess(2);
    }
}
