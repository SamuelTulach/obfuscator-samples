Alcatraz
https://github.com/weak1337/Alcatraz

Folders are <commit>/<scope>/:
    full/       all functions, except the ones excluded below, and entry point obfuscation
    selected/   only the functions below, the rest stays native

All passes are on: control flow flattening, mov obfuscation, add mutation, lea obfuscation and anti disassembly.
Alcatraz skips functions under 5 bytes and functions with switch jump tables.

Built with a local patch:
    - main.cpp: command line front end to pick the functions (instead of the GUI), and a bigger section for the new
      code (the fixed 10 MB is too small for 26-sqlite3)
    - pdbparser.cpp: crashes when the pdb path in the exe is on a drive that does not exist
    - cfflattener.cpp: corrupts the stack when the first block of a function is a single instruction
    - obfuscator.cpp: skips every function that uses the image base, not only the ones with jump tables

Full exclusions
---------------
These break exception handling, because Alcatraz writes no unwind data for the moved code.

15-seh
    nested_handlers, __C_specific_handler, continue_execution, divide_by_zero, access_violation, raise_deep

17-cpp_stl
    __InternalCxxFrameHandler<__FrameHandler4>, std::vector<unsigned int,std::allocator<unsigned int> >::at, main,
    __C_specific_handler, FindHandler<__FrameHandler4>, __CxxFrameHandler4, _CxxThrowException, std::_Xout_of_range,
    parse_with_guards, __FrameHandler4::UnwindNestedFrames, _CallSettingFrame_LookupContinuationIndex,
    __FrameHandler4::CxxCallCatchBlock

23-json
    __InternalCxxFrameHandler<__FrameHandler4>, main, FindHandler<__FrameHandler4>, json_parser::parse_number,
    json_parser::parse_object, __CxxFrameHandler4, json_parser::fail, json_parser::parse_array, _CxxThrowException,
    __FrameHandler4::UnwindNestedFrames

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
    (no print_day_name, month_days, apply_op, op_name: they use switch jump tables, and Alcatraz skips them)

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
    assemble
    (no vm_run, bf_run: they use switch jump tables, and Alcatraz skips them)

23-json
    json_parser::append_utf8, write_string, collect_stats, query, parse_ini
    (no json_parser::parse_value, json_parser::parse_string: they use switch jump tables, and Alcatraz skips them)
    (no json_parser::parse_object, json_parser::parse_array, json_parser::parse_number: they break exception
    handling)

24-snake
    game_reset, game_step, reachable_cells, choose_direction

25-http_client
    open_request, send_and_receive, query_text, read_body, parse_page, run_async, async_callback, handle_client

26-sqlite3
    keywordCode, sqlite3AtoF, sqlite3Atoi64, sqlite3GetVarint, sqlite3PutVarint, patternCompare, substrFunc,
    replaceFunc, KeccakF1600Step
    (no sqlite3GetToken: it uses a switch jump table, and Alcatraz skips it)
