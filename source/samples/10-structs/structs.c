#include <Windows.h>
#include "shared_lib.h"

#define RECORD_COUNT 10u
#define NAME_SIZE 12u

typedef struct
{
    uint32_t id;
    char name[NAME_SIZE];
    int16_t quarters[4];
    int32_t score;
    uint16_t age;
    uint8_t level;
    uint8_t flags;
} record;

typedef int (*compare_fn)(const void* a, const void* b);

static const char* const syllables[16] =
{
    "ka", "lo", "mi", "ra", "ze", "to", "vin", "sa",
    "dor", "el", "qu", "ny", "bas", "fi", "go", "tha",
};

static uint32_t lcg_next(uint32_t* state)
{
    *state = *state * 1664525u + 1013904223u;
    return *state >> 8;
}

NOINLINE void make_records(record* records, uint32_t count, uint32_t seed)
{
    uint32_t state = seed;
    for (uint32_t i = 0; i < count; i++)
    {
        record* r = &records[i];
        r->id = 1000 + (i * 37 + seed) % 64;

        uint32_t pos = 0;
        for (int part = 0; part < 2; part++)
        {
            const char* syllable = syllables[lcg_next(&state) & 15];
            for (; *syllable != '\0' && pos < NAME_SIZE - 1; syllable++)
                r->name[pos++] = *syllable;
        }
        r->name[0] = (char)(r->name[0] - 'a' + 'A');
        r->name[pos] = '\0';

        r->score = 0;
        for (int q = 0; q < 4; q++)
        {
            r->quarters[q] = (int16_t)((int32_t)(lcg_next(&state) % 201) - 50);
            r->score += r->quarters[q];
        }

        r->age = (uint16_t)(18 + lcg_next(&state) % 50);
        r->level = (uint8_t)(1 + lcg_next(&state) % 5);
        r->flags = (uint8_t)(lcg_next(&state) & 0xFF);
    }
}

static void swap_bytes(uint8_t* a, uint8_t* b, size_t size)
{
    for (size_t i = 0; i < size; i++)
    {
        uint8_t t = a[i];
        a[i] = b[i];
        b[i] = t;
    }
}

NOINLINE void sort(void* base, size_t count, size_t size, compare_fn compare)
{
    uint8_t* bytes = (uint8_t*)base;
    if (count < 2)
        return;

    uint8_t* pivot = bytes + (count - 1) * size;
    size_t store = 0;
    for (size_t i = 0; i + 1 < count; i++)
    {
        if (compare(bytes + i * size, pivot) < 0)
        {
            swap_bytes(bytes + i * size, bytes + store * size, size);
            store++;
        }
    }
    swap_bytes(bytes + store * size, pivot, size);

    sort(bytes, store, size, compare);
    sort(bytes + (store + 1) * size, count - store - 1, size, compare);
}

NOINLINE const void* search(const void* key, const void* base, size_t count, size_t size, compare_fn compare)
{
    const uint8_t* bytes = (const uint8_t*)base;
    size_t low = 0;
    size_t high = count;
    while (low < high)
    {
        size_t mid = low + (high - low) / 2;
        int result = compare(key, bytes + mid * size);
        if (result == 0)
            return bytes + mid * size;
        if (result < 0)
            high = mid;
        else
            low = mid + 1;
    }
    return NULL;
}

static int compare_id(uint32_t a, uint32_t b)
{
    return (a > b) - (a < b);
}

static int by_score_desc(const void* a, const void* b)
{
    const record* x = (const record*)a;
    const record* y = (const record*)b;
    if (x->score != y->score)
        return x->score > y->score ? -1 : 1;
    return compare_id(x->id, y->id);
}

static int by_name(const void* a, const void* b)
{
    const record* x = (const record*)a;
    const record* y = (const record*)b;
    int result = str_cmp(x->name, y->name);
    return result != 0 ? result : compare_id(x->id, y->id);
}

