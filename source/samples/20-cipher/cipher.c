#include <Windows.h>
#include "shared_lib.h"

#define AES_ROUNDS 10

static const uint8_t aes_sbox[256] = {
    0x63, 0x7C, 0x77, 0x7B, 0xF2, 0x6B, 0x6F, 0xC5, 0x30, 0x01, 0x67, 0x2B, 0xFE, 0xD7, 0xAB, 0x76,
    0xCA, 0x82, 0xC9, 0x7D, 0xFA, 0x59, 0x47, 0xF0, 0xAD, 0xD4, 0xA2, 0xAF, 0x9C, 0xA4, 0x72, 0xC0,
    0xB7, 0xFD, 0x93, 0x26, 0x36, 0x3F, 0xF7, 0xCC, 0x34, 0xA5, 0xE5, 0xF1, 0x71, 0xD8, 0x31, 0x15,
    0x04, 0xC7, 0x23, 0xC3, 0x18, 0x96, 0x05, 0x9A, 0x07, 0x12, 0x80, 0xE2, 0xEB, 0x27, 0xB2, 0x75,
    0x09, 0x83, 0x2C, 0x1A, 0x1B, 0x6E, 0x5A, 0xA0, 0x52, 0x3B, 0xD6, 0xB3, 0x29, 0xE3, 0x2F, 0x84,
    0x53, 0xD1, 0x00, 0xED, 0x20, 0xFC, 0xB1, 0x5B, 0x6A, 0xCB, 0xBE, 0x39, 0x4A, 0x4C, 0x58, 0xCF,
    0xD0, 0xEF, 0xAA, 0xFB, 0x43, 0x4D, 0x33, 0x85, 0x45, 0xF9, 0x02, 0x7F, 0x50, 0x3C, 0x9F, 0xA8,
    0x51, 0xA3, 0x40, 0x8F, 0x92, 0x9D, 0x38, 0xF5, 0xBC, 0xB6, 0xDA, 0x21, 0x10, 0xFF, 0xF3, 0xD2,
    0xCD, 0x0C, 0x13, 0xEC, 0x5F, 0x97, 0x44, 0x17, 0xC4, 0xA7, 0x7E, 0x3D, 0x64, 0x5D, 0x19, 0x73,
    0x60, 0x81, 0x4F, 0xDC, 0x22, 0x2A, 0x90, 0x88, 0x46, 0xEE, 0xB8, 0x14, 0xDE, 0x5E, 0x0B, 0xDB,
    0xE0, 0x32, 0x3A, 0x0A, 0x49, 0x06, 0x24, 0x5C, 0xC2, 0xD3, 0xAC, 0x62, 0x91, 0x95, 0xE4, 0x79,
    0xE7, 0xC8, 0x37, 0x6D, 0x8D, 0xD5, 0x4E, 0xA9, 0x6C, 0x56, 0xF4, 0xEA, 0x65, 0x7A, 0xAE, 0x08,
    0xBA, 0x78, 0x25, 0x2E, 0x1C, 0xA6, 0xB4, 0xC6, 0xE8, 0xDD, 0x74, 0x1F, 0x4B, 0xBD, 0x8B, 0x8A,
    0x70, 0x3E, 0xB5, 0x66, 0x48, 0x03, 0xF6, 0x0E, 0x61, 0x35, 0x57, 0xB9, 0x86, 0xC1, 0x1D, 0x9E,
    0xE1, 0xF8, 0x98, 0x11, 0x69, 0xD9, 0x8E, 0x94, 0x9B, 0x1E, 0x87, 0xE9, 0xCE, 0x55, 0x28, 0xDF,
    0x8C, 0xA1, 0x89, 0x0D, 0xBF, 0xE6, 0x42, 0x68, 0x41, 0x99, 0x2D, 0x0F, 0xB0, 0x54, 0xBB, 0x16
};

