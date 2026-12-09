#include <Windows.h>
#include "shared_lib.h"

typedef uint32_t (*binary_op)(uint32_t a, uint32_t b);
typedef void (*visit_fn)(uint32_t value, void* context);
typedef const void* (*state_fn)(uint32_t bit, uint32_t visits[2]);

NOINLINE uint32_t op_rotate(uint32_t a, uint32_t b) { return (a << (b & 31)) | (a >> ((32 - b) & 31)); }
NOINLINE uint32_t op_blend(uint32_t a, uint32_t b)  { return (a & 0xFFFF0000u) | (b & 0x0000FFFFu); }
NOINLINE uint32_t op_scale(uint32_t a, uint32_t b)  { return a * 2654435761u + b; }
NOINLINE uint32_t op_fold(uint32_t a, uint32_t b)   { return (a ^ (a >> 16)) + (b ^ (b << 16)); }

typedef struct
{
    const char* name;
    binary_op function;
} op_entry;

static const op_entry op_table[] =
{
    { "rotate", op_rotate },
    { "blend ", op_blend },
    { "scale ", op_scale },
    { "fold  ", op_fold },
};

#define OP_COUNT (sizeof(op_table) / sizeof(op_table[0]))

NOINLINE binary_op select_op(uint32_t selector)
{
    return op_table[selector % OP_COUNT].function;
}

NOINLINE uint32_t reduce(const uint32_t* values, size_t count, binary_op op, uint32_t initial)
{
    uint32_t result = initial;
    for (size_t i = 0; i < count; i++)
        result = op(result, values[i]);
    return result;
}

NOINLINE void for_each(const uint32_t* values, size_t count, visit_fn visit, void* context)
{
    for (size_t i = 0; i < count; i++)
        visit(values[i], context);
}

static void visit_sum(uint32_t value, void* context)
{
    *(uint64_t*)context += value;
}

static void visit_max(uint32_t value, void* context)
{
    uint32_t* best = (uint32_t*)context;
    if (value > *best)
        *best = value;
}

/* Different visit slots prevent /OPT:ICF from folding the two states into one function. */
static const void* state_even(uint32_t bit, uint32_t visits[2]);
static const void* state_odd(uint32_t bit, uint32_t visits[2]);

static const void* state_even(uint32_t bit, uint32_t visits[2])
{
    visits[0]++;
    return bit ? (const void*)state_odd : (const void*)state_even;
}

static const void* state_odd(uint32_t bit, uint32_t visits[2])
{
    visits[1]++;
    return bit ? (const void*)state_even : (const void*)state_odd;
}

NOINLINE int parity_machine(uint32_t x, uint32_t visits[2])
{
    state_fn state = state_even;
    visits[0] = 0;
    visits[1] = 0;
    for (int i = 0; i < 32; i++)
        state = (state_fn)state((x >> i) & 1, visits);
    return state == state_odd;
}

void entry(void)
{
    const char* argv[2];
    int argc = get_args(argv, 2);

    uint32_t x = 0;
    if (argc != 2 || !parse_u32(argv[1], &x))
    {
        print("usage: 09-function_pointers <x>\n");
        print("  x: 32-bit unsigned number, decimal or 0x-prefixed hex\n");
        ExitProcess(1);
    }

    void (*printer)(const char*) = print;
    int (WINAPI *length_of)(LPCSTR) = lstrlenA;

    uint32_t values[6];
    for (uint32_t i = 0; i < 6; i++)
        values[i] = x ^ (i * 0x9E3779B9u);

    printer("table:\n");
    for (size_t i = 0; i < OP_COUNT; i++)
    {
        printer("  ");
        printer(op_table[i].name);
        printer("(x, 7) = ");
        print_hex(op_table[i].function(x, 7), 8);
        printer("\n");
    }

    binary_op selected = select_op(x);
    printer("selected: ");
    printer(op_table[x % OP_COUNT].name);
    printer("\n");
    printer("reduce:   ");
    print_hex(reduce(values, 6, selected, x), 8);
    printer("\n");

    uint64_t sum = 0;
    uint32_t best = 0;
    for_each(values, 6, visit_sum, &sum);
    for_each(values, 6, visit_max, &best);
    printer("sum:      ");
    print_uint(sum);
    printer("\nmax:      ");
    print_hex(best, 8);
    printer("\n");

    uint32_t visits[2];
    printer("parity:   ");
    printer(parity_machine(x, visits) ? "odd" : "even");
    printer(" (even state ");
    print_uint(visits[0]);
    printer(", odd state ");
    print_uint(visits[1]);
    printer(")\n");

    printer("lstrlenA: ");
    print_uint((uint64_t)length_of("function pointer"));
    printer("\n");

    ExitProcess(0);
}
