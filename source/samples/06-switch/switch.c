#include <Windows.h>
#include "shared_lib.h"

#define OP_COUNT 10u

NOINLINE void print_day_name(uint32_t day)
{
    switch (day)
    {
    case 0: print("Monday"); break;
    case 1: print("Tuesday"); break;
    case 2: print("Wednesday"); break;
    case 3: print("Thursday"); break;
    case 4: print("Friday"); break;
    case 5: print("Saturday"); break;
    case 6: print("Sunday"); break;
    default: print("invalid"); break;
    }
}

NOINLINE uint32_t month_days(uint32_t month, int leap)
{
    switch (month)
    {
    case 1:
    case 3:
    case 5:
    case 7:
    case 8:
    case 10:
    case 12:
        return 31;
    case 4:
    case 6:
    case 9:
    case 11:
        return 30;
    case 2:
        return leap ? 29 : 28;
    default:
        return 0;
    }
}

NOINLINE uint32_t apply_op(uint32_t op, uint32_t a, uint32_t b)
{
    switch (op)
    {
    case 0: return (a << (b & 31)) | (a >> ((32 - b) & 31));
    case 1: return (a >> (b & 31)) | (a << ((32 - b) & 31));
    case 2: return (a >> 24) | ((a >> 8) & 0xFF00u) | ((a << 8) & 0xFF0000u) | (a << 24);
    case 3: return a < b ? a : b;
    case 4: return a > b ? a : b;
    case 5: return a > b ? a - b : b - a;
    case 6: return (a & b) + ((a ^ b) >> 1);
    case 7: return (uint32_t)(((uint64_t)a * b) >> 32);
    case 8: return a / b;
    case 9: return a % b;
    default: return 0;
    }
}

NOINLINE const char* op_name(uint32_t op)
{
    switch (op)
    {
    case 0: return "rotl   ";
    case 1: return "rotr   ";
    case 2: return "bswap  ";
    case 3: return "min    ";
    case 4: return "max    ";
    case 5: return "absdiff";
    case 6: return "avg    ";
    case 7: return "mulhi  ";
    case 8: return "div    ";
    case 9: return "mod    ";
    default: return "???    ";
    }
}

void entry(void)
{
    const char* argv[2];
    int argc = get_args(argv, 2);

    uint32_t x = 0;
    if (argc != 2 || !parse_u32(argv[1], &x))
    {
        print("usage: 06-switch <x>\n");
        print("  x: 32-bit unsigned number, decimal or 0x-prefixed hex\n");
        ExitProcess(1);
    }

    uint32_t day = x % 7;
    uint32_t month = x % 12 + 1;
    int leap = x % 4 == 0;
    uint32_t b = x % 13 + 1;

    print("day:   ");
    print_uint(day);
    print(" -> ");
    print_day_name(day);
    print("\n");

    print("month: ");
    print_uint(month);
    print(leap ? " (leap year) -> " : " -> ");
    print_uint(month_days(month, leap));
    print(" days\n");

    print("b:     ");
    print_uint(b);
    print("\n");

    for (uint32_t op = 0; op < OP_COUNT; op++)
    {
        print(op_name(op));
        print("(x, b) = ");
        print_uint(apply_op(op, x, b));
        print("\n");
    }

    ExitProcess(0);
}