static const uint8_t aes_inv_sbox[256] = {
    0x52, 0x09, 0x6A, 0xD5, 0x30, 0x36, 0xA5, 0x38, 0xBF, 0x40, 0xA3, 0x9E, 0x81, 0xF3, 0xD7, 0xFB,
    0x7C, 0xE3, 0x39, 0x82, 0x9B, 0x2F, 0xFF, 0x87, 0x34, 0x8E, 0x43, 0x44, 0xC4, 0xDE, 0xE9, 0xCB,
    0x54, 0x7B, 0x94, 0x32, 0xA6, 0xC2, 0x23, 0x3D, 0xEE, 0x4C, 0x95, 0x0B, 0x42, 0xFA, 0xC3, 0x4E,
    0x08, 0x2E, 0xA1, 0x66, 0x28, 0xD9, 0x24, 0xB2, 0x76, 0x5B, 0xA2, 0x49, 0x6D, 0x8B, 0xD1, 0x25,
    0x72, 0xF8, 0xF6, 0x64, 0x86, 0x68, 0x98, 0x16, 0xD4, 0xA4, 0x5C, 0xCC, 0x5D, 0x65, 0xB6, 0x92,
    0x6C, 0x70, 0x48, 0x50, 0xFD, 0xED, 0xB9, 0xDA, 0x5E, 0x15, 0x46, 0x57, 0xA7, 0x8D, 0x9D, 0x84,
    0x90, 0xD8, 0xAB, 0x00, 0x8C, 0xBC, 0xD3, 0x0A, 0xF7, 0xE4, 0x58, 0x05, 0xB8, 0xB3, 0x45, 0x06,
    0xD0, 0x2C, 0x1E, 0x8F, 0xCA, 0x3F, 0x0F, 0x02, 0xC1, 0xAF, 0xBD, 0x03, 0x01, 0x13, 0x8A, 0x6B,
    0x3A, 0x91, 0x11, 0x41, 0x4F, 0x67, 0xDC, 0xEA, 0x97, 0xF2, 0xCF, 0xCE, 0xF0, 0xB4, 0xE6, 0x73,
    0x96, 0xAC, 0x74, 0x22, 0xE7, 0xAD, 0x35, 0x85, 0xE2, 0xF9, 0x37, 0xE8, 0x1C, 0x75, 0xDF, 0x6E,
    0x47, 0xF1, 0x1A, 0x71, 0x1D, 0x29, 0xC5, 0x89, 0x6F, 0xB7, 0x62, 0x0E, 0xAA, 0x18, 0xBE, 0x1B,
    0xFC, 0x56, 0x3E, 0x4B, 0xC6, 0xD2, 0x79, 0x20, 0x9A, 0xDB, 0xC0, 0xFE, 0x78, 0xCD, 0x5A, 0xF4,
    0x1F, 0xDD, 0xA8, 0x33, 0x88, 0x07, 0xC7, 0x31, 0xB1, 0x12, 0x10, 0x59, 0x27, 0x80, 0xEC, 0x5F,
    0x60, 0x51, 0x7F, 0xA9, 0x19, 0xB5, 0x4A, 0x0D, 0x2D, 0xE5, 0x7A, 0x9F, 0x93, 0xC9, 0x9C, 0xEF,
    0xA0, 0xE0, 0x3B, 0x4D, 0xAE, 0x2A, 0xF5, 0xB0, 0xC8, 0xEB, 0xBB, 0x3C, 0x83, 0x53, 0x99, 0x61,
    0x17, 0x2B, 0x04, 0x7E, 0xBA, 0x77, 0xD6, 0x26, 0xE1, 0x69, 0x14, 0x63, 0x55, 0x21, 0x0C, 0x7D
};

static const char message[] = "The quick brown fox jumps over the lazy dog.";

static uint8_t xtime(uint8_t x)
{
    return (uint8_t)((x << 1) ^ ((x >> 7) * 0x1B));
}

NOINLINE void aes128_expand_key(const uint8_t key[16], uint8_t round_keys[(AES_ROUNDS + 1) * 16])
{
    memcpy(round_keys, key, 16);
    uint8_t rcon = 1;
    for (int i = 16; i < (AES_ROUNDS + 1) * 16; i += 4)
    {
        uint8_t t[4] = { round_keys[i - 4], round_keys[i - 3], round_keys[i - 2], round_keys[i - 1] };
        if (i % 16 == 0)
        {
            uint8_t first = t[0];
            t[0] = (uint8_t)(aes_sbox[t[1]] ^ rcon);
            t[1] = aes_sbox[t[2]];
            t[2] = aes_sbox[t[3]];
            t[3] = aes_sbox[first];
            rcon = xtime(rcon);
        }
        for (int k = 0; k < 4; k++)
            round_keys[i + k] = round_keys[i - 16 + k] ^ t[k];
    }
}

static void add_round_key(uint8_t s[16], const uint8_t* key)
{
    for (int i = 0; i < 16; i++)
        s[i] ^= key[i];
}

