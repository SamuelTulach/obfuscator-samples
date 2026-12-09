Enigma Protector
https://enigmaprotector.com/

Since Enigma Protector generates a new VM on every run, each sample has -A, -B, -C suffix. It is the same sample and same settings, just re-run.

Folders are <version>/<scope>/:
    selected/   only the functions below, the rest stays native

All functions use the RISC VM with default settings.
All other options are off. Enigma always compresses the non-code sections.
<heapType>SegmentHeap</heapType> is removed from the manifest, because the Enigma loader crashes with it.

Missing samples:
    13-tls          thread attach TLS callbacks are not called, also without virtualization

There are no full program builds, because they crash, Enigma runs out of memory or the VM is too slow.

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
    make_inputs, matmul_scalar, matmul_sse, matmul_double_scalar, matmul_avx, avx_supported, dot_sse, newton_sqrt,
    hardware_sqrt, sin_taylor, byte_sum_sse2, classify

12-big_function
    big_function

14-imports
    build_content, file_round_trip, read_registry, dynamic_crc32, dynamic_lower

15-seh
    finally_and_leave
    (no access_violation, divide_by_zero, raise_deep, nested_handlers, continue_execution: they break exception
    handling)

16-cpp_classes
    make_shape, main, Circle::area, Circle::perimeter, Rectangle::area, Rectangle::perimeter, Triangle::area,
    Triangle::perimeter, Label::area, Label::perimeter, Diamond::value, Diamond::extra

17-cpp_stl
    make_values, join, join_numbers<unsigned int>, guard::guard, guard::~guard
    (no parse_with_guards: it breaks exception handling)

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
    assemble, bf_run
    (no vm_run: it crashes)

23-json
    json_parser::append_utf8, write_string, collect_stats, query, parse_ini
    (no json_parser::parse_value, json_parser::parse_object, json_parser::parse_array, json_parser::parse_string,
    json_parser::parse_number: they break exception handling)

24-snake
    game_reset, game_step, reachable_cells, choose_direction

25-http_client
    open_request, send_and_receive, query_text, read_body, parse_page, run_async, async_callback, handle_client

26-sqlite3
    sqlite3GetToken, keywordCode, sqlite3AtoF, sqlite3Atoi64, sqlite3GetVarint, sqlite3PutVarint, patternCompare,
    substrFunc, replaceFunc, KeccakF1600Step