static int by_age_then_level(const void* a, const void* b)
{
    const record* x = (const record*)a;
    const record* y = (const record*)b;
    if (x->age != y->age)
        return x->age < y->age ? -1 : 1;
    if (x->level != y->level)
        return x->level > y->level ? -1 : 1;
    return compare_id(x->id, y->id);
}

static int pointer_by_id(const void* a, const void* b)
{
    const record* x = *(const record* const*)a;
    const record* y = *(const record* const*)b;
    return compare_id(x->id, y->id);
}

static int key_by_id(const void* key, const void* element)
{
    const record* r = *(const record* const*)element;
    return compare_id(*(const uint32_t*)key, r->id);
}

static void print_padded(const char* text, size_t width)
{
    print(text);
    for (size_t i = str_len(text); i < width; i++)
        print(" ");
}

static void print_record(const record* r)
{
    print("  ");
    print_uint(r->id);
    print("  ");
    print_padded(r->name, NAME_SIZE);
    print_int(r->score);
    print("\t[");
    for (int q = 0; q < 4; q++)
    {
        print_int(r->quarters[q]);
        print(q < 3 ? " " : "]");
    }
    print("\tage ");
    print_uint(r->age);
    print(" level ");
    print_uint(r->level);
    print(" flags ");
    print_hex(r->flags, 2);
    print("\n");
}

static void print_table(const char* title, const record* records, uint32_t count)
{
    print(title);
    print(":\n");
    for (uint32_t i = 0; i < count; i++)
        print_record(&records[i]);
}

NOINLINE void quarter_totals(const record* records, uint32_t count, int32_t totals[4])
{
    for (int q = 0; q < 4; q++)
        totals[q] = 0;
    for (uint32_t i = 0; i < count; i++)
    {
        for (int q = 0; q < 4; q++)
            totals[q] += records[i].quarters[q];
    }
}

void entry(void)
{
    const char* argv[2];
    int argc = get_args(argv, 2);

    uint32_t seed = 0;
    if (argc != 2 || !parse_u32(argv[1], &seed))
    {
        print("usage: 10-structs <seed>\n");
        print("  seed: 32-bit unsigned number, decimal or 0x-prefixed hex\n");
        ExitProcess(1);
    }

    record records[RECORD_COUNT];
    make_records(records, RECORD_COUNT, seed);
    print_table("generated", records, RECORD_COUNT);

    sort(records, RECORD_COUNT, sizeof(record), by_score_desc);
    print_table("by score", records, RECORD_COUNT);

    sort(records, RECORD_COUNT, sizeof(record), by_name);
    print_table("by name", records, RECORD_COUNT);

    sort(records, RECORD_COUNT, sizeof(record), by_age_then_level);
    print_table("by age, then level", records, RECORD_COUNT);

    const record* by_id[RECORD_COUNT];
    for (uint32_t i = 0; i < RECORD_COUNT; i++)
        by_id[i] = &records[i];
    sort((void*)by_id, RECORD_COUNT, sizeof(by_id[0]), pointer_by_id);

    print("ids:");
    for (uint32_t i = 0; i < RECORD_COUNT; i++)
    {
        print(" ");
        print_uint(by_id[i]->id);
    }
    print("\n");

    uint32_t keys[2] = { records[seed % RECORD_COUNT].id, 999 };
    for (int k = 0; k < 2; k++)
    {
        const record* const* found = (const record* const*)search(&keys[k], (const void*)by_id, RECORD_COUNT, sizeof(by_id[0]), key_by_id);
        print("search ");
        print_uint(keys[k]);
        print(": ");
        print(found != NULL ? (*found)->name : "not found");
        print("\n");
    }

    int32_t totals[4];
    quarter_totals(records, RECORD_COUNT, totals);
    print("quarter totals:");
    for (int q = 0; q < 4; q++)
    {
        print(" ");
        print_int(totals[q]);
    }
    print("\n");

    ExitProcess(0);
}