static void sub_shift_rows(uint8_t s[16], const uint8_t* box, int inverse)
{
    uint8_t t[16];
    for (int c = 0; c < 4; c++)
    {
        for (int r = 0; r < 4; r++)
        {
            int moved = (inverse ? c + 4 - r : c + r) % 4;
            t[r + 4 * c] = box[s[r + 4 * moved]];
        }
    }
    memcpy(s, t, 16);
}

static void mix_columns(uint8_t s[16])
{
    for (int c = 0; c < 4; c++)
    {
        uint8_t* col = s + 4 * c;
        uint8_t all = col[0] ^ col[1] ^ col[2] ^ col[3];
        uint8_t first = col[0];
        col[0] ^= all ^ xtime(col[0] ^ col[1]);
        col[1] ^= all ^ xtime(col[1] ^ col[2]);
        col[2] ^= all ^ xtime(col[2] ^ col[3]);
        col[3] ^= all ^ xtime(col[3] ^ first);
    }
}

/* Multiplies each column by {04}x^2 + {05}, then mix_columns completes InvMixColumns. */
static void inv_mix_columns(uint8_t s[16])
{
    for (int c = 0; c < 4; c++)
    {
        uint8_t* col = s + 4 * c;
        uint8_t u = xtime(xtime(col[0] ^ col[2]));
        uint8_t v = xtime(xtime(col[1] ^ col[3]));
        col[0] ^= u;
        col[1] ^= v;
        col[2] ^= u;
        col[3] ^= v;
    }
    mix_columns(s);
}

NOINLINE void aes128_encrypt_block(const uint8_t* round_keys, const uint8_t in[16], uint8_t out[16])
{
    uint8_t s[16];
    memcpy(s, in, 16);
    add_round_key(s, round_keys);
    for (int round = 1; round <= AES_ROUNDS; round++)
    {
        sub_shift_rows(s, aes_sbox, 0);
        if (round != AES_ROUNDS)
            mix_columns(s);
        add_round_key(s, round_keys + round * 16);
    }
    memcpy(out, s, 16);
}

NOINLINE void aes128_decrypt_block(const uint8_t* round_keys, const uint8_t in[16], uint8_t out[16])
{
    uint8_t s[16];
    memcpy(s, in, 16);
    add_round_key(s, round_keys + AES_ROUNDS * 16);
    for (int round = AES_ROUNDS - 1; round >= 0; round--)
    {
        sub_shift_rows(s, aes_inv_sbox, 1);
        add_round_key(s, round_keys + round * 16);
        if (round != 0)
            inv_mix_columns(s);
    }
    memcpy(out, s, 16);
}

/* Adds PKCS#7 padding. The output buffer must have space for length + 16 bytes. */
NOINLINE size_t aes128_cbc_encrypt(const uint8_t key[16], const uint8_t iv[16], const uint8_t* in, size_t length, uint8_t* out)
{
    uint8_t round_keys[(AES_ROUNDS + 1) * 16];
    aes128_expand_key(key, round_keys);

    size_t padded = (length / 16 + 1) * 16;
    const uint8_t* previous = iv;
    for (size_t offset = 0; offset < padded; offset += 16)
    {
        uint8_t block[16];
        for (size_t i = 0; i < 16; i++)
        {
            size_t at = offset + i;
            uint8_t plain = at < length ? in[at] : (uint8_t)(padded - length);
            block[i] = plain ^ previous[i];
        }
        aes128_encrypt_block(round_keys, block, out + offset);
        previous = out + offset;
    }
    return padded;
}

/* Returns the length without padding, or 0 if the padding is not valid. */
NOINLINE size_t aes128_cbc_decrypt(const uint8_t key[16], const uint8_t iv[16], const uint8_t* in, size_t length, uint8_t* out)
{
    uint8_t round_keys[(AES_ROUNDS + 1) * 16];
    aes128_expand_key(key, round_keys);

    const uint8_t* previous = iv;
    for (size_t offset = 0; offset < length; offset += 16)
    {
        aes128_decrypt_block(round_keys, in + offset, out + offset);
        for (size_t i = 0; i < 16; i++)
            out[offset + i] ^= previous[i];
        previous = in + offset;
    }

    uint8_t pad = out[length - 1];
    if (pad == 0 || pad > 16)
        return 0;
    for (size_t i = length - pad; i < length; i++)
    {
        if (out[i] != pad)
            return 0;
    }
    return length - pad;
}

