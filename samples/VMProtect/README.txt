VMProtect
https://vmpsoft.com/

Since VMProtect is non deterministic and produces different builds on every run, each sample has -A, -B, -C suffix. It is the same sample and same settings, just re-run.

Folders are <version>/<scope>/:
    full/       all functions, including entry point and CRT, except the ones excluded below
    selected/   only the functions below, the rest stays native

All functions use the Ultra compilation type (mutation + virtualization).
All other options (packing, import protection, anti-debug, etc.) are off.

Selected functions
------------------
00-hello_world
    entry

01-arithmetic
    op_sub, op_mul, op_xor, op_and, op_or, op_not, op_neg, op_shl, op_shr, op_mixed, op_xorshift
    (no op_add: it compiles to 4 bytes, and VMProtect needs 5 bytes for the jump it writes at the function start)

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
    make_inputs, matmul_scalar, matmul_sse, matmul_double_scalar, matmul_avx, avx_supported, dot_sse,
    newton_sqrt, hardware_sqrt, sin_taylor, byte_sum_sse2, classify

12-big_function
    big_function

13-tls
    tls_callback, worker, next_id

14-imports
    build_content, file_round_trip, read_registry, dynamic_crc32, dynamic_lower

15-seh
    access_violation, divide_by_zero, raise_deep, nested_handlers, continue_execution, finally_and_leave

16-cpp_classes
    make_shape, main, Circle::area, Circle::perimeter, Rectangle::area, Rectangle::perimeter,
    Triangle::area, Triangle::perimeter, Label::area, Label::perimeter, Diamond::value, Diamond::extra

17-cpp_stl
    make_values, parse_with_guards, join, join_numbers<unsigned int>, guard::guard, guard::~guard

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
    json_parser::parse_value, json_parser::parse_object, json_parser::parse_array, json_parser::parse_string,
    json_parser::parse_number, json_parser::append_utf8, write_string, collect_stats, query, parse_ini

24-snake
    game_reset, game_step, reachable_cells, choose_direction

25-http_client
    open_request, send_and_receive, query_text, read_body, parse_page, run_async, async_callback, handle_client

26-sqlite3
    sqlite3GetToken, keywordCode, sqlite3AtoF, sqlite3Atoi64, sqlite3GetVarint, sqlite3PutVarint, patternCompare,
    substrFunc, replaceFunc, KeccakF1600Step

Excluded from full, 3.7.2
-------------------------
VMProtect 3.7.2 cannot compile these functions of the static CRT (and of the vendored SQLite in 26-sqlite3):
SSE4.1, FMA and BMI2 code paths, jumps into the start of another function and jumps into an instruction.
Functions smaller than 5 bytes are also left out (see op_add above).
The exception handlers that the exception directory points to (__C_specific_handler, __CxxFrameHandler4,
__GSHandlerCheck and similar) are also left out. When they are protected, VMProtect points the exception
directory entries of the protected code to invalid addresses, and the first exception crashes the program.

15-seh
    __vcrt_freefls, ceil, ceil_sse41, log10,
    __C_specific_handler, __C_specific_handler_noexcept, __CxxFrameHandler3, __GSHandlerCheck, __GSHandlerCheck_EH,
    __GSHandlerCheck_SEH

16-cpp_classes
    __vcrt_freefls, ceil, ceil_sse41, log10, __GSHandlerCheckCommon,
    __C_specific_handler, __C_specific_handler_noexcept, __CxxFrameHandler3, __CxxFrameHandler4, __GSHandlerCheck,
    __GSHandlerCheck_EH, __GSHandlerCheck_SEH

17-cpp_stl
    std::_Lockit::~_Lockit, __vcrt_freefls, std::basic_filebuf<char,std::char_traits<char> >::_Lock,
    std::basic_filebuf<char,std::char_traits<char> >::_Unlock, ceil, ceil_sse41, log10,
    __C_specific_handler, __C_specific_handler_noexcept, __CxxFrameHandler3, __CxxFrameHandler4, __GSHandlerCheck,
    __GSHandlerCheck_EH, __GSHandlerCheck_EH4, __GSHandlerCheck_SEH

23-json
    __vcrt_freefls, ceil, ceil_sse41, log10,
    __C_specific_handler, __C_specific_handler_noexcept, __CxxFrameHandler3, __CxxFrameHandler4, __GSHandlerCheck,
    __GSHandlerCheck_EH, __GSHandlerCheck_EH4, __GSHandlerCheck_SEH

26-sqlite3
    sqlite3DbMallocRaw, pcacheFetchFinishWithInit, __vcrt_freefls, sin, cos, fmod, tan, exp, atan_fma,
    __remainder_piby2_fma3, __remainder_piby2_fma3_bdl, sinh_fma, asin_fma, acos_fma, floor_sse41, ceil_sse41,
    trunc_sse41, atan2_fma, log, tanh_fma, pow_fma, cosh_fma, log10, sqlite3_incomplete, jsonUnescapeOneChar,
    __GSHandlerCheckCommon,
    __C_specific_handler, __C_specific_handler_noexcept, __CxxFrameHandler3, __GSHandlerCheck, __GSHandlerCheck_EH,
    __GSHandlerCheck_SEH_noexcept

Excluded from full, 3.12.0
--------------------------
VMProtect 3.12.0 compiles the SSE4.1, FMA and BMI2 code paths, but it still cannot compile jumps into the start of
another function and jumps into an instruction. Functions smaller than 5 bytes are also left out.
The exception handler bug of 3.7.2 is still there, so the exception handlers are also left out.

15-seh
    __vcrt_freefls, ceil,
    __C_specific_handler, __C_specific_handler_noexcept, __CxxFrameHandler3, __GSHandlerCheck, __GSHandlerCheck_EH,
    __GSHandlerCheck_SEH

16-cpp_classes
    __vcrt_freefls, ceil, __GSHandlerCheckCommon,
    __C_specific_handler, __C_specific_handler_noexcept, __CxxFrameHandler3, __CxxFrameHandler4, __GSHandlerCheck,
    __GSHandlerCheck_EH, __GSHandlerCheck_SEH

17-cpp_stl
    std::_Lockit::~_Lockit, __vcrt_freefls, std::basic_filebuf<char,std::char_traits<char> >::_Lock,
    std::basic_filebuf<char,std::char_traits<char> >::_Unlock, ceil,
    __C_specific_handler, __C_specific_handler_noexcept, __CxxFrameHandler3, __CxxFrameHandler4, __GSHandlerCheck,
    __GSHandlerCheck_EH, __GSHandlerCheck_EH4, __GSHandlerCheck_SEH

23-json
    __vcrt_freefls, ceil,
    __C_specific_handler, __C_specific_handler_noexcept, __CxxFrameHandler3, __CxxFrameHandler4, __GSHandlerCheck,
    __GSHandlerCheck_EH, __GSHandlerCheck_EH4, __GSHandlerCheck_SEH

26-sqlite3
    sqlite3DbMallocRaw, pcacheFetchFinishWithInit, __vcrt_freefls, sqlite3_incomplete, jsonUnescapeOneChar,
    __GSHandlerCheckCommon,
    __C_specific_handler, __C_specific_handler_noexcept, __CxxFrameHandler3, __GSHandlerCheck, __GSHandlerCheck_EH,
    __GSHandlerCheck_SEH_noexcept
