Perses
https://github.com/mike1k/perses

Folders are <commit>/<scope>/:
    full/       all functions, except the ones excluded below
    selected/   only the functions below, the rest stays native

Built with --rets: calls and jumps go through random ret instructions in .text.
Function ranges come from the pdb and stop before the switch jump tables that MSVC puts after the code.
Perses needs at least 14 bytes for its jump to the new code, so smaller functions stay native.

Built with a local patch:
    - pepp: sizeof without parentheses, which current MSVC does not compile
    - x86util.hpp: throws on registers that are not in its table
    - mutationlight.cpp:
        - uses the default image base for call and jmp targets in exes, which breaks with ASLR
        - call [rip+x] overwrites rax, which the CFG dispatch call uses
        - mov, push, add and xor mutations change flags that later instructions read
        - reads the size of a jump table from an unrelated or sign-extended cmp, so some entries still point to the
          old code
        - breaks a jump table load when the destination register is also the base or index
        - wrong range check for jumps that leave the function
        - add and xor with a 64-bit register and a negative immediate
        - an instruction it cannot mutate stops the tool, instead of being copied as is
    - x86application.cpp: reads past the end of the file when it looks for jump tables, and writes jump table entries
      it did not find in the code

Full exclusions
---------------
These break exception handling, because Perses writes no unwind data for the moved code.

15-seh
    access_violation, divide_by_zero, raise_deep, nested_handlers, continue_execution, __C_specific_handler

17-cpp_stl
    parse_with_guards, main, std::vector<unsigned int,std::allocator<unsigned int> >::at,
    __FrameHandler4::UnwindNestedFrames, __CxxFrameHandler4, _CxxThrowException, __C_specific_handler,
    FindHandler<__FrameHandler4>, __InternalCxxFrameHandler<__FrameHandler4>,
    __InternalCxxFrameHandlerWrapper<__FrameHandler4>, __FrameHandler4::CxxCallCatchBlock,
    _CallSettingFrame_LookupContinuationIndex

23-json
    json_parser::fail, json_parser::parse_value, json_parser::parse_object, json_parser::parse_array,
    json_parser::parse_string, json_parser::parse_number, main, __FrameHandler4::UnwindNestedFrames,
    __CxxFrameHandler4, _CxxThrowException, FindHandler<__FrameHandler4>,
    __InternalCxxFrameHandler<__FrameHandler4>, __InternalCxxFrameHandlerWrapper<__FrameHandler4>

Selected functions
------------------
00-hello_world
    entry

01-arithmetic
    op_mixed, op_xorshift
    (no op_sub, op_mul, op_xor, op_and, op_or, op_not, op_neg, op_shl, op_shr: under 14 bytes)

02-constants
    is_in_range, check_key, classify, scramble, mix64, crc32, table_lookup
    (no is_magic: under 14 bytes)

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
    op_fold, select_op, reduce, for_each, parity_machine
    (no op_rotate, op_blend, op_scale: under 14 bytes)

10-structs
    make_records, sort, search, quarter_totals

11-float_simd
    make_inputs, matmul_scalar, matmul_sse, matmul_double_scalar, matmul_avx, avx_supported, dot_sse, newton_sqrt,
    sin_taylor, byte_sum_sse2, classify
    (no hardware_sqrt: under 14 bytes)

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
    make_shape, main, Circle::area, Circle::perimeter, Rectangle::perimeter, Triangle::area, Triangle::perimeter,
    Label::area, Label::perimeter, Diamond::value, Diamond::extra
    (no Rectangle::area: under 14 bytes)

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
    assemble, vm_run, bf_run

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
