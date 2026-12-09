#include <Windows.h>
#include "shared_lib.h"

#define MAX_N 100000u
#define FIZZBUZZ_PRINT_LIMIT 15u

NOINLINE void print_fizzbuzz(uint32_t limit)
{
    print("fizzbuzz:       ");
    for (uint32_t i = 1; i <= limit; i++)
    {
        if (i % 15 == 0)
            print("FizzBuzz");
        else if (i % 3 == 0)
            print("Fizz");
        else if (i % 5 == 0)
            print("Buzz");
        else
            print_uint(i);

        print(i < limit ? " " : "\n");
    }
}

NOINLINE uint64_t sum_primes(uint32_t n)
{
    uint64_t sum = 0;
    for (uint32_t candidate = 2; candidate <= n; candidate++)
    {
        int prime = 1;
        for (uint32_t d = 2; d * d <= candidate; d++)
        {
            if (candidate % d == 0)
            {
                prime = 0;
                break;
            }
        }
        if (!prime)
            continue;
        sum += candidate;
    }
    return sum;
}

NOINLINE uint32_t collatz_steps(uint32_t n)
{
    uint64_t value = n;
    uint32_t steps = 0;
    while (value != 1)
    {
        if (value & 1)
            value = 3 * value + 1;
        else
            value /= 2;
        steps++;
    }
    return steps;
}

NOINLINE uint32_t digit_sum(uint32_t n)
{
    uint32_t sum = 0;
    do
    {
        sum += n % 10;
        n /= 10;
    } while (n != 0);
    return sum;
}

NOINLINE uint32_t popcount(uint32_t n)
{
    uint32_t count = 0;
    while (n != 0)
    {
        n &= n - 1;
        count++;
    }
    return count;
}

NOINLINE uint64_t sum_of_squares(uint32_t n)
{
    uint64_t sum = 0;
    for (uint32_t i = 1; i <= n; i++)
        sum += (uint64_t)i * i;
    return sum;
}

NOINLINE uint32_t count_pairs(uint32_t n)
{
    uint32_t limit = n < 100 ? n : 100;
    uint32_t pairs = 0;
    for (uint32_t a = 1; a <= limit; a++)
    {
        for (uint32_t b = a; b <= limit; b++)
        {
            if ((a + b) % 7 == 0)
                pairs++;
        }
    }
    return pairs;
}

static void print_result(const char* label, uint64_t value)
{
    print(label);
    print_uint(value);
    print("\n");
}

void entry(void)
{
    const char* argv[2];
    int argc = get_args(argv, 2);

    uint32_t n = 0;
    if (argc != 2 || !parse_u32(argv[1], &n) || n < 1 || n > MAX_N)
    {
        print("usage: 05-loops <n>\n");
        print("  n: number from 1 to 100000, decimal or 0x-prefixed hex\n");
        ExitProcess(1);
    }

    print_fizzbuzz(n < FIZZBUZZ_PRINT_LIMIT ? n : FIZZBUZZ_PRINT_LIMIT);
    print_result("sum_primes:     ", sum_primes(n));
    print_result("collatz_steps:  ", collatz_steps(n));
    print_result("digit_sum:      ", digit_sum(n));
    print_result("popcount:       ", popcount(n));
    print_result("sum_of_squares: ", sum_of_squares(n));
    print_result("count_pairs:    ", count_pairs(n));

    ExitProcess(0);
}
