es3n1n/obfuscator
https://github.com/es3n1n/obfuscator

Folders are <commit>/.

Only the functions below are obfuscated, the rest stays native. All transforms use chance 100, other options are
default. Each function lists the transforms it still works with, in the order they were applied:
    S   Substitution
    C   ConstantCrypt
    B   BogusControlFlow
    D   DecompBreak

Built with a local patch for these bugs:
    - pe.cpp: fails on ABSOLUTE (padding) base relocations
    - common.hpp: crashes when it copies a basic block without a branch target
    - constant_crypt.hpp: replaces immediates in instructions that have no register form
    - obfuscator.cpp: writes wrong base relocation types for the new code
    - opaque_predicates.hpp: reads [rsp+0..0x250], which can go past the top of the stack (now [rsp+0..4])
    - entry.cpp: catches std::exception by value

Selected functions
------------------
00-hello_world
    (no build: the obfuscator fails on entry)

01-arithmetic
    op_sub (CBD), op_mul (SCBD), op_xor (SCBD), op_and (CBD), op_or (SCBD), op_not (SCBD), op_neg (SCBD),
    op_shl (SCBD), op_shr (SCBD), op_mixed (DB), op_xorshift (DB)

02-constants
    is_magic (SCBD), is_in_range (SCBD), check_key (SCBD), classify (SCBD), scramble (SCBD), mix64 (SCBD),
    crc32 (DB), table_lookup (CBD)

03-strings
    check_password (SCBD), pick_color (CBD), pick_planet (CBD), fnv1a (SCBD), fnv1a_w (SCBD), resolve_api (SCBD),
    print_stack_string (S)

04-if_else
    print_magnitude (SC), print_sign (SC)
    (no print_grade, print_char_class, print_parity: they break when protected)

05-loops
    print_fizzbuzz (DB), sum_primes (SCBD), collatz_steps (SCBD), digit_sum (DB), popcount (SCBD),
    sum_of_squares (SCBD), count_pairs (DB)

06-switch
    print_day_name (S), apply_op (DB), op_name (SCBD)
    (no month_days: it breaks when protected)

07-recursion
    factorial (SCBD), fibonacci (SCBD), ackermann (SB), is_even (SCBD), is_odd (SCBD), power (SCBD), hanoi (SCBD)

08-crackme
    hex_digit (SCBD), parse_serial (SB), name_hash (SCBD), mix (SCBD), checksum (DB), expected_serial (SB),
    check_license (SCBD)

09-function_pointers
    op_rotate (SCBD), op_blend (SCBD), op_scale (SCBD), op_fold (SCBD), select_op (CBD), reduce (SCBD),
    for_each (SCBD), parity_machine (SCBD)

10-structs
    make_records (S), quarter_totals (SCBD)
    (no sort, search: they break when protected)

11-float_simd
    matmul_scalar (SC), matmul_sse (SCBD), matmul_double_scalar (SC), matmul_avx (S), avx_supported (SCBD),
    dot_sse (SB), newton_sqrt (SC), hardware_sqrt (SCBD), sin_taylor (S), byte_sum_sse2 (BD), classify (SC)
    (no make_inputs: the obfuscator fails on it)

12-big_function
    big_function (DB)

13-tls
    tls_callback (B), worker (C), next_id (SCBD)

14-imports
    build_content (DB), file_round_trip (SCBD), read_registry (SCBD), dynamic_crc32 (SCBD), dynamic_lower (SCBD)

15-seh
    finally_and_leave (SCBD)
    (no access_violation, divide_by_zero, raise_deep, nested_handlers, continue_execution: they break when
    protected)

16-cpp_classes
    make_shape (S), main (S), Circle::area (SCBD), Circle::perimeter (SC), Rectangle::area (SB),
    Rectangle::perimeter (SCBD), Triangle::perimeter (SCBD), Label::area (SCBD), Label::perimeter (SCBD),
    Diamond::value (SCBD), Diamond::extra (SB)
    (no Triangle::area: the obfuscator fails on it)

17-cpp_stl
    join (S)
    (no make_values, parse_with_guards, guard::guard, guard::~guard: the obfuscator fails on them)
    (no join_numbers<unsigned int>: it breaks when protected)

18-threads
    worker (DB), producer (DB), consumer (SCBD)

19-hashes
    crc32 (SCBD), crc32c_software (SCBD), crc32c_hardware (D), sha256_compress (D), sha256_update (C),
    sha256_final (B), hmac_sha256 (SBD)

20-cipher
    aes128_encrypt_block (SB), aes128_decrypt_block (S), aes128_cbc_encrypt (DB), aes128_cbc_decrypt (B),
    chacha20_block (DB), chacha20_xor (DB)
    (no aes128_expand_key: it breaks when protected)

21-compression
    lzss_compress (DB), lzss_decompress (C), huffman_compress (DB)
    (no huffman_code_lengths, huffman_decompress: the obfuscator fails on them)

22-interpreter
    assemble (C), bf_run (S)
    (no vm_run: it breaks when protected)

23-json
    collect_stats (S)
    (no json_parser::parse_value, json_parser::parse_object, json_parser::parse_array, json_parser::parse_string,
    json_parser::parse_number, json_parser::append_utf8, write_string, query, parse_ini: the obfuscator fails on
    them)

24-snake
    game_reset (SB), reachable_cells (SBD), choose_direction (C)
    (no game_step: it breaks when protected)

25-http_client
    open_request (SCBD), send_and_receive (DB), query_text (SCBD), read_body (DB), run_async (SCBD),
    async_callback (SC)
    (no parse_page, handle_client: they break when protected)

26-sqlite3
    keywordCode (DB), sqlite3AtoF (S), sqlite3Atoi64 (S), sqlite3GetVarint (SCBD), patternCompare (S),
    replaceFunc (SBD), KeccakF1600Step (SCBD)
    (no sqlite3GetToken, sqlite3PutVarint, substrFunc: the obfuscator fails on them)
