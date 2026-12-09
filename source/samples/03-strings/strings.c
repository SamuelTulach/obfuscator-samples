#include <Windows.h>
#include "shared_lib.h"

static const char* const colors[] =
{
    "red",
    "green",
    "blue",
    "yellow",
};

static const wchar_t* const planets[] =
{
    L"Mercury",
    L"Venus",
    L"Earth",
    L"Mars",
};

NOINLINE int check_password(const char* input)
{
    return str_eq(input, "s3cr3t_p4ss");
}

NOINLINE const char* pick_color(size_t index)
{
    return colors[index % 4];
}

NOINLINE const wchar_t* pick_planet(size_t index)
{
    return planets[index % 4];
}

NOINLINE uint32_t fnv1a(const char* text)
{
    uint32_t hash = 0x811C9DC5u;
    for (; *text != '\0'; text++)
    {
        hash ^= (uint8_t)*text;
        hash *= 0x01000193u;
    }
    return hash;
}

NOINLINE uint32_t fnv1a_w(const wchar_t* text)
{
    uint32_t hash = 0x811C9DC5u;
    for (; *text != L'\0'; text++)
    {
        hash ^= (uint16_t)*text;
        hash *= 0x01000193u;
    }
    return hash;
}

NOINLINE int resolve_api(void)
{
    HMODULE module = GetModuleHandleW(L"kernel32.dll");
    if (module == NULL)
        return 0;
    return GetProcAddress(module, "GetTickCount") != NULL;
}

NOINLINE void print_stack_string(void)
{
    char text[] =
    {
        XC('s'), XC('t'), XC('a'), XC('c'), XC('k'), XC(':'), XC(' '),
        XC('d'), XC('e'), XC('c'), XC('r'), XC('y'), XC('p'), XC('t'), XC('e'), XC('d'), XC(' '),
        XC('o'), XC('n'), XC(' '), XC('u'), XC('s'), XC('e'), XC('\n'), XC('\0'),
    };

    xor_buffer(text, sizeof(text), XOR_KEY);
    print(text);
    SecureZeroMemory(text, sizeof(text));
}

void entry(void)
{
    const char* argv[2];
    int argc = get_args(argv, 2);

    if (argc != 2)
    {
        print("usage: 03-strings <password>\n");
        ExitProcess(1);
    }

    const char* password = argv[1];
    size_t length = str_len(password);

    print("narrow: The quick brown fox jumps over the lazy dog\n");
    print_w(L"wide: Pack my box with five dozen liquor jugs\n");
    print_w(L"wide non-ASCII: caf\u00E9, \u00FCber, na\u00EFve\n");

    print("password: ");
    print(check_password(password) ? "accepted\n" : "rejected\n");

    print("color: ");
    print(pick_color(length));
    print("\n");

    print_w(L"planet: ");
    print_w(pick_planet(length));
    print_w(L"\n");

    print("fnv1a(\"kernel32.dll\") = ");
    print_hex(fnv1a("kernel32.dll"), 8);
    print("\n");

    print("fnv1a_w(L\"ntdll.dll\") = ");
    print_hex(fnv1a_w(L"ntdll.dll"), 8);
    print("\n");

    print("resolve GetTickCount: ");
    print(resolve_api() ? "found\n" : "not found\n");

    print_stack_string();

    ExitProcess(0);
}