static uint32_t rotl(uint32_t v, int n)
{
    return (v << n) | (v >> (32 - n));
}

static uint32_t load_le32(const uint8_t* p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

#define QUARTER_ROUND(a, b, c, d) \
    x[a] += x[b]; x[d] = rotl(x[d] ^ x[a], 16); \
    x[c] += x[d]; x[b] = rotl(x[b] ^ x[c], 12); \
    x[a] += x[b]; x[d] = rotl(x[d] ^ x[a], 8); \
    x[c] += x[d]; x[b] = rotl(x[b] ^ x[c], 7)

NOINLINE void chacha20_block(const uint8_t key[32], uint32_t counter, const uint8_t nonce[12], uint8_t out[64])
{
    uint32_t state[16] = { 0x61707865u, 0x3320646Eu, 0x79622D32u, 0x6B206574u };
    for (int i = 0; i < 8; i++)
        state[4 + i] = load_le32(key + i * 4);
    state[12] = counter;
    for (int i = 0; i < 3; i++)
        state[13 + i] = load_le32(nonce + i * 4);

    uint32_t x[16];
    memcpy(x, state, sizeof(x));
    for (int i = 0; i < 10; i++)
    {
        QUARTER_ROUND(0, 4, 8, 12);
        QUARTER_ROUND(1, 5, 9, 13);
        QUARTER_ROUND(2, 6, 10, 14);
        QUARTER_ROUND(3, 7, 11, 15);
        QUARTER_ROUND(0, 5, 10, 15);
        QUARTER_ROUND(1, 6, 11, 12);
        QUARTER_ROUND(2, 7, 8, 13);
        QUARTER_ROUND(3, 4, 9, 14);
    }

    for (int i = 0; i < 16; i++)
    {
        uint32_t v = x[i] + state[i];
        out[i * 4] = (uint8_t)v;
        out[i * 4 + 1] = (uint8_t)(v >> 8);
        out[i * 4 + 2] = (uint8_t)(v >> 16);
        out[i * 4 + 3] = (uint8_t)(v >> 24);
    }
}

NOINLINE void chacha20_xor(const uint8_t key[32], uint32_t counter, const uint8_t nonce[12], const uint8_t* in, size_t length, uint8_t* out)
{
    uint8_t stream[64];
    for (size_t offset = 0; offset < length; offset += 64)
    {
        chacha20_block(key, counter++, nonce, stream);
        for (size_t i = 0; i < 64 && offset + i < length; i++)
            out[offset + i] = in[offset + i] ^ stream[i];
    }
}

static void random_bytes(uint32_t* state, uint8_t* out, size_t length)
{
    for (size_t i = 0; i < length; i += 4)
    {
        *state ^= *state << 13;
        *state ^= *state >> 17;
        *state ^= *state << 5;
        for (size_t k = 0; k < 4 && i + k < length; k++)
            out[i + k] = (uint8_t)(*state >> (k * 8));
    }
}

static void print_field(const char* label, const uint8_t* data, size_t length)
{
    print(label);
    print_bytes(data, length);
    print("\n");
}

static void print_test(const char* label, int ok)
{
    print(label);
    print(ok ? "ok\n" : "FAIL\n");
}

static int aes_test_vector(void)
{
    static const uint8_t plain[16] = {
        0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF
    };
    static const uint8_t expected[16] = {
        0x69, 0xC4, 0xE0, 0xD8, 0x6A, 0x7B, 0x04, 0x30, 0xD8, 0xCD, 0xB7, 0x80, 0x70, 0xB4, 0xC5, 0x5A
    };
    uint8_t key[16], round_keys[(AES_ROUNDS + 1) * 16], cipher[16], back[16];
    for (int i = 0; i < 16; i++)
        key[i] = (uint8_t)i;
    aes128_expand_key(key, round_keys);
    aes128_encrypt_block(round_keys, plain, cipher);
    aes128_decrypt_block(round_keys, cipher, back);
    return mem_eq(cipher, expected, 16) && mem_eq(back, plain, 16);
}

static int chacha_test_vector(void)
{
    static const char plain[] = "Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the future, sunscreen would be it.";
    static const uint8_t nonce[12] = { 0, 0, 0, 0, 0, 0, 0, 0x4A, 0, 0, 0, 0 };
    static const uint8_t expected[sizeof(plain) - 1] = {
        0x6E, 0x2E, 0x35, 0x9A, 0x25, 0x68, 0xF9, 0x80, 0x41, 0xBA, 0x07, 0x28, 0xDD, 0x0D, 0x69, 0x81,
        0xE9, 0x7E, 0x7A, 0xEC, 0x1D, 0x43, 0x60, 0xC2, 0x0A, 0x27, 0xAF, 0xCC, 0xFD, 0x9F, 0xAE, 0x0B,
        0xF9, 0x1B, 0x65, 0xC5, 0x52, 0x47, 0x33, 0xAB, 0x8F, 0x59, 0x3D, 0xAB, 0xCD, 0x62, 0xB3, 0x57,
        0x16, 0x39, 0xD6, 0x24, 0xE6, 0x51, 0x52, 0xAB, 0x8F, 0x53, 0x0C, 0x35, 0x9F, 0x08, 0x61, 0xD8,
        0x07, 0xCA, 0x0D, 0xBF, 0x50, 0x0D, 0x6A, 0x61, 0x56, 0xA3, 0x8E, 0x08, 0x8A, 0x22, 0xB6, 0x5E,
        0x52, 0xBC, 0x51, 0x4D, 0x16, 0xCC, 0xF8, 0x06, 0x81, 0x8C, 0xE9, 0x1A, 0xB7, 0x79, 0x37, 0x36,
        0x5A, 0xF9, 0x0B, 0xBF, 0x74, 0xA3, 0x5B, 0xE6, 0xB4, 0x0B, 0x8E, 0xED, 0xF2, 0x78, 0x5E, 0x42,
        0x87, 0x4D
    };
    uint8_t key[32], cipher[sizeof(plain) - 1];
    for (int i = 0; i < 32; i++)
        key[i] = (uint8_t)i;
    chacha20_xor(key, 1, nonce, (const uint8_t*)plain, sizeof(plain) - 1, cipher);
    return mem_eq(cipher, expected, sizeof(cipher));
}

void entry(void)
{
    const char* argv[2];
    int argc = get_args(argv, 2);

    uint32_t seed = 0;
    if (argc != 2 || !parse_u32(argv[1], &seed))
    {
        print("usage: 20-cipher <seed>\n");
        print("  seed: 32-bit unsigned number, decimal or 0x-prefixed hex\n");
        ExitProcess(1);
    }

    uint32_t state = seed * 2654435761u + 0x6D2B79F5u;
    if (state == 0)
        state = 1;
    uint8_t aes_key[16], iv[16], chacha_key[32], nonce[12];
    random_bytes(&state, aes_key, sizeof(aes_key));
    random_bytes(&state, iv, sizeof(iv));
    random_bytes(&state, chacha_key, sizeof(chacha_key));
    random_bytes(&state, nonce, sizeof(nonce));

    const size_t length = sizeof(message) - 1;
    static uint8_t cipher[sizeof(message) + 16];
    static char plain[sizeof(message) + 16];

    print_field("aes-128 key:      ", aes_key, sizeof(aes_key));
    print_field("aes-128-cbc iv:   ", iv, sizeof(iv));
    size_t cipher_length = aes128_cbc_encrypt(aes_key, iv, (const uint8_t*)message, length, cipher);
    print_field("aes-128-cbc:      ", cipher, cipher_length);
    size_t plain_length = aes128_cbc_decrypt(aes_key, iv, cipher, cipher_length, (uint8_t*)plain);
    plain[plain_length] = '\0';
    print("aes decrypt:      ");
    print(plain_length == length && mem_eq(plain, message, length) ? "ok \"" : "FAIL \"");
    print(plain);
    print("\"\n");

    print_field("chacha20 key:     ", chacha_key, sizeof(chacha_key));
    print_field("chacha20 nonce:   ", nonce, sizeof(nonce));
    chacha20_xor(chacha_key, 1, nonce, (const uint8_t*)message, length, cipher);
    print_field("chacha20:         ", cipher, length);
    chacha20_xor(chacha_key, 1, nonce, cipher, length, (uint8_t*)plain);
    print("chacha20 decrypt: ");
    print(mem_eq(plain, message, length) ? "ok\n" : "FAIL\n");

    print_test("test aes-128 (FIPS-197 C.1):     ", aes_test_vector());
    print_test("test chacha20 (RFC 8439 2.4.2):  ", chacha_test_vector());

    ExitProcess(0);
}
