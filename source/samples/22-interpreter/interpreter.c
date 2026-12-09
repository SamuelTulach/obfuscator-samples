#include <Windows.h>
#include "shared_lib.h"

#define MAX_N 10000u

#define CODE_SIZE 1024
#define MAX_LABELS 32
#define MAX_FIXUPS 64
#define NAME_SIZE 16
#define STACK_SIZE 256
#define MAX_FRAMES 64
#define LOCALS 8
#define MAX_STEPS 100000000ull

#define BF_PROGRAM_SIZE 1024
#define BF_TAPE_SIZE 30000
#define BF_OUTPUT_SIZE 256

typedef enum
{
    OP_HALT,
    OP_PUSH,
    OP_LOAD,
    OP_STORE,
    OP_ADD,
    OP_SUB,
    OP_MUL,
    OP_DIV,
    OP_MOD,
    OP_LT,
    OP_LE,
    OP_EQ,
    OP_DUP,
    OP_DROP,
    OP_SWAP,
    OP_JMP,
    OP_JZ,
    OP_JNZ,
    OP_CALL,
    OP_RET
} opcode;

typedef enum
{
    ARG_NONE,
    ARG_IMM32,
    ARG_LOCAL,
    ARG_LABEL,
    ARG_CALL
} operand_kind;

typedef struct
{
    const char* name;
    uint8_t op;
    uint8_t kind;
} mnemonic;

typedef struct
{
    char name[NAME_SIZE];
    uint32_t address;
} label;

typedef struct
{
    char name[NAME_SIZE];
    uint32_t at;
    int line;
} fixup;

typedef struct
{
    uint8_t code[CODE_SIZE];
    uint32_t size;
    label labels[MAX_LABELS];
    int label_count;
    fixup fixups[MAX_FIXUPS];
    int fixup_count;
    int error_line;
} assembler;

typedef enum
{
    VM_OK,
    VM_BAD_OPCODE,
    VM_BAD_ADDRESS,
    VM_STACK,
    VM_DIVIDE,
    VM_STEPS
} vm_status;

typedef struct
{
    uint32_t return_pc;
    int32_t locals[LOCALS];
} frame;

static const mnemonic mnemonics[] = {
    { "halt", OP_HALT, ARG_NONE },   { "push", OP_PUSH, ARG_IMM32 }, { "load", OP_LOAD, ARG_LOCAL },
    { "store", OP_STORE, ARG_LOCAL }, { "add", OP_ADD, ARG_NONE },    { "sub", OP_SUB, ARG_NONE },
    { "mul", OP_MUL, ARG_NONE },     { "div", OP_DIV, ARG_NONE },    { "mod", OP_MOD, ARG_NONE },
    { "lt", OP_LT, ARG_NONE },       { "le", OP_LE, ARG_NONE },      { "eq", OP_EQ, ARG_NONE },
    { "dup", OP_DUP, ARG_NONE },     { "drop", OP_DROP, ARG_NONE },  { "swap", OP_SWAP, ARG_NONE },
    { "jmp", OP_JMP, ARG_LABEL },    { "jz", OP_JZ, ARG_LABEL },     { "jnz", OP_JNZ, ARG_LABEL },
    { "call", OP_CALL, ARG_CALL },   { "ret", OP_RET, ARG_NONE }
};

static const char fibonacci_source[] =
    "        push 0\n"
    "        store 1         ; a\n"
    "        push 1\n"
    "        store 2         ; b\n"
    "loop:   load 0\n"
    "        jz done\n"
    "        load 1\n"
    "        load 2\n"
    "        dup\n"
    "        store 1\n"
    "        add\n"
    "        store 2\n"
    "        load 0\n"
    "        push 1\n"
    "        sub\n"
    "        store 0\n"
    "        jmp loop\n"
    "done:   load 1\n"
    "        ret\n";

static const char factorial_source[] =
    "fact:   load 0\n"
    "        push 2\n"
    "        lt\n"
    "        jz recurse\n"
    "        push 1\n"
    "        ret\n"
    "recurse:\n"
    "        load 0\n"
    "        load 0\n"
    "        push 1\n"
    "        sub\n"
    "        call fact 1\n"
    "        mul\n"
    "        ret\n";

