binprotect
https://github.com/noahware/binprotect

Folders are <commit>/<scope>/:
    full/       all functions
    selected/   only the functions below get the passes, the rest is only rewritten

Default passes: opaque predicates, linear substitution, 2 MBA passes, virtualization and control flow flattening.
binprotect rewrites the whole binary in both modes.

Missing samples:
    15-seh          crashes in the CRT startup, also without passes
    16-cpp_classes, 17-cpp_stl
                    invalid PE, binprotect cannot widen a branch
    23-json         wrong output, also without passes
    25-http_client  crashes or wrong output
    26-sqlite3      binprotect crashes

Built with a local patch:
    - --funcs <file> to select functions by name or RVA
    - functions are also read from the pdb module streams, so static functions can be selected
    - functions with chained unwind info do not get the rbp pop on their exit blocks
    - lea r11, [rsp+frame] gets the frame pointer offset added to it
    - tables addressed as image base + RVA (jump tables and other data) are not relocated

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

13-tls
    tls_callback, worker, next_id

14-imports
    build_content, file_round_trip, read_registry, dynamic_crc32, dynamic_lower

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

24-snake
    game_reset, game_step, reachable_cells, choose_direction
