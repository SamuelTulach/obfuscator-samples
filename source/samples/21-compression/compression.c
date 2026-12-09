#include <Windows.h>
#include "shared_lib.h"

#define INPUT_SIZE 8192u
#define BUFFER_SIZE 16384u

#define WINDOW_BITS 12
#define LENGTH_BITS 4
#define WINDOW_SIZE (1u << WINDOW_BITS)
#define MIN_MATCH 3u
#define MAX_MATCH (MIN_MATCH + (1u << LENGTH_BITS) - 1)
#define HASH_SIZE 4096u
#define MAX_CHAIN 64

#define SYMBOLS 256
#define MAX_CODE_LENGTH 32

typedef struct
{
    uint8_t* data;
    size_t capacity;
    size_t bit_position;
} bit_writer;

typedef struct
{
    const uint8_t* data;
    size_t length;
    size_t bit_position;
} bit_reader;

typedef struct
{
    uint32_t matches;
    uint32_t literals;
} lzss_stats;

static const char* const words[] = {
    "the ", "quick ", "brown ", "fox ", "jumps ", "over ", "lazy ", "dog ",
    "and ", "a ", "river ", "stone ", "green ", "field ", "under ", "sky "
};

static int put_bits(bit_writer* w, uint32_t value, int count)
{
    if ((w->bit_position + (size_t)count + 7) / 8 > w->capacity)
        return 0;
    for (int i = count - 1; i >= 0; i--)
    {
        size_t byte = w->bit_position >> 3;
        uint8_t mask = (uint8_t)(0x80u >> (w->bit_position & 7));
        if (value >> i & 1)
            w->data[byte] |= mask;
        else
            w->data[byte] &= (uint8_t)~mask;
        w->bit_position++;
    }
    return 1;
}

static int get_bits(bit_reader* r, int count, uint32_t* value)
{
    if (r->bit_position + (size_t)count > r->length * 8)
        return 0;
    uint32_t result = 0;
    for (int i = 0; i < count; i++)
    {
        uint8_t byte = r->data[r->bit_position >> 3];
        result = (result << 1) | ((byte >> (7 - (r->bit_position & 7))) & 1u);
        r->bit_position++;
    }
    *value = result;
    return 1;
}

static size_t writer_bytes(const bit_writer* w)
{
    return (w->bit_position + 7) / 8;
}

static uint32_t hash3(const uint8_t* p)
{
    return (((uint32_t)p[0] << 6) ^ ((uint32_t)p[1] << 3) ^ p[2]) & (HASH_SIZE - 1);
}

/* Output: 32-bit length, then a 0 flag and 8 literal bits, or a 1 flag, offset - 1 and length - MIN_MATCH. */
NOINLINE size_t lzss_compress(const uint8_t* in, size_t length, uint8_t* out, size_t capacity, lzss_stats* stats)
{
    static uint32_t head[HASH_SIZE];
    static uint32_t previous[WINDOW_SIZE];
    memset(head, 0, sizeof(head));

    bit_writer w = { out, capacity, 0 };
    if (!put_bits(&w, (uint32_t)length, 32))
        return 0;
    stats->matches = 0;
    stats->literals = 0;

    size_t position = 0;
    while (position < length)
    {
        size_t best_length = 0, best_offset = 0;
        size_t limit = length - position < MAX_MATCH ? length - position : MAX_MATCH;
        if (limit >= MIN_MATCH)
        {
            uint32_t candidate = head[hash3(in + position)];
            for (int steps = 0; candidate != 0 && steps < MAX_CHAIN; steps++)
            {
                size_t start = candidate - 1;
                if (position - start > WINDOW_SIZE)
                    break;
                size_t match = 0;
                while (match < limit && in[start + match] == in[position + match])
                    match++;
                if (match > best_length)
                {
                    best_length = match;
                    best_offset = position - start;
                    if (match == limit)
                        break;
                }
                candidate = previous[start & (WINDOW_SIZE - 1)];
            }
        }

        size_t advance;
        if (best_length >= MIN_MATCH)
        {
            if (!put_bits(&w, 1, 1) || !put_bits(&w, (uint32_t)(best_offset - 1), WINDOW_BITS) ||
                !put_bits(&w, (uint32_t)(best_length - MIN_MATCH), LENGTH_BITS))
                return 0;
            stats->matches++;
            advance = best_length;
        }
        else
        {
            if (!put_bits(&w, 0, 1) || !put_bits(&w, in[position], 8))
                return 0;
            stats->literals++;
            advance = 1;
        }

        for (size_t i = 0; i < advance; i++, position++)
        {
            if (position + MIN_MATCH <= length)
            {
                uint32_t h = hash3(in + position);
                previous[position & (WINDOW_SIZE - 1)] = head[h];
                head[h] = (uint32_t)position + 1;
            }
        }
    }
    return writer_bytes(&w);
}