static const char primes_source[] =
    "        push 0\n"
    "        store 1         ; count\n"
    "        push 2\n"
    "        store 2         ; i\n"
    "outer:  load 2\n"
    "        load 0\n"
    "        le\n"
    "        jz done\n"
    "        push 2\n"
    "        store 3         ; divisor\n"
    "inner:  load 3\n"
    "        dup\n"
    "        mul\n"
    "        load 2\n"
    "        le\n"
    "        jz prime\n"
    "        load 2\n"
    "        load 3\n"
    "        mod\n"
    "        jz next\n"
    "        load 3\n"
    "        push 1\n"
    "        add\n"
    "        store 3\n"
    "        jmp inner\n"
    "prime:  load 1\n"
    "        push 1\n"
    "        add\n"
    "        store 1\n"
    "next:   load 2\n"
    "        push 1\n"
    "        add\n"
    "        store 2\n"
    "        jmp outer\n"
    "done:   load 1\n"
    "        ret\n";

static const char gcd_source[] =
    "gcd:    load 1\n"
    "        jz base\n"
    "        load 1\n"
    "        load 0\n"
    "        load 1\n"
    "        mod\n"
    "        call gcd 2\n"
    "        ret\n"
    "base:   load 0\n"
    "        ret\n";

static const char bf_hello[] =
    "++++++++[>++++[>++>+++>+++>+<<<<-]>+>+>->>+[<]<-]>>.>---.+++++++..+++.>>.<-.<.+++.------.--------.>>+.>++.";
static const char bf_square[] = ",[->+>+<<]>>[-<<+>>]<[-<[->>+>+<<<]>>[-<<+>>]<]>>.";
static const char bf_reverse[] = ">,[>,]<[.<]";

static int is_space(char c)
{
    return c == ' ' || c == '\t';
}

static int is_word(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
}

/* Reads one word. Stops at the end of the line and at a comment. */
static size_t read_word(const char** cursor, char* out)
{
    const char* p = *cursor;
    while (is_space(*p))
        p++;
    size_t length = 0;
    while (is_word(p[length]) && length < NAME_SIZE - 1)
    {
        out[length] = p[length];
        length++;
    }
    out[length] = '\0';
    *cursor = p + length;
    return length;
}

static int parse_int(const char* text, int32_t* out)
{
    int negative = text[0] == '-';
    uint32_t value;
    if (!parse_u32(text + negative, &value))
        return 0;
    *out = negative ? -(int32_t)value : (int32_t)value;
    return 1;
}

static int emit8(assembler* a, uint32_t value)
{
    if (a->size + 1 > CODE_SIZE)
        return 0;
    a->code[a->size++] = (uint8_t)value;
    return 1;
}

static int emit32(assembler* a, uint32_t value)
{
    for (int i = 0; i < 4; i++)
    {
        if (!emit8(a, value >> (i * 8)))
            return 0;
    }
    return 1;
}

static int find_label(const assembler* a, const char* name)
{
    for (int i = 0; i < a->label_count; i++)
    {
        if (str_eq(a->labels[i].name, name))
            return i;
    }
    return -1;
}

static void copy_name(char* destination, const char* source)
{
    size_t i = 0;
    for (; source[i] != '\0' && i < NAME_SIZE - 1; i++)
        destination[i] = source[i];
    destination[i] = '\0';
}

