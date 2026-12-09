#include <Windows.h>
#include "shared_lib.h"

#define MAX_N 20u

NOINLINE uint64_t factorial(uint32_t n)
{
    if (n <= 1)
        return 1;
    return n * factorial(n - 1);
}

NOINLINE uint64_t fibonacci(uint32_t n)
{
    if (n < 2)
        return n;
    return fibonacci(n - 1) + fibonacci(n - 2);
}

NOINLINE uint32_t ackermann(uint32_t m, uint32_t n)
{
    if (m == 0)
        return n + 1;
    if (n == 0)
        return ackermann(m - 1, 1);
    return ackermann(m - 1, ackermann(m, n - 1));
}

NOINLINE int is_odd(uint32_t n);

NOINLINE int is_even(uint32_t n)
{
    if (n == 0)
        return 1;
    return is_odd(n - 1) != 0;
}

NOINLINE int is_odd(uint32_t n)
{
    if (n == 0)
        return 0;
    return is_even(n - 1) != 0;
}

NOINLINE uint64_t power(uint64_t base, uint32_t exponent)
{
    if (exponent == 0)
        return 1;
    uint64_t half = power(base, exponent / 2);
    uint64_t result = half * half;
    if (exponent & 1)
        result *= base;
    return result;
}

NOINLINE uint32_t hanoi(uint32_t disks, uint32_t from, uint32_t to, uint32_t via)
{
    if (disks == 0)
        return 0;
    uint32_t moves = hanoi(disks - 1, from, via, to);
    moves++;
    moves += hanoi(disks - 1, via, to, from);
    return moves;
}

static void print_call(const char* name, uint32_t arg1, int has_arg2, uint32_t arg2, uint64_t result)
{
    print(name);
    print("(");
    print_uint(arg1);
    if (has_arg2)
    {
        print(", ");
        print_uint(arg2);
    }
    print(") = ");
    print_uint(result);
    print("\n");
}

void entry(void)
{
    const char* argv[2];
    int argc = get_args(argv, 2);

    uint32_t n = 0;
    if (argc != 2 || !parse_u32(argv[1], &n) || n > MAX_N)
    {
        print("usage: 07-recursion <n>\n");
        print("  n: number from 0 to 20, decimal or 0x-prefixed hex\n");
        ExitProcess(1);
    }

    print_call("factorial", n, 0, 0, factorial(n));
    print_call("fibonacci", n, 0, 0, fibonacci(n));
    print_call("ackermann", 2, 1, n, ackermann(2, n));
    print_call("ackermann", 3, 1, n % 8, ackermann(3, n % 8));
    print_call("is_even", n, 0, 0, is_even(n));
    print_call("is_odd", n, 0, 0, is_odd(n));
    print_call("power", 3, 1, n, power(3, n));
    print_call("hanoi", n % 16, 0, 0, hanoi(n % 16, 1, 3, 2));

    ExitProcess(0);
}
