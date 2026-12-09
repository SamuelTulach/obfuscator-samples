#include <Windows.h>
#include "shared_lib.h"

NOINLINE int is_magic(uint32_t x)
{
    return x == 0xDEADBEEFu;
}

NOINLINE int is_in_range(uint32_t x)
{
    return x >= 0x1000u && x <= 0x7FFFu;
}

NOINLINE int check_key(uint32_t x)
{
    return (x ^ 0x5A5A5A5Au) == 0x1234ABCDu;
}

NOINLINE uint32_t classify(uint32_t x)
{
    switch (x)
    {
    case 42u:          return 1;
    case 0x1337u:      return 2;
    case 0x8BADF00Du:  return 3;
    case 0xCAFEBABEu:  return 4;
    default:           return 0;
    }
}

NOINLINE uint32_t scramble(uint32_t x)
{
    x ^= 0xA5A5A5A5u;
    x *= 0x9E3779B9u;
    x += 0x7F4A7C15u;
    x = (x << 13) | (x >> 19);
    return x ^ 0xC0FFEE00u;
}

NOINLINE uint64_t mix64(uint32_t x)
{
    uint64_t h = x;
    h ^= 0x9E3779B97F4A7C15ull;
    h ^= h >> 33;
    h *= 0xFF51AFD7ED558CCDull;
    h ^= h >> 33;
    h *= 0xC4CEB9FE1A85EC53ull;
    h ^= h >> 33;
    return h;
}

NOINLINE uint32_t crc32(uint32_t x)
{
    uint32_t crc = 0xFFFFFFFFu;
    for (int i = 0; i < 4; i++)
    {
        crc ^= (x >> (i * 8)) & 0xFFu;
        for (int bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

static const uint32_t lookup_table[16] =
{
    0x243F6A88u, 0x85A308D3u, 0x13198A2Eu, 0x03707344u,
    0xA4093822u, 0x299F31D0u, 0x082EFA98u, 0xEC4E6C89u,
    0x452821E6u, 0x38D01377u, 0xBE5466CFu, 0x34E90C6Cu,
    0xC0AC29B7u, 0xC97C50DDu, 0x3F84D5B5u, 0xB5470917u,
};

NOINLINE uint32_t table_lookup(uint32_t x)
{
    return lookup_table[x & 15u];
}

static void print_flag(const char* label, int value)
{
    print(label);
    print(value ? " = yes\n" : " = no\n");
}

static void print_result(const char* label, uint64_t value, int hex_digits)
{
    print(label);
    print(" = ");
    print_uint(value);
    print(" (");
    print_hex(value, hex_digits);
    print(")\n");
}

void entry(void)
{
    const char* argv[2];
    int argc = get_args(argv, 2);

    uint32_t x = 0;
    if (argc != 2 || !parse_u32(argv[1], &x))
    {
        print("usage: 02-constants <x>\n");
        print("  x: 32-bit unsigned number, decimal or 0x-prefixed hex\n");
        ExitProcess(1);
    }

    print_result("x            ", x, 8);
    print_flag("is_magic     ", is_magic(x));
    print_flag("is_in_range  ", is_in_range(x));
    print_flag("check_key    ", check_key(x));
    print_result("classify     ", classify(x), 8);
    print_result("scramble     ", scramble(x), 8);
    print_result("mix64        ", mix64(x), 16);
    print_result("crc32        ", crc32(x), 8);
    print_result("table_lookup ", table_lookup(x), 8);

    ExitProcess(0);
}