static int assemble_instruction(assembler* a, const char** cursor, const char* word, int line)
{
    const mnemonic* m = NULL;
    for (size_t i = 0; i < sizeof(mnemonics) / sizeof(mnemonics[0]); i++)
    {
        if (str_eq(mnemonics[i].name, word))
            m = &mnemonics[i];
    }
    if (m == NULL || !emit8(a, m->op))
        return 0;

    char operand[NAME_SIZE];
    int32_t value;
    switch (m->kind)
    {
    case ARG_NONE:
        return 1;
    case ARG_IMM32:
        return read_word(cursor, operand) != 0 && parse_int(operand, &value) && emit32(a, (uint32_t)value);
    case ARG_LOCAL:
        return read_word(cursor, operand) != 0 && parse_int(operand, &value) && value >= 0 && value < LOCALS &&
               emit8(a, (uint32_t)value);
    case ARG_LABEL:
    case ARG_CALL:
        if (read_word(cursor, operand) == 0 || a->fixup_count == MAX_FIXUPS)
            return 0;
        copy_name(a->fixups[a->fixup_count].name, operand);
        a->fixups[a->fixup_count].at = a->size;
        a->fixups[a->fixup_count].line = line;
        a->fixup_count++;
        if (!emit32(a, 0))
            return 0;
        if (m->kind == ARG_LABEL)
            return 1;
        return read_word(cursor, operand) != 0 && parse_int(operand, &value) && value >= 0 && value <= LOCALS &&
               emit8(a, (uint32_t)value);
    }
    return 0;
}

/* Returns 1 on success. On failure, error_line is the 1-based source line. */
NOINLINE int assemble(const char* source, assembler* a)
{
    a->size = 0;
    a->label_count = 0;
    a->fixup_count = 0;
    a->error_line = 0;

    const char* cursor = source;
    for (int line = 1; *cursor != '\0'; line++)
    {
        char word[NAME_SIZE];
        read_word(&cursor, word);
        if (*cursor == ':')
        {
            cursor++;
            if (word[0] == '\0' || find_label(a, word) >= 0 || a->label_count == MAX_LABELS)
            {
                a->error_line = line;
                return 0;
            }
            copy_name(a->labels[a->label_count].name, word);
            a->labels[a->label_count].address = a->size;
            a->label_count++;
            read_word(&cursor, word);
        }

        if (word[0] != '\0' && !assemble_instruction(a, &cursor, word, line))
        {
            a->error_line = line;
            return 0;
        }

        while (is_space(*cursor))
            cursor++;
        if (*cursor == ';')
        {
            while (*cursor != '\0' && *cursor != '\n')
                cursor++;
        }
        if (*cursor == '\n')
            cursor++;
        else if (*cursor != '\0')
        {
            a->error_line = line;
            return 0;
        }
    }

    for (int i = 0; i < a->fixup_count; i++)
    {
        int index = find_label(a, a->fixups[i].name);
        if (index < 0)
        {
            a->error_line = a->fixups[i].line;
            return 0;
        }
        uint32_t address = a->labels[index].address;
        for (int k = 0; k < 4; k++)
            a->code[a->fixups[i].at + k] = (uint8_t)(address >> (k * 8));
    }
    return 1;
}

