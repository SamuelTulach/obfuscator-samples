#include <Windows.h>
#include "shared_lib.h"

NOINLINE uint32_t op_add(uint32_t a, uint32_t b) { return a + b; }
NOINLINE uint32_t op_sub(uint32_t a, uint32_t b) { return a - b; }
NOINLINE uint32_t op_mul(uint32_t a, uint32_t b) { return a * b; }
NOINLINE uint32_t op_xor(uint32_t a, uint32_t b) { return a ^ b; }
NOINLINE uint32_t op_and(uint32_t a, uint32_t b) { return a & b; }
NOINLINE uint32_t op_or(uint32_t a, uint32_t b)  { return a | b; }
NOINLINE uint32_t op_not(uint32_t a)             { return ~a; }
NOINLINE uint32_t op_neg(uint32_t a)             { return 0u - a; }
NOINLINE uint32_t op_shl(uint32_t a, uint32_t b) { return a << (b & 31); }
NOINLINE uint32_t op_shr(uint32_t a, uint32_t b) { return a >> (b & 31); }

NOINLINE uint32_t op_mixed(uint32_t a, uint32_t b)
{
    uint32_t t1 = (a + b) ^ (a * 3u);
    uint32_t t2 = (b << 5) | (a >> 3);
    return t1 + t2 - (a & b);
}

NOINLINE uint32_t op_xorshift(uint32_t a, uint32_t b)
{
    uint32_t x = a;
    for (int i = 0; i < 8; i++)
    {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        x += b;
    }
    return x;
}

static void print_result(const char* label, uint32_t value)
{
    print(label);
    print(" = ");
    print_uint(value);
    print(" (");
    print_hex(value, 8);
    print(")\n");
}

void entry(void)
{
    const char* argv[3];
    int argc = get_args(argv, 3);

    uint32_t a = 0, b = 0;
    if (argc != 3 || !parse_u32(argv[1], &a) || !parse_u32(argv[2], &b))
    {
        print("usage: 01-arithmetic <a> <b>\n");
        print("  a, b: 32-bit unsigned numbers, decimal or 0x-prefixed hex\n");
        ExitProcess(1);
    }

    print_result("a       ", a);
    print_result("b       ", b);
    print_result("a + b   ", op_add(a, b));
    print_result("a - b   ", op_sub(a, b));
    print_result("a * b   ", op_mul(a, b));
    print_result("a ^ b   ", op_xor(a, b));
    print_result("a & b   ", op_and(a, b));
    print_result("a | b   ", op_or(a, b));
    print_result("~a      ", op_not(a));
    print_result("-a      ", op_neg(a));
    print_result("a << b  ", op_shl(a, b));
    print_result("a >> b  ", op_shr(a, b));
    print_result("mixed   ", op_mixed(a, b));
    print_result("xorshift", op_xorshift(a, b));

    ExitProcess(0);
}
