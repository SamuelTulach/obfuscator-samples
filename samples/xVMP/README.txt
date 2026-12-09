xVMP
https://github.com/GANGE666/xVMP (LLVM 8)

Folders are <commit>/<scope>/:
    full/       all functions of the sample source and shared_lib, except the ones excluded below
    selected/   only the functions below

Build: clang-cl /Od to bitcode, llvm-link, opt -lowerswitch -reg2mem -xVMP, opt -O2, clang-cl, MSVC link.exe.

Source changes:
    - 11-float_simd, 19-hashes: target("avx") and target("sse4.2") on the functions that use these intrinsics
    - shared_lib/memory.c is compiled with MSVC cl (clang makes __stosb a call to memset)
    - the no-CRT samples link chkstk.obj from libcmt.lib

Missing samples:
    15-seh          clang 8 does not catch hardware exceptions in __try
    16-cpp_classes, 17-cpp_stl, 23-json
                    clang 8 cannot compile the current MSVC C++ headers
    26-sqlite3      full only: build too slow

xVMP patch:
    - VM state moved from globals to the stack (recursion, callbacks and threads broke)
    - seeds from a hash of the function name instead of rand(), blocks with the same seed were left unencrypted
    - wrong getelementptr offsets, signed operations and sext in the interpreter
    - wrong i1 constants and global/function call arguments
    - call dispatcher keeps the calling convention, parameter attributes and target features
    - select, float arithmetic and atomics supported (float and atomics through small native functions)
    - -xvmp-all and -xvmp-funcs to select functions
    - reg2mem skips functions with exception handling (crash)
    - build fixes for current MSVC

Full exclusions
---------------
SIMD vector values and cpuid do not fit the 64-bit VM values.

11-float_simd
    matmul_sse, matmul_avx, avx_supported, dot_sse, hardware_sqrt, byte_sum_sse2, from_bits, entry

19-hashes
    has_sse42

Selected functions
------------------
00-hello_world
    entry

01-arithmetic
    op_sub, op_mul, op_xor, op_and, op_or, op_not, op_neg, op_shl, op_shr, op_mixed, op_xorshift

02-constants
    is_magic, is_in_range, check_key, classify, scramble, mix64, crc32, table_lookup

03-strings
    check_password, pick_color, pick_planet, fnv1a, fnv1a_w, resolve_api, print_stack_string

04-if_else
    print_magnitude, print_sign, print_grade, print_char_class, print_parity

05-loops
    print_fizzbuzz, sum_primes, collatz_steps, digit_sum, popcount, sum_of_squares, count_pairs

06-switch
    print_day_name, month_days, apply_op, op_name

07-recursion
    factorial, fibonacci, ackermann, is_even, is_odd, power, hanoi

08-crackme
    hex_digit, parse_serial, name_hash, mix, checksum, expected_serial, check_license

09-function_pointers
    op_rotate, op_blend, op_scale, op_fold, select_op, reduce, for_each, parity_machine

10-structs
    make_records, sort, search, quarter_totals

11-float_simd
    make_inputs, matmul_scalar, matmul_double_scalar, newton_sqrt, sin_taylor, classify
    (matmul_sse, matmul_avx, avx_supported, dot_sse, hardware_sqrt, byte_sum_sse2 not virtualized: SIMD)

12-big_function
    big_function

13-tls
    tls_callback, worker, next_id

14-imports
    build_content, file_round_trip, read_registry, dynamic_crc32, dynamic_lower

15-seh
    (no build: see above)

16-cpp_classes
    (no build: see above)

17-cpp_stl
    (no build: see above)

18-threads
    worker, producer, consumer

19-hashes
    crc32, crc32c_software, crc32c_hardware, sha256_compress, sha256_update, sha256_final, hmac_sha256

20-cipher
    aes128_expand_key, aes128_encrypt_block, aes128_decrypt_block, aes128_cbc_encrypt, aes128_cbc_decrypt,
    chacha20_block, chacha20_xor

21-compression
    lzss_compress, lzss_decompress, huffman_code_lengths, huffman_compress, huffman_decompress

22-interpreter
    assemble, vm_run, bf_run

23-json
    (no build: see above)

24-snake
    game_reset, game_step, reachable_cells, choose_direction

25-http_client
    open_request, send_and_receive, query_text, read_body, parse_page, run_async, async_callback, handle_client

26-sqlite3
    sqlite3GetToken, keywordCode, sqlite3AtoF, sqlite3Atoi64, sqlite3GetVarint, sqlite3PutVarint, patternCompare,
    substrFunc, replaceFunc, KeccakF1600Step