static uint32_t read32(const uint8_t* p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

#define POP(v)                     \
    do                             \
    {                              \
        if (sp == 0)               \
            return VM_STACK;       \
        (v) = stack[--sp];         \
    } while (0)

#define PUSH(v)                    \
    do                             \
    {                              \
        if (sp == STACK_SIZE)      \
            return VM_STACK;       \
        stack[sp++] = (v);         \
    } while (0)

#define OPERAND(bytes)             \
    do                             \
    {                              \
        if (pc + (bytes) > size)   \
            return VM_BAD_ADDRESS; \
    } while (0)

/* Arithmetic uses 32-bit wraparound. Comparisons are signed. */
NOINLINE vm_status vm_run(const uint8_t* code, uint32_t size, const int32_t* args, int argc, int32_t* result, uint64_t* steps)
{
    static int32_t stack[STACK_SIZE];
    static frame frames[MAX_FRAMES];
    int sp = 0, fp = 0;
    uint32_t pc = 0;

    memset(&frames[0], 0, sizeof(frame));
    for (int i = 0; i < argc && i < LOCALS; i++)
        frames[0].locals[i] = args[i];
    *steps = 0;

    for (;;)
    {
        if (pc >= size)
            return VM_BAD_ADDRESS;
        if (++*steps > MAX_STEPS)
            return VM_STEPS;

        int32_t a, b;
        uint32_t target;
        uint8_t op = code[pc++];
        switch (op)
        {
        case OP_HALT:
            *result = sp > 0 ? stack[sp - 1] : 0;
            return VM_OK;
        case OP_PUSH:
            OPERAND(4);
            PUSH((int32_t)read32(code + pc));
            pc += 4;
            break;
        case OP_LOAD:
            OPERAND(1);
            if (code[pc] >= LOCALS)
                return VM_BAD_ADDRESS;
            PUSH(frames[fp].locals[code[pc++]]);
            break;
        case OP_STORE:
            OPERAND(1);
            if (code[pc] >= LOCALS)
                return VM_BAD_ADDRESS;
            POP(frames[fp].locals[code[pc++]]);
            break;
        case OP_ADD:
        case OP_SUB:
        case OP_MUL:
        case OP_DIV:
        case OP_MOD:
        case OP_LT:
        case OP_LE:
        case OP_EQ:
            POP(b);
            POP(a);
            if ((op == OP_DIV || op == OP_MOD) && (b == 0 || (a == INT32_MIN && b == -1)))
                return VM_DIVIDE;
            switch (op)
            {
            case OP_ADD: a = (int32_t)((uint32_t)a + (uint32_t)b); break;
            case OP_SUB: a = (int32_t)((uint32_t)a - (uint32_t)b); break;
            case OP_MUL: a = (int32_t)((uint32_t)a * (uint32_t)b); break;
            case OP_DIV: a = a / b; break;
            case OP_MOD: a = a % b; break;
            case OP_LT: a = a < b; break;
            case OP_LE: a = a <= b; break;
            default: a = a == b; break;
            }
            PUSH(a);
            break;
        case OP_DUP:
            POP(a);
            PUSH(a);
            PUSH(a);
            break;
        case OP_DROP:
            POP(a);
            break;
        case OP_SWAP:
            POP(b);
            POP(a);
            PUSH(b);
            PUSH(a);
            break;
        case OP_JMP:
        case OP_JZ:
        case OP_JNZ:
            OPERAND(4);
            target = read32(code + pc);
            pc += 4;
            if (op != OP_JMP)
            {
                POP(a);
                if ((a == 0) != (op == OP_JZ))
                    break;
            }
            pc = target;
            break;
        case OP_CALL:
            OPERAND(5);
            target = read32(code + pc);
            if (fp + 1 == MAX_FRAMES || code[pc + 4] > LOCALS)
                return VM_STACK;
            memset(&frames[fp + 1], 0, sizeof(frame));
            for (int i = code[pc + 4] - 1; i >= 0; i--)
                POP(frames[fp + 1].locals[i]);
            frames[fp + 1].return_pc = pc + 5;
            fp++;
            pc = target;
            break;
        case OP_RET:
            POP(a);
            if (fp == 0)
            {
                *result = a;
                return VM_OK;
            }
            pc = frames[fp--].return_pc;
            PUSH(a);
            break;
        default:
            return VM_BAD_OPCODE;
        }
    }
}

/* At the end of the input, ',' stores 0. Returns 0 for unbalanced brackets, a pointer outside the tape, or too much output. */
NOINLINE int bf_run(const char* program, const uint8_t* input, size_t input_length, uint8_t* output, size_t* output_length, uint64_t* steps)
{
    static uint16_t jump[BF_PROGRAM_SIZE];
    static uint16_t open[BF_PROGRAM_SIZE];
    static uint8_t tape[BF_TAPE_SIZE];

    size_t length = str_len(program);
    if (length > BF_PROGRAM_SIZE)
        return 0;
    size_t depth = 0;
    for (size_t i = 0; i < length; i++)
    {
        if (program[i] == '[')
            open[depth++] = (uint16_t)i;
        else if (program[i] == ']')
        {
            if (depth == 0)
                return 0;
            size_t start = open[--depth];
            jump[start] = (uint16_t)i;
            jump[i] = (uint16_t)start;
        }
    }
    if (depth != 0)
        return 0;

    memset(tape, 0, sizeof(tape));
    size_t pointer = 0, read = 0, written = 0;
    *steps = 0;
    for (size_t pc = 0; pc < length; pc++)
    {
        ++*steps;
        switch (program[pc])
        {
        case '>':
            if (++pointer == BF_TAPE_SIZE)
                return 0;
            break;
        case '<':
            if (pointer-- == 0)
                return 0;
            break;
        case '+':
            tape[pointer]++;
            break;
        case '-':
            tape[pointer]--;
            break;
        case '.':
            if (written == BF_OUTPUT_SIZE)
                return 0;
            output[written++] = tape[pointer];
            break;
        case ',':
            tape[pointer] = read < input_length ? input[read++] : 0;
            break;
        case '[':
            if (tape[pointer] == 0)
                pc = jump[pc];
            break;
        case ']':
            if (tape[pointer] != 0)
                pc = jump[pc];
            break;
        }
    }
    *output_length = written;
    return 1;
}

static size_t format_uint(uint32_t value, char* out)
{
    char digits[10];
    size_t count = 0;
    do
    {
        digits[count++] = (char)('0' + value % 10);
        value /= 10;
    } while (value != 0);
    for (size_t i = 0; i < count; i++)
        out[i] = digits[count - 1 - i];
    out[count] = '\0';
    return count;
}

static void run_program(const char* label, const char* source, const int32_t* args, int argc)
{
    static assembler a;
    int32_t result = 0;
    uint64_t steps = 0;

    print(label);
    if (!assemble(source, &a))
    {
        print("assemble error at line ");
        print_uint((uint64_t)a.error_line);
        print("\n");
        return;
    }
    vm_status status = vm_run(a.code, a.size, args, argc, &result, &steps);
    if (status != VM_OK)
    {
        print("vm error ");
        print_uint(status);
        print("\n");
        return;
    }
    print_uint((uint32_t)result);
    print(" (");
    print_uint(a.size);
    print(" bytes of bytecode, ");
    print_uint(steps);
    print(" instructions)\n");
}

static void run_bf(const char* label, const char* program, const uint8_t* input, size_t input_length, int as_number)
{
    static uint8_t output[BF_OUTPUT_SIZE + 1];
    size_t length = 0;
    uint64_t steps = 0;

    print(label);
    if (!bf_run(program, input, input_length, output, &length, &steps))
    {
        print("bf error\n");
        return;
    }
    if (as_number)
        print_uint(length > 0 ? output[0] : 0);
    else
    {
        while (length > 0 && output[length - 1] == '\n')
            length--;
        output[length] = '\0';
        print("\"");
        print((const char*)output);
        print("\"");
    }
    print(" (");
    print_uint(steps);
    print(" steps)\n");
}

void entry(void)
{
    const char* argv[2];
    int argc = get_args(argv, 2);

    uint32_t n = 0;
    if (argc != 2 || !parse_u32(argv[1], &n) || n > MAX_N)
    {
        print("usage: 22-interpreter <n>\n");
        print("  n: number from 0 to 10000, decimal or 0x-prefixed hex\n");
        ExitProcess(1);
    }

    int32_t args[2] = { (int32_t)n, 462 };
    run_program("vm fibonacci(n) mod 2^32: ", fibonacci_source, args, 1);
    int32_t reduced = (int32_t)(n % 13);
    run_program("vm factorial(n % 13):     ", factorial_source, &reduced, 1);
    run_program("vm primes up to n:        ", primes_source, args, 1);
    run_program("vm gcd(n, 462):           ", gcd_source, args, 2);
    run_program("vm bad source:            ", "push 1\nfoo 2\n", args, 0);
    run_program("vm divide by zero:        ", "push 1\npush 0\ndiv\nret\n", args, 0);

    run_bf("bf hello world:           ", bf_hello, NULL, 0, 0);
    uint8_t byte = (uint8_t)n;
    run_bf("bf (n & 255)^2 & 255:     ", bf_square, &byte, 1, 1);
    char digits[11];
    size_t count = format_uint(n, digits);
    run_bf("bf reverse digits of n:   ", bf_reverse, (const uint8_t*)digits, count, 0);

    ExitProcess(0);
}