NOINLINE size_t lzss_decompress(const uint8_t* in, size_t length, uint8_t* out, size_t capacity)
{
    bit_reader r = { in, length, 0 };
    uint32_t total;
    if (!get_bits(&r, 32, &total) || total > capacity)
        return 0;

    size_t produced = 0;
    while (produced < total)
    {
        uint32_t flag, value;
        if (!get_bits(&r, 1, &flag))
            return 0;
        if (flag == 0)
        {
            if (!get_bits(&r, 8, &value))
                return 0;
            out[produced++] = (uint8_t)value;
            continue;
        }

        uint32_t offset, match;
        if (!get_bits(&r, WINDOW_BITS, &offset) || !get_bits(&r, LENGTH_BITS, &match))
            return 0;
        offset += 1;
        match += MIN_MATCH;
        if (offset > produced || produced + match > total)
            return 0;
        /* The source can overlap the destination. Copy one byte at a time. */
        for (uint32_t i = 0; i < match; i++, produced++)
            out[produced] = out[produced - offset];
    }
    return produced;
}

/* Gives the code lengths of an optimal prefix code. Equal weights select the lower node index first. */
NOINLINE int huffman_code_lengths(const uint32_t frequency[SYMBOLS], uint8_t lengths[SYMBOLS])
{
    static uint32_t weight[2 * SYMBOLS];
    static int parent[2 * SYMBOLS];
    static int active[2 * SYMBOLS];
    int nodes = 0;

    for (int s = 0; s < SYMBOLS; s++)
    {
        lengths[s] = 0;
        weight[s] = frequency[s];
        parent[s] = -1;
        active[s] = frequency[s] != 0;
        nodes += active[s];
    }
    if (nodes == 0)
        return 1;
    if (nodes == 1)
    {
        for (int s = 0; s < SYMBOLS; s++)
        {
            if (active[s])
                lengths[s] = 1;
        }
        return 1;
    }

    int next = SYMBOLS;
    for (; nodes > 1; nodes--, next++)
    {
        int low[2] = { -1, -1 };
        for (int k = 0; k < 2; k++)
        {
            for (int i = 0; i < next; i++)
            {
                if (active[i] && (low[k] < 0 || weight[i] < weight[low[k]]))
                    low[k] = i;
            }
            active[low[k]] = 0;
        }
        weight[next] = weight[low[0]] + weight[low[1]];
        parent[next] = -1;
        active[next] = 1;
        parent[low[0]] = next;
        parent[low[1]] = next;
    }

    for (int s = 0; s < SYMBOLS; s++)
    {
        if (frequency[s] == 0)
            continue;
        int depth = 0;
        for (int n = s; parent[n] >= 0; n = parent[n])
            depth++;
        if (depth > MAX_CODE_LENGTH)
            return 0;
        lengths[s] = (uint8_t)depth;
    }
    return 1;
}

/* Gives canonical codes: shorter codes first, and equal lengths in symbol order. */
static void canonical_codes(const uint8_t lengths[SYMBOLS], uint32_t codes[SYMBOLS])
{
    uint32_t count[MAX_CODE_LENGTH + 1] = { 0 };
    uint32_t next_code[MAX_CODE_LENGTH + 1];
    for (int s = 0; s < SYMBOLS; s++)
        count[lengths[s]]++;
    count[0] = 0;

    uint32_t code = 0;
    for (int bits = 1; bits <= MAX_CODE_LENGTH; bits++)
    {
        code = (code + count[bits - 1]) << 1;
        next_code[bits] = code;
    }
    for (int s = 0; s < SYMBOLS; s++)
    {
        if (lengths[s] != 0)
            codes[s] = next_code[lengths[s]]++;
    }
}

/* Output: 256 code lengths, 32-bit length, then the codes. */
NOINLINE size_t huffman_compress(const uint8_t* in, size_t length, uint8_t* out, size_t capacity)
{
    uint32_t frequency[SYMBOLS] = { 0 };
    uint8_t lengths[SYMBOLS];
    uint32_t codes[SYMBOLS];

    for (size_t i = 0; i < length; i++)
        frequency[in[i]]++;
    if (!huffman_code_lengths(frequency, lengths))
        return 0;
    canonical_codes(lengths, codes);

    bit_writer w = { out, capacity, 0 };
    for (int s = 0; s < SYMBOLS; s++)
    {
        if (!put_bits(&w, lengths[s], 8))
            return 0;
    }
    if (!put_bits(&w, (uint32_t)length, 32))
        return 0;
    for (size_t i = 0; i < length; i++)
    {
        if (!put_bits(&w, codes[in[i]], lengths[in[i]]))
            return 0;
    }
    return writer_bytes(&w);
}

