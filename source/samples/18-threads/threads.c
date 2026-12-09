#include <Windows.h>
#include "shared_lib.h"

#define WORKER_COUNT 4u
#define MAX_N 100000u
#define QUEUE_SIZE 8u
#define BUCKETS 8u

typedef struct
{
    uint32_t n;
    HANDLE start;
    SYNCHRONIZATION_BARRIER barrier;

    volatile LONG atomic_count;
    volatile LONG64 atomic_sum;

    SRWLOCK srw;
    uint64_t srw_sum;
    uint32_t srw_max;

    CRITICAL_SECTION section;
    uint32_t histogram[BUCKETS];

    volatile LONG spin;
    uint64_t spin_sum;

    volatile LONG phase_one_done;
    volatile LONG phase_two_saw_all;
} shared_state;

typedef struct
{
    SRWLOCK lock;
    CONDITION_VARIABLE not_empty;
    CONDITION_VARIABLE not_full;
    uint32_t items[QUEUE_SIZE];
    uint32_t head;
    uint32_t count;
    uint32_t n;
    uint64_t consumed_sum;
    uint32_t consumed_count;
} queue_state;

static void spin_lock(volatile LONG* lock)
{
    while (InterlockedCompareExchange(lock, 1, 0) != 0)
        YieldProcessor();
}

static void spin_unlock(volatile LONG* lock)
{
    InterlockedExchange(lock, 0);
}

static DWORD WINAPI worker(LPVOID parameter)
{
    shared_state* s = (shared_state*)parameter;
    WaitForSingleObject(s->start, INFINITE);

    for (uint32_t i = 1; i <= s->n; i++)
    {
        InterlockedIncrement(&s->atomic_count);
        InterlockedExchangeAdd64(&s->atomic_sum, i);

        AcquireSRWLockExclusive(&s->srw);
        s->srw_sum += i;
        if (i > s->srw_max)
            s->srw_max = i;
        ReleaseSRWLockExclusive(&s->srw);

        EnterCriticalSection(&s->section);
        s->histogram[i % BUCKETS]++;
        LeaveCriticalSection(&s->section);

        spin_lock(&s->spin);
        s->spin_sum += (uint64_t)i * i;
        spin_unlock(&s->spin);
    }

    InterlockedIncrement(&s->phase_one_done);
    EnterSynchronizationBarrier(&s->barrier, 0);
    if (InterlockedCompareExchange(&s->phase_one_done, 0, 0) == (LONG)WORKER_COUNT)
        InterlockedIncrement(&s->phase_two_saw_all);
    return 0;
}

static DWORD WINAPI producer(LPVOID parameter)
{
    queue_state* q = (queue_state*)parameter;
    for (uint32_t i = 1; i <= q->n + 1; i++)
    {
        uint32_t item = i <= q->n ? i : 0;
        AcquireSRWLockExclusive(&q->lock);
        while (q->count == QUEUE_SIZE)
            SleepConditionVariableSRW(&q->not_full, &q->lock, INFINITE, 0);
        q->items[(q->head + q->count) % QUEUE_SIZE] = item;
        q->count++;
        ReleaseSRWLockExclusive(&q->lock);
        WakeConditionVariable(&q->not_empty);
    }
    return 0;
}

static DWORD WINAPI consumer(LPVOID parameter)
{
    queue_state* q = (queue_state*)parameter;
    for (;;)
    {
        AcquireSRWLockExclusive(&q->lock);
        while (q->count == 0)
            SleepConditionVariableSRW(&q->not_empty, &q->lock, INFINITE, 0);
        uint32_t item = q->items[q->head];
        q->head = (q->head + 1) % QUEUE_SIZE;
        q->count--;
        if (item != 0)
        {
            q->consumed_sum += item;
            q->consumed_count++;
        }
        ReleaseSRWLockExclusive(&q->lock);
        WakeConditionVariable(&q->not_full);

        if (item == 0)
            return 0;
    }
}

static int start_threads(HANDLE* threads, uint32_t count, LPTHREAD_START_ROUTINE routine, LPVOID parameter)
{
    for (uint32_t i = 0; i < count; i++)
    {
        threads[i] = CreateThread(NULL, 0, routine, parameter, 0, NULL);
        if (threads[i] == NULL)
            return 0;
    }
    return 1;
}

static void join_threads(HANDLE* threads, uint32_t count)
{
    WaitForMultipleObjects(count, threads, TRUE, INFINITE);
    for (uint32_t i = 0; i < count; i++)
        CloseHandle(threads[i]);
}

static void print_line(const char* label, uint64_t value)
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
        print("usage: 18-threads <n>\n");
        print("  n: number from 1 to 100000, decimal or 0x-prefixed hex\n");
        ExitProcess(1);
    }

    static shared_state s;
    s.n = n;
    s.start = CreateEventA(NULL, TRUE, FALSE, NULL);
    InitializeSynchronizationBarrier(&s.barrier, WORKER_COUNT, -1);
    InitializeSRWLock(&s.srw);
    InitializeCriticalSection(&s.section);

    HANDLE workers[WORKER_COUNT];
    if (s.start == NULL || !start_threads(workers, WORKER_COUNT, worker, &s))
    {
        print("thread start failed\n");
        ExitProcess(2);
    }
    SetEvent(s.start);
    join_threads(workers, WORKER_COUNT);
    DeleteSynchronizationBarrier(&s.barrier);
    DeleteCriticalSection(&s.section);
    CloseHandle(s.start);

    print_line("interlocked count: ", (uint64_t)s.atomic_count);
    print_line("interlocked sum:   ", (uint64_t)s.atomic_sum);
    print_line("srw sum:           ", s.srw_sum);
    print_line("srw max:           ", s.srw_max);
    print("histogram:        ");
    for (uint32_t b = 0; b < BUCKETS; b++)
    {
        print(" ");
        print_uint(s.histogram[b]);
    }
    print("\n");
    print_line("spinlock sum:      ", s.spin_sum);
    print_line("barrier saw all:   ", (uint64_t)s.phase_two_saw_all);

    static queue_state q;
    q.n = n;
    InitializeSRWLock(&q.lock);
    InitializeConditionVariable(&q.not_empty);
    InitializeConditionVariable(&q.not_full);

    HANDLE producers[2], consumers[2];
    if (!start_threads(consumers, 2, consumer, &q) || !start_threads(producers, 2, producer, &q))
    {
        print("thread start failed\n");
        ExitProcess(2);
    }
    join_threads(producers, 2);
    join_threads(consumers, 2);

    print_line("queue items:       ", q.consumed_count);
    print_line("queue sum:         ", q.consumed_sum);

    ExitProcess(0);
}
