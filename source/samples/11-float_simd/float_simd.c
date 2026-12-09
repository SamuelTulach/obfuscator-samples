#include <Windows.h>
#include <intrin.h>
#include <immintrin.h>
#include "shared_lib.h"

NOINLINE void make_inputs(uint32_t seed, float a[16], float b[16])
{
    for (int i = 0; i < 16; i++)
    {
        a[i] = (float)((int32_t)((seed >> ((i * 2) % 32)) & 0x3F) - 16) / 16.0f;
        b[i] = (float)((int32_t)((i * 7 + (seed & 0xFF)) % 61) - 30) / 8.0f;
    }
}

NOINLINE void matmul_scalar(const float a[16], const float b[16], float out[16])
{
    for (int row = 0; row < 4; row++)
    {
        for (int col = 0; col < 4; col++)
        {
            float sum = a[row * 4] * b[col];
            for (int k = 1; k < 4; k++)
                sum += a[row * 4 + k] * b[k * 4 + col];
            out[row * 4 + col] = sum;
        }
    }
}

NOINLINE void matmul_sse(const float a[16], const float b[16], float out[16])
{
    __m128 b0 = _mm_loadu_ps(&b[0]);
    __m128 b1 = _mm_loadu_ps(&b[4]);
    __m128 b2 = _mm_loadu_ps(&b[8]);
    __m128 b3 = _mm_loadu_ps(&b[12]);

    for (int row = 0; row < 4; row++)
    {
        __m128 r = _mm_mul_ps(_mm_set1_ps(a[row * 4 + 0]), b0);
        r = _mm_add_ps(r, _mm_mul_ps(_mm_set1_ps(a[row * 4 + 1]), b1));
        r = _mm_add_ps(r, _mm_mul_ps(_mm_set1_ps(a[row * 4 + 2]), b2));
        r = _mm_add_ps(r, _mm_mul_ps(_mm_set1_ps(a[row * 4 + 3]), b3));
        _mm_storeu_ps(&out[row * 4], r);
    }
}

NOINLINE void matmul_double_scalar(const double a[16], const double b[16], double out[16])
{
    for (int row = 0; row < 4; row++)
    {
        for (int col = 0; col < 4; col++)
        {
            double sum = a[row * 4] * b[col];
            for (int k = 1; k < 4; k++)
                sum += a[row * 4 + k] * b[k * 4 + col];
            out[row * 4 + col] = sum;
        }
    }
}

NOINLINE void matmul_avx(const double a[16], const double b[16], double out[16])
{
    __m256d b0 = _mm256_loadu_pd(&b[0]);
    __m256d b1 = _mm256_loadu_pd(&b[4]);
    __m256d b2 = _mm256_loadu_pd(&b[8]);
    __m256d b3 = _mm256_loadu_pd(&b[12]);

    for (int row = 0; row < 4; row++)
    {
        __m256d r = _mm256_mul_pd(_mm256_set1_pd(a[row * 4 + 0]), b0);
        r = _mm256_add_pd(r, _mm256_mul_pd(_mm256_set1_pd(a[row * 4 + 1]), b1));
        r = _mm256_add_pd(r, _mm256_mul_pd(_mm256_set1_pd(a[row * 4 + 2]), b2));
        r = _mm256_add_pd(r, _mm256_mul_pd(_mm256_set1_pd(a[row * 4 + 3]), b3));
        _mm256_storeu_pd(&out[row * 4], r);
    }
    _mm256_zeroupper();
}

NOINLINE int avx_supported(void)
{
    int info[4];
    __cpuid(info, 1);
    int osxsave = (info[2] >> 27) & 1;
    int avx = (info[2] >> 28) & 1;
    if (!osxsave || !avx)
        return 0;
    return (_xgetbv(0) & 6) == 6;
}

NOINLINE float dot_sse(const float a[4], const float b[4])
{
    __m128 product = _mm_mul_ps(_mm_loadu_ps(a), _mm_loadu_ps(b));
    __m128 high = _mm_movehl_ps(product, product);
    __m128 sum = _mm_add_ps(product, high);
    sum = _mm_add_ss(sum, _mm_shuffle_ps(sum, sum, 1));
    return _mm_cvtss_f32(sum);
}

NOINLINE double newton_sqrt(double value)
{
    double x = value > 1.0 ? value : 1.0;
    for (int i = 0; i < 20; i++)
        x = 0.5 * (x + value / x);
    return x;
}

NOINLINE double hardware_sqrt(double value)
{
    return _mm_cvtsd_f64(_mm_sqrt_sd(_mm_setzero_pd(), _mm_set_sd(value)));
}