NOINLINE size_t huffman_decompress(const uint8_t* in, size_t length, uint8_t* out, size_t capacity)
{
    bit_reader r = { in, length, 0 };
    uint32_t count[MAX_CODE_LENGTH + 1] = { 0 };
    uint8_t sorted[SYMBOLS];
    uint32_t value;
    int symbols = 0;

    uint8_t lengths[SYMBOLS];
    for (int s = 0; s < SYMBOLS; s++)
    {
        if (!get_bits(&r, 8, &value) || value > MAX_CODE_LENGTH)
            return 0;
        lengths[s] = (uint8_t)value;
        count[value]++;
    }
    for (int bits = 1; bits <= MAX_CODE_LENGTH; bits++)
    {
        for (int s = 0; s < SYMBOLS; s++)
        {
            if (lengths[s] == bits)
                sorted[symbols++] = (uint8_t)s;
        }
    }

    uint32_t total;
    if (!get_bits(&r, 32, &total) || total > capacity)
        return 0;

    for (uint32_t produced = 0; produced < total; produced++)
    {
        uint32_t code = 0, first = 0, index = 0;
        int bits = 1;
        for (;; bits++)
        {
            uint32_t bit;
            if (bits > MAX_CODE_LENGTH || !get_bits(&r, 1, &bit))
                return 0;
            code |= bit;
            if (code - first < count[bits])
                break;
            index += count[bits];
            first = (first + count[bits]) << 1;
            code <<= 1;
        }
        out[produced] = sorted[index + code - first];
    }
    return total;
}

static uint32_t adler32(const uint8_t* data, size_t length)
{
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < length; i++)
    {
        a = (a + data[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

static uint32_t next_random(uint32_t* state)
{
    *state ^= *state << 13;
    *state ^= *state >> 17;
    *state ^= *state << 5;
    return *state;
}

/* Gives text-like data, then random bytes, then a run of one byte value. */
static void make_input(uint32_t seed, uint8_t* out)
{
    uint32_t state = seed * 2654435761u + 0x6D2B79F5u;
    if (state == 0)
        state = 1;

    size_t used = 0;
    while (used < INPUT_SIZE * 3 / 4)
    {
        uint32_t r = next_random(&state);
        const char* word = words[r % 16];
        for (size_t i = 0; word[i] != '\0' && used < INPUT_SIZE * 3 / 4; i++)
            out[used++] = (uint8_t)(r % 7 == 0 && word[i + 1] == '\0' ? '\n' : word[i]);
    }
    while (used < INPUT_SIZE * 7 / 8)
        out[used++] = (uint8_t)next_random(&state);
    while (used < INPUT_SIZE)
        out[used++] = (uint8_t)seed;
}

static void print_result(const char* label, size_t size, int ok)
{
    print(label);
    print_uint(size);
    print(" bytes (");
    print_double(100.0 * (double)size / INPUT_SIZE, 1);
    print("%), round trip ");
    print(ok ? "ok\n" : "FAIL\n");
}

void entry(void)
{
    const char* argv[2];
    int argc = get_args(argv, 2);

    uint32_t seed = 0;
    if (argc != 2 || !parse_u32(argv[1], &seed))
    {
        print("usage: 21-compression <seed>\n");
        print("  seed: 32-bit unsigned number, decimal or 0x-prefixed hex\n");
        ExitProcess(1);
    }

    static uint8_t input[INPUT_SIZE];
    static uint8_t packed[BUFFER_SIZE];
    static uint8_t stage[BUFFER_SIZE];
    static uint8_t output[BUFFER_SIZE];
    make_input(seed, input);

    print("input:          ");
    print_uint(INPUT_SIZE);
    print(" bytes, adler32 ");
    print_hex(adler32(input, INPUT_SIZE), 8);
    print("\n");

    lzss_stats stats;
    size_t size = lzss_compress(input, INPUT_SIZE, packed, BUFFER_SIZE, &stats);
    size_t back = lzss_decompress(packed, size, output, BUFFER_SIZE);
    print_result("lzss:           ", size, size != 0 && back == INPUT_SIZE && mem_eq(output, input, INPUT_SIZE));
    print("  matches ");
    print_uint(stats.matches);
    print(", literals ");
    print_uint(stats.literals);
    print("\n");

    size = huffman_compress(input, INPUT_SIZE, packed, BUFFER_SIZE);
    back = huffman_decompress(packed, size, output, BUFFER_SIZE);
    print_result("huffman:        ", size, size != 0 && back == INPUT_SIZE && mem_eq(output, input, INPUT_SIZE));

    size_t lz_size = lzss_compress(input, INPUT_SIZE, stage, BUFFER_SIZE, &stats);
    size = huffman_compress(stage, lz_size, packed, BUFFER_SIZE);
    size_t stage_back = huffman_decompress(packed, size, stage, BUFFER_SIZE);
    back = lzss_decompress(stage, stage_back, output, BUFFER_SIZE);
    print_result("lzss + huffman: ", size, size != 0 && stage_back == lz_size && back == INPUT_SIZE && mem_eq(output, input, INPUT_SIZE));

    ExitProcess(0);
}
