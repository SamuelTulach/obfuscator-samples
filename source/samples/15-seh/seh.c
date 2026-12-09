#include <Windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define NOINLINE __declspec(noinline)

#define CUSTOM_CODE 0xE0001234u
#define CONTINUABLE_CODE 0xE0005678u

static volatile uint32_t g_zero = 0;
static uint32_t g_finally_count = 0;
static uint32_t g_continued = 0;

NOINLINE DWORD access_violation(uint32_t x, ULONG_PTR* address, ULONG_PTR* operation)
{
    DWORD code = 0;
    __try
    {
        volatile uint32_t* bad = (volatile uint32_t*)(ULONG_PTR)(0x10 + (x & 0xF0));
        *bad = x;
    }
    __except (code = GetExceptionCode(),
              *operation = GetExceptionInformation()->ExceptionRecord->ExceptionInformation[0],
              *address = GetExceptionInformation()->ExceptionRecord->ExceptionInformation[1],
              EXCEPTION_EXECUTE_HANDLER)
    {
    }
    return code;
}

NOINLINE DWORD divide_by_zero(uint32_t x, uint32_t* result)
{
    __try
    {
        *result = x / g_zero;
        return 0;
    }
    __except (GetExceptionCode() == EXCEPTION_INT_DIVIDE_BY_ZERO ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        return GetExceptionCode();
    }
}

NOINLINE void raise_deep(uint32_t depth, uint32_t x)
{
    if (depth == 0)
    {
        ULONG_PTR arguments[2] = { x, x ^ 0xFFFFFFFFu };
        RaiseException(CUSTOM_CODE, EXCEPTION_NONCONTINUABLE, 2, arguments);
        return;
    }
    __try
    {
        raise_deep(depth - 1, x);
    }
    __finally
    {
        g_finally_count++;
    }
}

static int inner_filter(DWORD code)
{
    return code == CUSTOM_CODE ? EXCEPTION_CONTINUE_SEARCH : EXCEPTION_EXECUTE_HANDLER;
}

NOINLINE int nested_handlers(uint32_t x, ULONG_PTR* argument)
{
    int handled_by = 0;
    __try
    {
        __try
        {
            raise_deep(5, x);
        }
        __except (inner_filter(GetExceptionCode()))
        {
            handled_by = 1;
        }
    }
    __except (*argument = GetExceptionInformation()->ExceptionRecord->ExceptionInformation[1],
              GetExceptionCode() == CUSTOM_CODE ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        handled_by = 2;
    }
    return handled_by;
}

static int continue_filter(DWORD code)
{
    if (code != CONTINUABLE_CODE)
        return EXCEPTION_CONTINUE_SEARCH;
    g_continued++;
    return EXCEPTION_CONTINUE_EXECUTION;
}

NOINLINE uint32_t continue_execution(uint32_t count)
{
    uint32_t after = 0;
    __try
    {
        for (uint32_t i = 0; i < count; i++)
        {
            RaiseException(CONTINUABLE_CODE, 0, 0, NULL);
            after++;
        }
    }
    __except (continue_filter(GetExceptionCode()))
    {
    }
    return after;
}

NOINLINE int finally_and_leave(uint32_t x, uint32_t* steps)
{
    int abnormal = -1;
    *steps = 0;
    __try
    {
        (*steps)++;
        if (x & 1)
            __leave;
        (*steps)++;
    }
    __finally
    {
        abnormal = AbnormalTermination();
        (*steps) += 10;
    }
    return abnormal;
}

int main(int argc, char** argv)
{
    char* end = NULL;
    unsigned long long value = argc == 2 ? strtoull(argv[1], &end, 0) : 0;
    if (argc != 2 || end == argv[1] || *end != '\0' || value > 0xFFFFFFFFull)
    {
        printf("usage: 15-seh <x>\n");
        printf("  x: 32-bit unsigned number, decimal or 0x-prefixed hex\n");
        return 1;
    }
    uint32_t x = (uint32_t)value;

    ULONG_PTR address = 0, operation = 0;
    DWORD code = access_violation(x, &address, &operation);
    printf("access violation:   0x%08lX\n", code);
    printf("  operation %s, address 0x%016llX\n",
           operation == 1 ? "write" : operation == 0 ? "read" : "other", (unsigned long long)address);

    uint32_t quotient = 0xFFFFFFFFu;
    code = divide_by_zero(x, &quotient);
    printf("divide by zero:     0x%08lX\n", code);
    printf("  result unchanged: %s\n", quotient == 0xFFFFFFFFu ? "yes" : "no");

    ULONG_PTR argument = 0;
    int handled_by = nested_handlers(x, &argument);
    printf("nested handlers:    handled by %s, argument 0x%08llX, finally blocks %u\n",
           handled_by == 2 ? "outer" : handled_by == 1 ? "inner" : "none",
           (unsigned long long)argument, g_finally_count);

    uint32_t after = continue_execution(3);
    printf("continue execution: %u of 3 resumed, filter calls %u\n", after, g_continued);

    uint32_t steps = 0;
    int abnormal = finally_and_leave(x, &steps);
    printf("finally and leave:  steps %u, abnormal %d\n", steps, abnormal);

    return 0;
}
