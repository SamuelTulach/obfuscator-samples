#include <Windows.h>
#include <Shlwapi.h>
#include "shared_lib.h"

#define LINE_COUNT 8u

typedef ULONG (NTAPI *rtl_compute_crc32_fn)(ULONG initial, const void* data, ULONG length);
typedef LPSTR (WINAPI *char_lower_fn)(LPSTR text);

NOINLINE DWORD build_content(uint32_t x, char* buffer, DWORD size)
{
    DWORD used = 0;
    for (uint32_t i = 0; i < LINE_COUNT; i++)
    {
        char line[64];
        int length = wsprintfA(line, "Line %u: x=%u, x*i=0x%08X\r\n", i, x, x * i);
        if (length <= 0 || used + (DWORD)length > size)
            break;
        for (int c = 0; c < length; c++)
            buffer[used++] = line[c];
    }
    return used;
}

NOINLINE int file_round_trip(const char* data, DWORD length, char* readback, DWORD* read_length, const char** extension)
{
    char directory[MAX_PATH];
    static char path[MAX_PATH];

    if (GetTempPathA(MAX_PATH, directory) == 0 || GetTempFileNameA(directory, "smp", 0, path) == 0)
        return 0;
    *extension = PathFindExtensionA(path);

    HANDLE file = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return 0;

    DWORD written = 0;
    int ok = WriteFile(file, data, length, &written, NULL) && written == length;
    ok = ok && SetFilePointer(file, 0, NULL, FILE_BEGIN) == 0;
    ok = ok && GetFileSize(file, NULL) == length;
    ok = ok && ReadFile(file, readback, length, read_length, NULL);
    CloseHandle(file);

    if (!DeleteFileA(path))
        return 0;
    return ok && GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES;
}

NOINLINE int read_registry(char* value, DWORD size)
{
    HKEY key;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Environment",
                      0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return 0;

    DWORD type = 0;
    LONG status = RegQueryValueExA(key, "OS", NULL, &type, (BYTE*)value, &size);
    RegCloseKey(key);
    if (status != ERROR_SUCCESS || type != REG_SZ)
        return 0;

    /* The caller keeps one byte after `size` free. The registry value does not always end with NUL. */
    value[size] = '\0';
    return 1;
}

NOINLINE ULONG dynamic_crc32(const char* data, DWORD length)
{
    HMODULE ntdll = GetModuleHandleA("ntdll.dll");
    if (ntdll == NULL)
        return 0;
    rtl_compute_crc32_fn compute = (rtl_compute_crc32_fn)GetProcAddress(ntdll, "RtlComputeCrc32");
    return compute != NULL ? compute(0, data, length) : 0;
}

NOINLINE int dynamic_lower(char* text)
{
    HMODULE user32 = LoadLibraryA("user32.dll");
    if (user32 == NULL)
        return 0;
    char_lower_fn lower = (char_lower_fn)GetProcAddress(user32, "CharLowerA");
    if (lower != NULL)
        lower(text);
    FreeLibrary(user32);
    return lower != NULL;
}

static int same_bytes(const char* a, const char* b, DWORD length)
{
    for (DWORD i = 0; i < length; i++)
    {
        if (a[i] != b[i])
            return 0;
    }
    return 1;
}

void entry(void)
{
    const char* argv[2];
    int argc = get_args(argv, 2);

    uint32_t x = 0;
    if (argc != 2 || !parse_u32(argv[1], &x))
    {
        print("usage: 14-imports <x>\n");
        print("  x: 32-bit unsigned number, decimal or 0x-prefixed hex\n");
        ExitProcess(1);
    }

    static char content[1024];
    static char readback[1024];
    DWORD length = build_content(x, content, sizeof(content));

    print("first line: ");
    char first[64];
    DWORD i = 0;
    for (; i < length && content[i] != '\r' && i < sizeof(first) - 1; i++)
        first[i] = content[i];
    first[i] = '\0';
    print(first);
    print("\n");

    DWORD read_length = 0;
    const char* extension = "";
    int file_ok = file_round_trip(content, length, readback, &read_length, &extension);
    print("file round trip: ");
    print(file_ok && read_length == length && same_bytes(content, readback, length) ? "ok" : "failed");
    print(", ");
    print_uint(read_length);
    print(" bytes, extension ");
    print(extension);
    print("\n");

    char os[64];
    print("registry OS: ");
    print(read_registry(os, sizeof(os) - 1) ? os : "not found");
    print("\n");

    print("RtlComputeCrc32: ");
    print_hex(dynamic_crc32(content, length), 8);
    print("\n");

    char word[] = "IMPORT TABLE";
    CharUpperA(word);
    print("CharUpperA: ");
    print(word);
    print("\nCharLowerA (dynamic): ");
    print(dynamic_lower(word) ? word : "not resolved");
    print("\n");

    ExitProcess(0);
}
