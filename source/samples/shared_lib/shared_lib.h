#pragma once

#include <stddef.h>
#include <stdint.h>

#define NOINLINE __declspec(noinline)

size_t str_len(const char* text);
size_t wcs_len(const wchar_t* text);
int str_eq(const char* a, const char* b);
int str_cmp(const char* a, const char* b);
int mem_eq(const void* a, const void* b, size_t length);

void print(const char* text);

/* Writes UTF-16 to a console, or UTF-8 to a file or a pipe. */
void print_w(const wchar_t* text);

void print_uint(uint64_t value);
void print_int(int64_t value);

/* Rounds to `decimals` digits (0 to 6). Shows "overflow" for absolute values of 1e12 or more. */
void print_double(double value, int decimals);

/* Writes "0x" and `digits` hexadecimal digits (1 to 16), with leading zeros. */
void print_hex(uint64_t value, int digits);

/* Writes each byte as two lowercase hexadecimal digits, with no prefix and no spaces. */
void print_bytes(const uint8_t* data, size_t length);

/*
 * Divides the command line into arguments, the same as argv. Double quotes keep spaces in one argument.
 * The strings use static memory. Returns the number of arguments, max_args or less.
 */
int get_args(const char** argv, int max_args);

/* Reads a decimal number, or a hexadecimal number with "0x". Returns 0 if the text is not valid or too large. */
int parse_u32(const char* text, uint32_t* out);

/* Encrypts one character at compile time, for stack strings. Decrypt with xor_buffer and XOR_KEY. */
#define XOR_KEY 0x5Au
#define XC(c) ((char)((c) ^ XOR_KEY))

/* Not inline, so that the compiler cannot decrypt the data at compile time. */
void xor_buffer(char* data, size_t length, uint8_t key);
