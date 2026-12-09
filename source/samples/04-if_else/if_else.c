#include <Windows.h>
#include "shared_lib.h"

NOINLINE void print_magnitude(uint32_t x)
{
    print("magnitude: ");
    if (x == 0)
        print("zero\n");
    else if (x < 10)
        print("one digit\n");
    else if (x < 100)
        print("two digits\n");
    else if (x < 1000)
        print("three digits\n");
    else if (x < 1000000)
        print("thousands\n");
    else if (x < 1000000000)
        print("millions\n");
    else
        print("billions\n");
}

NOINLINE void print_sign(int32_t x)
{
    print("sign:      ");
    if (x < 0)
        print("negative\n");
    else if (x > 0)
        print("positive\n");
    else
        print("zero\n");
}

NOINLINE void print_grade(uint32_t x)
{
    uint32_t score = x % 101;

    print("grade:     ");
    print_uint(score);
    if (score >= 90)
        print(" -> A\n");
    else if (score >= 80)
        print(" -> B\n");
    else if (score >= 70)
        print(" -> C\n");
    else if (score >= 60)
        print(" -> D\n");
    else
        print(" -> F\n");
}

NOINLINE void print_char_class(uint32_t x)
{
    uint32_t c = x & 0x7F;

    print("char:      ");
    print_hex(c, 2);
    if (c < 0x20 || c == 0x7F)
        print(" -> control\n");
    else if (c == ' ')
        print(" -> space\n");
    else if (c >= '0' && c <= '9')
        print(" -> digit\n");
    else if (c >= 'A' && c <= 'Z')
        print(" -> uppercase\n");
    else if (c >= 'a' && c <= 'z')
        print(" -> lowercase\n");
    else
        print(" -> punctuation\n");
}

NOINLINE void print_parity(uint32_t x)
{
    print("parity:    ");
    if (x & 1)
    {
        if (x % 7 == 0)
            print("odd, multiple of 7\n");
        else if ((x & 3) == 1)
            print("odd, 4k+1\n");
        else
            print("odd, 4k+3\n");
    }
    else
    {
        if (x != 0 && (x & (x - 1)) == 0)
            print("even, power of two\n");
        else
            print("even\n");
    }
}

void entry(void)
{
    const char* argv[2];
    int argc = get_args(argv, 2);

    uint32_t x = 0;
    if (argc != 2 || !parse_u32(argv[1], &x))
    {
        print("usage: 04-if_else <x>\n");
        print("  x: 32-bit unsigned number, decimal or 0x-prefixed hex\n");
        ExitProcess(1);
    }

    print_magnitude(x);
    print_sign((int32_t)x);
    print_grade(x);
    print_char_class(x);
    print_parity(x);

    ExitProcess(0);
}
