#include <Windows.h>
#include "shared_lib.h"

#define WORKER_COUNT 4u

__declspec(thread) uint32_t tls_value = 0x1234u;
__declspec(thread) uint32_t tls_zero;
__declspec(thread) uint32_t tls_attached;
__declspec(thread) uint32_t tls_is_worker;

typedef struct
{
    const char* name;
    uint32_t* counter;
} config;

typedef struct
{
    uint32_t index;
    uint32_t input;
    uint32_t initial;
    uint32_t zero;
    uint32_t attached;
    uint32_t result;
} worker_result;

uint32_t g_counter = 100;
uint32_t g_slots[16];
config g_config = { "config", &g_counter };
worker_result g_results[WORKER_COUNT];

volatile LONG g_entry_started;
volatile LONG g_process_attach_count;
volatile LONG g_callback_before_entry;
volatile LONG g_worker_detach_count;

static void NTAPI tls_callback(PVOID module, DWORD reason, PVOID reserved)
{
    (void)module;
    (void)reserved;

    switch (reason)
    {
    case DLL_PROCESS_ATTACH:
        InterlockedIncrement(&g_process_attach_count);
        if (!g_entry_started)
            g_callback_before_entry = 1;
        tls_attached = 1;
        break;
    case DLL_THREAD_ATTACH:
        tls_attached = 1;
        break;
    case DLL_THREAD_DETACH:
        if (tls_is_worker)
            InterlockedIncrement(&g_worker_detach_count);
        break;
    default:
        break;
    }
}

#pragma section(".CRT$XLB", long, read)
__declspec(allocate(".CRT$XLB")) const PIMAGE_TLS_CALLBACK tls_callback_entry = tls_callback;
#pragma comment(linker, "/include:tls_callback_entry")

NOINLINE uint32_t next_id(void)
{
    static uint32_t counter = 500;
    return counter++;
}

static DWORD WINAPI worker(LPVOID parameter)
{
    worker_result* result = (worker_result*)parameter;

    tls_is_worker = 1;
    result->initial = tls_value;
    result->zero = tls_zero;
    result->attached = tls_attached;

    for (uint32_t i = 0; i <= result->index; i++)
        tls_value = tls_value * 31u + result->input + i;
    tls_zero += result->index;

    result->result = tls_value ^ tls_zero;
    return 0;
}

static void print_line(const char* label, uint64_t value)
{
    print(label);
    print_uint(value);
    print("\n");
}

static void print_hex_line(const char* label, uint32_t value)
{
    print(label);
    print_hex(value, 8);
    print("\n");
}

void entry(void)
{
    g_entry_started = 1;

    const char* argv[2];
    int argc = get_args(argv, 2);

    uint32_t input = 0;
    if (argc != 2 || !parse_u32(argv[1], &input))
    {
        print("usage: 13-tls <x>\n");
        print("  x: 32-bit unsigned number, decimal or 0x-prefixed hex\n");
        ExitProcess(1);
    }

    print("callback before entry: ");
    print(g_callback_before_entry ? "yes\n" : "no\n");
    print_line("process attach count:  ", (uint64_t)g_process_attach_count);
    print_hex_line("main tls_value:        ", tls_value);
    print_line("main tls_attached:     ", tls_attached);

    HANDLE threads[WORKER_COUNT];
    for (uint32_t i = 0; i < WORKER_COUNT; i++)
    {
        g_results[i].index = i;
        g_results[i].input = input;
        threads[i] = CreateThread(NULL, 0, worker, &g_results[i], 0, NULL);
        if (threads[i] == NULL)
        {
            print("CreateThread failed\n");
            ExitProcess(2);
        }
    }
    WaitForMultipleObjects(WORKER_COUNT, threads, TRUE, INFINITE);
    for (uint32_t i = 0; i < WORKER_COUNT; i++)
        CloseHandle(threads[i]);

    for (uint32_t i = 0; i < WORKER_COUNT; i++)
    {
        const worker_result* r = &g_results[i];
        print("worker ");
        print_uint(i);
        print(": initial ");
        print_hex(r->initial, 8);
        print(" zero ");
        print_uint(r->zero);
        print(" attached ");
        print_uint(r->attached);
        print(" result ");
        print_hex(r->result, 8);
        print("\n");
    }
    print_line("worker detach count:   ", (uint64_t)g_worker_detach_count);
    print_hex_line("main tls_value after:  ", tls_value);

    *g_config.counter += input;
    g_slots[input % 16] = input;
    uint32_t slot_sum = 0;
    for (uint32_t i = 0; i < 16; i++)
        slot_sum += g_slots[i];

    print(g_config.name);
    print(" counter:        ");
    print_uint(g_counter);
    print("\n");
    print_line("slot sum:              ", slot_sum);
    print("next_id:               ");
    for (int i = 0; i < 3; i++)
    {
        print_uint(next_id());
        print(i < 2 ? " " : "\n");
    }

    ExitProcess(0);
}