NOINLINE double sin_taylor(double t)
{
    double t2 = t * t;
    double r = -1.0 / 39916800.0;
    r = r * t2 + 1.0 / 362880.0;
    r = r * t2 - 1.0 / 5040.0;
    r = r * t2 + 1.0 / 120.0;
    r = r * t2 - 1.0 / 6.0;
    r = r * t2 + 1.0;
    return r * t;
}

NOINLINE uint32_t byte_sum_sse2(uint32_t seed)
{
    uint8_t bytes[16];
    uint32_t state = seed;
    for (int i = 0; i < 16; i++)
    {
        state = state * 1103515245u + 12345u;
        bytes[i] = (uint8_t)(state >> 16);
    }

    __m128i v = _mm_loadu_si128((const __m128i*)bytes);
    __m128i sums = _mm_sad_epu8(v, _mm_setzero_si128());
    return (uint32_t)(_mm_cvtsi128_si32(sums) + _mm_extract_epi16(sums, 4));
}

NOINLINE const char* classify(double value)
{
    if (value != value)
        return "nan";
    if (value == 0.0)
        return "zero";
    if (value > 1.7976931348623157e308 || value < -1.7976931348623157e308)
        return "infinity";
    if (value < 2.2250738585072014e-308 && value > -2.2250738585072014e-308)
        return "subnormal";
    return "normal";
}

static double from_bits(uint64_t bits)
{
    double value;
    __m128i v = _mm_cvtsi64_si128((int64_t)bits);
    value = _mm_cvtsd_f64(_mm_castsi128_pd(v));
    return value;
}

static int same_floats(const float* a, const float* b, int count)
{
    for (int i = 0; i < count; i++)
    {
        if (a[i] != b[i])
            return 0;
    }
    return 1;
}

static int same_doubles(const double* a, const double* b, int count)
{
    for (int i = 0; i < count; i++)
    {
        if (a[i] != b[i])
            return 0;
    }
    return 1;
}

static void print_matrix(const float m[16])
{
    for (int row = 0; row < 4; row++)
    {
        print("  ");
        for (int col = 0; col < 4; col++)
        {
            print_double(m[row * 4 + col], 4);
            print(col < 3 ? " " : "\n");
        }
    }
}

void entry(void)
{
    const char* argv[2];
    int argc = get_args(argv, 2);

    uint32_t seed = 0;
    if (argc != 2 || !parse_u32(argv[1], &seed))
    {
        print("usage: 11-float_simd <seed>\n");
        print("  seed: 32-bit unsigned number, decimal or 0x-prefixed hex\n");
        ExitProcess(1);
    }

    float a[16], b[16], scalar[16], sse[16];
    make_inputs(seed, a, b);
    matmul_scalar(a, b, scalar);
    matmul_sse(a, b, sse);

    print("matmul (float):\n");
    print_matrix(sse);
    print("sse matches scalar: ");
    print(same_floats(scalar, sse, 16) ? "yes\n" : "no\n");

    double da[16], db[16], dscalar[16], davx[16];
    for (int i = 0; i < 16; i++)
    {
        da[i] = a[i];
        db[i] = b[i];
    }
    matmul_double_scalar(da, db, dscalar);
    print("avx matches scalar: ");
    if (avx_supported())
    {
        matmul_avx(da, db, davx);
        print(same_doubles(dscalar, davx, 16) ? "yes\n" : "no\n");
    }
    else
    {
        print("avx not supported\n");
    }
    print("double trace: ");
    print_double(dscalar[0] + dscalar[5] + dscalar[10] + dscalar[15], 6);
    print("\n");

    print("dot_sse(row 0, row 1): ");
    print_double(dot_sse(&a[0], &a[4]), 6);
    print("\n");

    double value = (double)seed / 1000.0 + 2.0;
    print("sqrt(");
    print_double(value, 3);
    print("): newton ");
    print_double(newton_sqrt(value), 6);
    print(", sqrtsd ");
    print_double(hardware_sqrt(value), 6);
    print("\n");

    double t = (double)(seed % 629) / 100.0 - 3.14;
    print("sin_taylor(");
    print_double(t, 2);
    print(") = ");
    print_double(sin_taylor(t), 6);
    print("\n");

    float f = (float)(int32_t)(seed % 2001 - 1000) / 8.0f;
    print("convert ");
    print_double(f, 3);
    print(": truncate ");
    print_int((int32_t)f);
    print(", round ");
    print_int(_mm_cvtss_si32(_mm_set_ss(f)));
    print("\n");

    print("byte_sum_sse2: ");
    print_uint(byte_sum_sse2(seed));
    print("\n");

    double specials[5] =
    {
        from_bits(0x7FF8000000000000ull),
        from_bits(0x7FF0000000000000ull),
        from_bits(0x0000000000000001ull),
        value - value,
        value,
    };
    print("classify:");
    for (int i = 0; i < 5; i++)
    {
        print(" ");
        print(classify(specials[i]));
    }
    print("\n");

    ExitProcess(0);
}
