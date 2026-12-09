#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <Windows.h>
#include <winhttp.h>
#include "shared_lib.h"

#define MAX_N 1000000u
#define REQUEST_CAP 16384u
#define RESPONSE_CAP 16384u
#define BODY_CAP 65536u
#define WRITE_CHUNK 512u
#define MAX_LINKS 4u
#define STALL_SENT 40u
#define STALL_LENGTH 100u
#define USER_AGENT L"sample-client/1.0"

typedef struct
{
    char* data;
    size_t length;
    size_t capacity;
} text;

typedef struct
{
    char title[256];
    uint32_t items;
    uint64_t item_sum;
    uint32_t links;
    char hrefs[MAX_LINKS][64];
} page_info;

typedef struct
{
    SOCKET listener;
    HANDLE thread;
    uint16_t port;
} server_state;

typedef struct
{
    HANDLE done;
    HANDLE stalled;
    size_t stall_at;
    volatile LONG finished;
    DWORD error;
    DWORD status;
    size_t length;
} async_state;

static const struct
{
    DWORD code;
    const char* name;
} error_names[] = {
    { ERROR_INVALID_HANDLE, "invalid handle" },
    { ERROR_INVALID_PARAMETER, "invalid parameter" },
    { ERROR_INSUFFICIENT_BUFFER, "insufficient buffer" },
    { ERROR_WINHTTP_TIMEOUT, "timeout" },
    { ERROR_WINHTTP_INVALID_URL, "invalid url" },
    { ERROR_WINHTTP_UNRECOGNIZED_SCHEME, "unrecognized scheme" },
    { ERROR_WINHTTP_NAME_NOT_RESOLVED, "name not resolved" },
    { ERROR_WINHTTP_OPERATION_CANCELLED, "operation cancelled" },
    { ERROR_WINHTTP_INCORRECT_HANDLE_STATE, "incorrect handle state" },
    { ERROR_WINHTTP_CANNOT_CONNECT, "cannot connect" },
    { ERROR_WINHTTP_CONNECTION_ERROR, "connection error" },
    { ERROR_WINHTTP_HEADER_NOT_FOUND, "header not found" },
    { ERROR_WINHTTP_INVALID_SERVER_RESPONSE, "invalid server response" },
    { ERROR_WINHTTP_SECURE_FAILURE, "secure failure" },
};

static server_state server;
static char request_buffer[REQUEST_CAP];
static char response_buffer[RESPONSE_CAP];
static char server_body[RESPONSE_CAP];
static char extra_headers[1024];

static HINTERNET session;
static HINTERNET connection;
static char body[BODY_CAP];
static char page_copy[BODY_CAP];
static size_t page_copy_length;
static char async_body[BODY_CAP];
static async_state async;
static wchar_t header_wide[4096];
static char header_text[8192];
static uint8_t post_data[4096];

static char lower(char c)
{
    return c >= 'A' && c <= 'Z' ? (char)(c + ('a' - 'A')) : c;
}

static int starts_with_ci(const char* data, size_t length, const char* prefix)
{
    for (size_t i = 0; prefix[i] != 0; i++)
    {
        if (i >= length || lower(data[i]) != lower(prefix[i]))
            return 0;
    }
    return 1;
}

/* Returns the offset of needle at or after start, or -1. */
static ptrdiff_t find_ci(const char* data, size_t length, size_t start, const char* needle)
{
    for (size_t i = start; i < length; i++)
    {
        if (starts_with_ci(data + i, length - i, needle))
            return (ptrdiff_t)i;
    }
    return -1;
}

static void copy_text(char* out, size_t capacity, const char* data, size_t length)
{
    if (length > capacity - 1)
        length = capacity - 1;
    for (size_t i = 0; i < length; i++)
        out[i] = data[i];
    out[length] = 0;
}

static void widen(const char* source, wchar_t* out, size_t capacity)
{
    size_t i = 0;
    for (; source[i] != 0 && i + 1 < capacity; i++)
        out[i] = (wchar_t)(unsigned char)source[i];
    out[i] = 0;
}

static uint64_t read_decimal(const char* data, size_t length, size_t* position)
{
    uint64_t value = 0;
    while (*position < length && data[*position] >= '0' && data[*position] <= '9')
    {
        value = value * 10 + (uint64_t)(data[*position] - '0');
        (*position)++;
    }
    return value;
}

static int parse_decimal(const char* data, uint64_t* out)
{
    size_t length = str_len(data);
    size_t position = 0;
    *out = read_decimal(data, length, &position);
    return length > 0 && position == length;
}

static void text_add_n(text* t, const char* data, size_t length)
{
    for (size_t i = 0; i < length && t->length + 1 < t->capacity; i++)
        t->data[t->length++] = data[i];
    t->data[t->length] = 0;
}

static void text_add(text* t, const char* data)
{
    text_add_n(t, data, str_len(data));
}

static void text_add_uint(text* t, uint64_t value)
{
    char digits[20];
    int count = 0;
    do
    {
        digits[count++] = (char)('0' + value % 10);
        value /= 10;
    } while (value != 0);
    while (count > 0)
        text_add_n(t, &digits[--count], 1);
}

/* Writes at least min_digits lowercase hexadecimal digits, with no prefix. */
static void text_add_hex(text* t, uint32_t value, int min_digits)
{
    char digits[8];
    int count = 0;
    do
    {
        digits[count++] = "0123456789abcdef"[value & 15];
        value >>= 4;
    } while (value != 0 || count < min_digits);
    while (count > 0)
        text_add_n(t, &digits[--count], 1);
}

static uint32_t fnv1a(const uint8_t* data, size_t length)
{
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < length; i++)
        hash = (hash ^ data[i]) * 16777619u;
    return hash;
}

static uint32_t item_value(uint32_t n, uint32_t index)
{
    return (n * 2654435761u + (index + 1) * 40503u) % 10000u;
}

/* Finds a header line in a block of CRLF lines. The first line is the request or status line and is skipped. */
static int header_value(const char* head, size_t length, const char* name, const char** value, size_t* value_length)
{
    size_t position = 0;
    for (;;)
    {
        ptrdiff_t line_end = find_ci(head, length, position, "\r\n");
        if (line_end < 0)
            return 0;
        position = (size_t)line_end + 2;
        if (!starts_with_ci(head + position, length - position, name))
            continue;

        size_t p = position + str_len(name);
        if (p >= length || head[p] != ':')
            continue;
        p++;
        while (p < length && head[p] == ' ')
            p++;
        size_t end = p;
        while (end < length && head[end] != '\r')
            end++;
        *value = head + p;
        *value_length = end - p;
        return 1;
    }
}

static void print_error(DWORD error)
{
    print("error ");
    print_uint(error);
    for (size_t i = 0; i < sizeof(error_names) / sizeof(error_names[0]); i++)
    {
        if (error_names[i].code == error)
        {
            print(" (");
            print(error_names[i].name);
            print(")");
        }
    }
}

static void report_failure(const char* label, DWORD error)
{
    print(label);
    print(": ");
    print_error(error);
    print("\n");
}

static int send_all(SOCKET client, const char* data, size_t length)
{
    while (length > 0)
    {
        int sent = send(client, data, (int)length, 0);
        if (sent <= 0)
            return 0;
        data += sent;
        length -= (size_t)sent;
    }
    return 1;
}

/* Reads the request head and body into request_buffer. Returns the total length, or 0 on error. */
static size_t receive_request(SOCKET client, size_t* head_length)
{
    size_t length = 0;
    ptrdiff_t head_end = -1;
    while (head_end < 0)
    {
        if (length == REQUEST_CAP - 1)
            return 0;
        int received = recv(client, request_buffer + length, (int)(REQUEST_CAP - 1 - length), 0);
        if (received <= 0)
            return 0;
        length += (size_t)received;
        head_end = find_ci(request_buffer, length, 0, "\r\n\r\n");
    }
    *head_length = (size_t)head_end + 4;

    uint64_t body_length = 0;
    const char* value;
    size_t value_length;
    if (header_value(request_buffer, *head_length, "Content-Length", &value, &value_length))
    {
        size_t position = 0;
        body_length = read_decimal(value, value_length, &position);
    }
    if (*head_length + body_length > REQUEST_CAP - 1)
        return 0;

    size_t total = *head_length + (size_t)body_length;
    while (length < total)
    {
        int received = recv(client, request_buffer + length, (int)(REQUEST_CAP - 1 - length), 0);
        if (received <= 0)
            return 0;
        length += (size_t)received;
    }
    request_buffer[total] = 0;
    return total;
}

static void begin_response(text* t, const char* status)
{
    text_add(t, "HTTP/1.1 ");
    text_add(t, status);
    text_add(t, "\r\nServer: sample-server\r\nConnection: close\r\n");
}

static void send_response(SOCKET client, const char* status, const char* headers, const char* data, size_t length)
{
    text t = { response_buffer, 0, RESPONSE_CAP };
    begin_response(&t, status);
    text_add(&t, headers);
    text_add(&t, "Content-Length: ");
    text_add_uint(&t, length);
    text_add(&t, "\r\n\r\n");
    if (send_all(client, t.data, t.length))
        send_all(client, data, length);
}

NOINLINE static void serve_page(SOCKET client, uint32_t n)
{
    text t = { server_body, 0, RESPONSE_CAP };
    text_add(&t, "<!DOCTYPE html>\n<html>\n<head><title>Page ");
    text_add_uint(&t, n);
    text_add(&t, "</title></head>\n<body>\n<h1>Values for ");
    text_add_uint(&t, n);
    text_add(&t, "</h1>\n<ul>\n");
    uint32_t count = 3 + n % 6;
    for (uint32_t i = 0; i < count; i++)
    {
        text_add(&t, "<li>");
        text_add_uint(&t, item_value(n, i));
        text_add(&t, "</li>\n");
    }
    text_add(&t, "</ul>\n<p><a href=\"/page?n=");
    text_add_uint(&t, n + 1);
    text_add(&t, "\">next</a>");
    if (n > 0)
    {
        text_add(&t, " | <a href=\"/page?n=");
        text_add_uint(&t, n - 1);
        text_add(&t, "\">previous</a>");
    }
    text_add(&t, "</p>\n</body>\n</html>\n");
    send_response(client, "200 OK", "Content-Type: text/html; charset=utf-8\r\n", t.data, t.length);
}

NOINLINE static void serve_lines(SOCKET client, uint32_t n)
{
    text head = { response_buffer, 0, RESPONSE_CAP };
    begin_response(&head, "200 OK");
    text_add(&head, "Content-Type: text/plain\r\nTransfer-Encoding: chunked\r\n\r\n");
    if (!send_all(client, head.data, head.length))
        return;

    uint32_t count = 2 + n % 5;
    for (uint32_t i = 0; i < count; i++)
    {
        text line = { server_body, 0, RESPONSE_CAP };
        text_add(&line, "line ");
        text_add_uint(&line, i);
        text_add(&line, ": ");
        text_add_uint(&line, (uint64_t)(n + i) * (i + 3));
        text_add(&line, "\n");

        text chunk = { response_buffer, 0, RESPONSE_CAP };
        text_add_hex(&chunk, (uint32_t)line.length, 1);
        text_add(&chunk, "\r\n");
        text_add_n(&chunk, line.data, line.length);
        text_add(&chunk, "\r\n");
        if (!send_all(client, chunk.data, chunk.length))
            return;
    }
    send_all(client, "0\r\n\r\n", 5);
}

NOINLINE static void serve_redirect(SOCKET client, uint32_t n)
{
    text headers = { extra_headers, 0, sizeof(extra_headers) };
    text_add(&headers, "Location: /page?n=");
    text_add_uint(&headers, (uint64_t)n * 2);
    text_add(&headers, "\r\n");
    send_response(client, "302 Found", headers.data, "", 0);
}

NOINLINE static void serve_headers(SOCKET client, uint32_t n, size_t head_length)
{
    text headers = { extra_headers, 0, sizeof(extra_headers) };
    text_add(&headers, "Content-Type: text/plain\r\nX-Sample-Seed: ");
    text_add_uint(&headers, n);
    text_add(&headers, "\r\nX-Sample-Square: ");
    text_add_uint(&headers, (uint64_t)n * n);
    text_add(&headers, "\r\n");

    const char* id;
    size_t id_length;
    if (header_value(request_buffer, head_length, "X-Request-Id", &id, &id_length))
    {
        text_add(&headers, "X-Echo-Id: ");
        text_add_n(&headers, id, id_length);
        text_add(&headers, "\r\n");
    }
    send_response(client, "200 OK", headers.data, "ok\n", 3);
}

NOINLINE static void serve_echo(SOCKET client, const char* data, size_t length)
{
    text t = { server_body, 0, RESPONSE_CAP };
    text_add(&t, "length ");
    text_add_uint(&t, length);
    text_add(&t, "\nfnv 0x");
    text_add_hex(&t, fnv1a((const uint8_t*)data, length), 8);
    text_add(&t, "\n");
    send_response(client, "200 OK", "Content-Type: text/plain\r\n", t.data, t.length);
}

NOINLINE static void serve_missing(SOCKET client, const char* path)
{
    text t = { server_body, 0, RESPONSE_CAP };
    text_add(&t, "no page at ");
    text_add(&t, path);
    text_add(&t, "\n");
    send_response(client, "404 Not Found", "Content-Type: text/plain\r\n", t.data, t.length);
}

/* Sends only part of the body, then waits until the client closes the connection. */
NOINLINE static void serve_stall(SOCKET client)
{
    text t = { response_buffer, 0, RESPONSE_CAP };
    begin_response(&t, "200 OK");
    text_add(&t, "Content-Type: text/plain\r\nContent-Length: ");
    text_add_uint(&t, STALL_LENGTH);
    text_add(&t, "\r\n\r\n");
    for (uint32_t i = 0; i < STALL_SENT; i++)
        text_add_n(&t, &"abcdefghijklmnopqrstuvwxyz"[i % 26], 1);
    if (!send_all(client, t.data, t.length))
        return;

    char scratch[64];
    while (recv(client, scratch, sizeof(scratch), 0) > 0)
    {
    }
}

static uint32_t query_n(const char* query, size_t length)
{
    ptrdiff_t at = find_ci(query, length, 0, "n=");
    if (at < 0)
        return 0;
    size_t position = (size_t)at + 2;
    return (uint32_t)read_decimal(query, length, &position);
}

NOINLINE static void handle_client(SOCKET client)
{
    size_t head_length = 0;
    size_t total = receive_request(client, &head_length);
    if (total == 0)
        return;

    const char* r = request_buffer;
    size_t method_end = 0;
    while (method_end < head_length && r[method_end] != ' ')
        method_end++;
    size_t path_start = method_end + 1;
    size_t path_end = path_start;
    while (path_end < head_length && r[path_end] != ' ' && r[path_end] != '?')
        path_end++;
    size_t query_end = path_end;
    while (query_end < head_length && r[query_end] != ' ')
        query_end++;

    char path[128];
    copy_text(path, sizeof(path), r + path_start, path_end - path_start);
    uint32_t n = query_n(r + path_end, query_end - path_end);

    if (str_eq(path, "/page"))
        serve_page(client, n);
    else if (str_eq(path, "/lines"))
        serve_lines(client, n);
    else if (str_eq(path, "/redirect"))
        serve_redirect(client, n);
    else if (str_eq(path, "/headers"))
        serve_headers(client, n, head_length);
    else if (str_eq(path, "/echo") && starts_with_ci(r, method_end, "POST"))
        serve_echo(client, r + head_length, total - head_length);
    else if (str_eq(path, "/stall"))
        serve_stall(client);
    else if (!str_eq(path, "/close"))
        serve_missing(client, path);
}

static DWORD WINAPI server_main(LPVOID parameter)
{
    (void)parameter;
    for (;;)
    {
        SOCKET client = accept(server.listener, NULL, NULL);
        if (client == INVALID_SOCKET)
            return 0;

        /* A client that does not close its connection cannot stop the server. */
        DWORD timeout = 5000;
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, (const char*)&timeout, sizeof(timeout));
        handle_client(client);
        shutdown(client, SD_SEND);
        closesocket(client);
    }
}

static int start_server(void)
{
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
        return 0;

    server.listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server.listener == INVALID_SOCKET)
        return 0;

    struct sockaddr_in address = { 0 };
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;
    int address_length = sizeof(address);
    if (bind(server.listener, (struct sockaddr*)&address, sizeof(address)) != 0 || listen(server.listener, SOMAXCONN) != 0 ||
        getsockname(server.listener, (struct sockaddr*)&address, &address_length) != 0)
        return 0;
    server.port = ntohs(address.sin_port);

    server.thread = CreateThread(NULL, 0, server_main, NULL, 0, NULL);
    return server.thread != NULL;
}

static void stop_server(void)
{
    /* Closing the socket makes accept fail, so the thread returns. */
    closesocket(server.listener);
    WaitForSingleObject(server.thread, 5000);
    CloseHandle(server.thread);
    WSACleanup();
}

NOINLINE static HINTERNET open_request(const wchar_t* verb, const char* path, int follow_redirects)
{
    wchar_t wide_path[256];
    widen(path, wide_path, 256);
    HINTERNET request = WinHttpOpenRequest(connection, verb, wide_path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0);
    if (request != NULL && !follow_redirects)
    {
        DWORD feature = WINHTTP_DISABLE_REDIRECTS;
        WinHttpSetOption(request, WINHTTP_OPTION_DISABLE_FEATURE, &feature, sizeof(feature));
    }
    return request;
}

NOINLINE static DWORD send_and_receive(HINTERNET request, const wchar_t* headers, const uint8_t* data, DWORD length)
{
    if (request == NULL)
        return GetLastError();
    if (headers != NULL && !WinHttpAddRequestHeaders(request, headers, (DWORD)-1L, WINHTTP_ADDREQ_FLAG_ADD))
        return GetLastError();
    if (!WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, length, 0))
        return GetLastError();

    DWORD offset = 0;
    while (offset < length)
    {
        DWORD part = length - offset < WRITE_CHUNK ? length - offset : WRITE_CHUNK;
        DWORD written = 0;
        if (!WinHttpWriteData(request, data + offset, part, &written))
            return GetLastError();
        if (written == 0)
            return ERROR_WRITE_FAULT;
        offset += written;
    }

    if (!WinHttpReceiveResponse(request, NULL))
        return GetLastError();
    return 0;
}

static DWORD query_number(HINTERNET request, DWORD info, DWORD* value)
{
    DWORD size = sizeof(*value);
    if (!WinHttpQueryHeaders(request, info | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, value, &size,
            WINHTTP_NO_HEADER_INDEX))
        return GetLastError();
    return 0;
}

/* Gets the size first, then the header, then converts it to UTF-8 in header_text. */
NOINLINE static DWORD query_text(HINTERNET request, DWORD info, const wchar_t* name)
{
    DWORD size = 0;
    if (WinHttpQueryHeaders(request, info, name, WINHTTP_NO_OUTPUT_BUFFER, &size, WINHTTP_NO_HEADER_INDEX))
        return ERROR_INVALID_DATA;
    DWORD error = GetLastError();
    if (error != ERROR_INSUFFICIENT_BUFFER)
        return error;
    if (size > sizeof(header_wide))
        return ERROR_INSUFFICIENT_BUFFER;
    if (!WinHttpQueryHeaders(request, info, name, header_wide, &size, WINHTTP_NO_HEADER_INDEX))
        return GetLastError();
    if (WideCharToMultiByte(CP_UTF8, 0, header_wide, -1, header_text, sizeof(header_text), NULL, NULL) == 0)
        return GetLastError();
    return 0;
}

/* Keeps the first capacity - 1 bytes in out. Counts all bytes in total. */
NOINLINE static DWORD read_body(HINTERNET request, char* out, size_t capacity, size_t* length, uint64_t* total)
{
    static char discard[4096];
    *length = 0;
    *total = 0;
    for (;;)
    {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request, &available))
            return GetLastError();
        if (available == 0)
            break;

        while (available > 0)
        {
            char* target = discard;
            size_t room = sizeof(discard);
            if (*length < capacity - 1)
            {
                target = out + *length;
                room = capacity - 1 - *length;
            }
            DWORD wanted = available < room ? available : (DWORD)room;
            DWORD received = 0;
            if (!WinHttpReadData(request, target, wanted, &received))
                return GetLastError();
            if (received == 0)
                break;
            if (target != discard)
                *length += received;
            *total += received;
            available -= received;
        }
    }
    out[*length] = 0;
    return 0;
}

static void trim(char* data)
{
    size_t start = 0;
    while (data[start] == ' ' || data[start] == '\t' || data[start] == '\r' || data[start] == '\n')
        start++;
    size_t length = str_len(data + start);
    while (length > 0 && (data[start + length - 1] == ' ' || data[start + length - 1] == '\t' || data[start + length - 1] == '\r' ||
                             data[start + length - 1] == '\n'))
        length--;
    for (size_t i = 0; i < length; i++)
        data[i] = data[start + i];
    data[length] = 0;
}

NOINLINE static void parse_page(const char* html, size_t length, page_info* info)
{
    info->title[0] = 0;
    info->items = 0;
    info->item_sum = 0;
    info->links = 0;

    ptrdiff_t title = find_ci(html, length, 0, "<title");
    if (title >= 0)
    {
        ptrdiff_t open_end = find_ci(html, length, (size_t)title, ">");
        ptrdiff_t close = open_end >= 0 ? find_ci(html, length, (size_t)open_end, "</title") : -1;
        if (close >= 0)
        {
            copy_text(info->title, sizeof(info->title), html + open_end + 1, (size_t)(close - open_end - 1));
            trim(info->title);
        }
    }

    ptrdiff_t item = find_ci(html, length, 0, "<li>");
    while (item >= 0)
    {
        size_t position = (size_t)item + 4;
        info->item_sum += read_decimal(html, length, &position);
        info->items++;
        item = find_ci(html, length, position, "<li>");
    }

    ptrdiff_t anchor = find_ci(html, length, 0, "<a ");
    while (anchor >= 0)
    {
        ptrdiff_t tag_end = find_ci(html, length, (size_t)anchor, ">");
        ptrdiff_t href = find_ci(html, length, (size_t)anchor, "href=\"");
        size_t next = (size_t)anchor + 3;
        if (href >= 0 && (tag_end < 0 || href < tag_end))
        {
            size_t start = (size_t)href + 6;
            size_t end = start;
            while (end < length && html[end] != '"')
                end++;
            if (info->links < MAX_LINKS)
                copy_text(info->hrefs[info->links], sizeof(info->hrefs[0]), html + start, end - start);
            info->links++;
            next = end;
        }
        anchor = find_ci(html, length, next, "<a ");
    }
}

static void print_page(const page_info* info)
{
    print("title \"");
    print(info->title);
    print("\", items ");
    print_uint(info->items);
    print(", sum ");
    print_uint(info->item_sum);
    print(", links");
    for (uint32_t i = 0; i < info->links && i < MAX_LINKS; i++)
    {
        print(" ");
        print(info->hrefs[i]);
    }
    print("\n");
}

NOINLINE static void test_page(uint32_t n)
{
    char path[32];
    text t = { path, 0, sizeof(path) };
    text_add(&t, "/page?n=");
    text_add_uint(&t, n);

    HINTERNET request = open_request(L"GET", path, 1);
    DWORD error = send_and_receive(request, NULL, NULL, 0);
    DWORD status = 0, content_length = 0;
    size_t length = 0;
    uint64_t total = 0;
    if (error == 0)
        error = query_number(request, WINHTTP_QUERY_STATUS_CODE, &status);
    if (error == 0)
        error = query_number(request, WINHTTP_QUERY_CONTENT_LENGTH, &content_length);
    if (error == 0)
        error = read_body(request, body, BODY_CAP, &length, &total);
    if (error == 0)
        error = query_text(request, WINHTTP_QUERY_CONTENT_TYPE, WINHTTP_HEADER_NAME_BY_INDEX);
    if (request != NULL)
        WinHttpCloseHandle(request);
    if (error != 0)
    {
        report_failure("page", error);
        return;
    }

    copy_text(page_copy, BODY_CAP, body, length);
    page_copy_length = length;

    page_info info;
    parse_page(body, length, &info);
    print("page: status ");
    print_uint(status);
    print(", type ");
    print(header_text);
    print(", length ");
    print_uint(content_length);
    print(content_length == length ? " (matches body), " : " (body differs), ");
    print_page(&info);
}

static void async_finish(async_state* state, DWORD error)
{
    if (InterlockedExchange(&state->finished, 1) != 0)
        return;
    state->error = error;
    SetEvent(state->done);
}

/* WinHTTP can call this on its own threads, and also from inside a call that this function makes. */
static void CALLBACK async_callback(HINTERNET handle, DWORD_PTR context, DWORD code, LPVOID info, DWORD info_length)
{
    async_state* state = (async_state*)context;
    if (state == NULL)
        return;

    switch (code)
    {
    case WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE:
        if (!WinHttpReceiveResponse(handle, NULL))
            async_finish(state, GetLastError());
        break;
    case WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE:
        query_number(handle, WINHTTP_QUERY_STATUS_CODE, &state->status);
        if (!WinHttpQueryDataAvailable(handle, NULL))
            async_finish(state, GetLastError());
        break;
    case WINHTTP_CALLBACK_STATUS_DATA_AVAILABLE:
    {
        DWORD available = *(DWORD*)info;
        size_t room = BODY_CAP - 1 - state->length;
        if (available == 0)
            async_finish(state, 0);
        else if (room == 0)
            async_finish(state, ERROR_INSUFFICIENT_BUFFER);
        else if (!WinHttpReadData(handle, async_body + state->length, available < room ? available : (DWORD)room, NULL))
            async_finish(state, GetLastError());
        break;
    }
    case WINHTTP_CALLBACK_STATUS_READ_COMPLETE:
        state->length += info_length;
        if (info_length == 0)
            async_finish(state, 0);
        else if (!WinHttpQueryDataAvailable(handle, NULL))
            async_finish(state, GetLastError());
        else if (state->stall_at != 0 && state->length == state->stall_at)
            SetEvent(state->stalled);
        break;
    case WINHTTP_CALLBACK_STATUS_REQUEST_ERROR:
        async_finish(state, ((WINHTTP_ASYNC_RESULT*)info)->dwError);
        break;
    case WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING:
        async_finish(state, 0);
        break;
    }
}

/*
 * If stall_at is not 0, closes the request when stall_at bytes are read and the next read is pending.
 * The server sends no more data, so the pending read is the only operation that the close can stop.
 */
NOINLINE static DWORD run_async(const char* path, size_t stall_at)
{
    wchar_t wide_path[64];
    widen(path, wide_path, 64);

    async.finished = 0;
    async.error = 0;
    async.status = 0;
    async.length = 0;
    async.stall_at = stall_at;
    async.done = CreateEventW(NULL, TRUE, FALSE, NULL);
    async.stalled = CreateEventW(NULL, TRUE, FALSE, NULL);
    HINTERNET async_session = WinHttpOpen(USER_AGENT, WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS,
        WINHTTP_FLAG_ASYNC);
    HINTERNET async_connection = async_session != NULL ? WinHttpConnect(async_session, L"127.0.0.1", server.port, 0) : NULL;
    HINTERNET request = async_connection != NULL ? WinHttpOpenRequest(async_connection, L"GET", wide_path, NULL, WINHTTP_NO_REFERER,
                                                       WINHTTP_DEFAULT_ACCEPT_TYPES, 0)
                                                 : NULL;
    DWORD error = 0;
    if (async.done == NULL || async.stalled == NULL || request == NULL)
        error = GetLastError();
    else if (WinHttpSetStatusCallback(request, async_callback, WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS | WINHTTP_CALLBACK_FLAG_HANDLES,
                 0) == WINHTTP_INVALID_STATUS_CALLBACK)
        error = GetLastError();
    else if (!WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, (DWORD_PTR)&async))
        error = GetLastError();
    else if (stall_at != 0)
    {
        HANDLE events[2] = { async.stalled, async.done };
        if (WaitForMultipleObjects(2, events, FALSE, 5000) == WAIT_TIMEOUT)
            error = ERROR_WINHTTP_TIMEOUT;
    }

    if (error == 0 && stall_at != 0)
    {
        WinHttpCloseHandle(request);
        request = NULL;
    }
    if (error == 0)
        error = WaitForSingleObject(async.done, 5000) == WAIT_OBJECT_0 ? async.error : ERROR_WINHTTP_TIMEOUT;

    if (request != NULL)
    {
        WinHttpSetStatusCallback(request, NULL, WINHTTP_CALLBACK_FLAG_ALL_NOTIFICATIONS, 0);
        WinHttpCloseHandle(request);
    }
    if (async_connection != NULL)
        WinHttpCloseHandle(async_connection);
    if (async_session != NULL)
        WinHttpCloseHandle(async_session);
    if (async.done != NULL)
        CloseHandle(async.done);
    if (async.stalled != NULL)
        CloseHandle(async.stalled);
    return error;
}

NOINLINE static void test_async(uint32_t n)
{
    char path[32];
    text t = { path, 0, sizeof(path) };
    text_add(&t, "/page?n=");
    text_add_uint(&t, n);

    DWORD error = run_async(path, 0);
    if (error != 0)
    {
        report_failure("async page", error);
        return;
    }
    print("async page: status ");
    print_uint(async.status);
    print(", bytes ");
    print_uint(async.length);
    int same = async.length == page_copy_length && mem_eq(async_body, page_copy, async.length);
    print(same ? ", same as sync\n" : ", differs from sync\n");
}

NOINLINE static void test_cancel(void)
{
    DWORD error = run_async("/stall", STALL_SENT);
    print("cancel: status ");
    print_uint(async.status);
    print(", received ");
    print_uint(async.length);
    print(" of ");
    print_uint(STALL_LENGTH);
    print(" bytes, ");
    if (error == 0)
        print("no error");
    else
        print_error(error);
    print("\n");
}

NOINLINE static void test_lines(uint32_t n)
{
    char path[32];
    text t = { path, 0, sizeof(path) };
    text_add(&t, "/lines?n=");
    text_add_uint(&t, n);

    HINTERNET request = open_request(L"GET", path, 1);
    DWORD error = send_and_receive(request, NULL, NULL, 0);
    DWORD status = 0, content_length = 0;
    DWORD length_error = 0;
    size_t length = 0;
    uint64_t total = 0;
    if (error == 0)
        error = query_number(request, WINHTTP_QUERY_STATUS_CODE, &status);
    if (error == 0)
        length_error = query_number(request, WINHTTP_QUERY_CONTENT_LENGTH, &content_length);
    if (error == 0)
        error = query_text(request, WINHTTP_QUERY_TRANSFER_ENCODING, WINHTTP_HEADER_NAME_BY_INDEX);
    if (error == 0)
        error = read_body(request, body, BODY_CAP, &length, &total);
    if (request != NULL)
        WinHttpCloseHandle(request);
    if (error != 0)
    {
        report_failure("chunked", error);
        return;
    }

    uint32_t lines = 0;
    uint64_t sum = 0;
    ptrdiff_t separator = find_ci(body, length, 0, ": ");
    while (separator >= 0)
    {
        size_t position = (size_t)separator + 2;
        sum += read_decimal(body, length, &position);
        lines++;
        separator = find_ci(body, length, position, ": ");
    }

    print("chunked: status ");
    print_uint(status);
    print(", encoding ");
    print(header_text);
    print(", content length ");
    if (length_error == 0)
        print_uint(content_length);
    else
        print_error(length_error);
    print(", bytes ");
    print_uint(length);
    print(", lines ");
    print_uint(lines);
    print(", sum ");
    print_uint(sum);
    print("\n");
}

NOINLINE static void test_redirect(uint32_t n, int follow)
{
    const char* label = follow ? "redirect" : "redirect off";
    char path[32];
    text t = { path, 0, sizeof(path) };
    text_add(&t, "/redirect?n=");
    text_add_uint(&t, n);

    HINTERNET request = open_request(L"GET", path, follow);
    DWORD error = send_and_receive(request, NULL, NULL, 0);
    DWORD status = 0;
    size_t length = 0;
    uint64_t total = 0;
    if (error == 0)
        error = query_number(request, WINHTTP_QUERY_STATUS_CODE, &status);
    if (error == 0 && follow)
    {
        DWORD size = sizeof(header_wide);
        if (!WinHttpQueryOption(request, WINHTTP_OPTION_URL, header_wide, &size))
            error = GetLastError();
        else
            WideCharToMultiByte(CP_UTF8, 0, header_wide, -1, header_text, sizeof(header_text), NULL, NULL);
    }
    else if (error == 0)
        error = query_text(request, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX);
    if (error == 0)
        error = read_body(request, body, BODY_CAP, &length, &total);
    if (request != NULL)
        WinHttpCloseHandle(request);
    if (error != 0)
    {
        report_failure(label, error);
        return;
    }

    print(label);
    print(": status ");
    print_uint(status);
    if (!follow)
    {
        print(", location ");
        print(header_text);
        print(", bytes ");
        print_uint(length);
        print("\n");
        return;
    }

    /* The URL has the port of the server, which changes. Show only the path. */
    const char* url_path = header_text;
    size_t url_length = str_len(header_text);
    ptrdiff_t scheme_end = find_ci(header_text, url_length, 0, "://");
    ptrdiff_t slash = scheme_end >= 0 ? find_ci(header_text, url_length, (size_t)scheme_end + 3, "/") : -1;
    if (slash >= 0)
        url_path = header_text + slash;

    page_info info;
    parse_page(body, length, &info);
    print(", path ");
    print(url_path);
    print(", ");
    print_page(&info);
}

static DWORD query_custom_number(HINTERNET request, const wchar_t* name, uint64_t* value)
{
    DWORD error = query_text(request, WINHTTP_QUERY_CUSTOM, name);
    if (error != 0)
        return error;
    uint32_t value32 = 0;
    if (header_text[0] == '0' && header_text[1] == 'x')
    {
        if (!parse_u32(header_text, &value32))
            return ERROR_INVALID_DATA;
        *value = value32;
        return 0;
    }
    return parse_decimal(header_text, value) ? 0 : ERROR_INVALID_DATA;
}

NOINLINE static void test_headers(uint32_t n)
{
    char path[32];
    text t = { path, 0, sizeof(path) };
    text_add(&t, "/headers?n=");
    text_add_uint(&t, n);

    uint32_t id = n * 2654435761u ^ 0x5bd1e995u;
    char id_header[48];
    text h = { id_header, 0, sizeof(id_header) };
    text_add(&h, "X-Request-Id: 0x");
    text_add_hex(&h, id, 8);
    wchar_t wide_header[48];
    widen(id_header, wide_header, 48);

    HINTERNET request = open_request(L"GET", path, 1);
    DWORD error = send_and_receive(request, wide_header, NULL, 0);
    uint64_t seed = 0, square = 0, echo = 0;
    DWORD missing_error = 0;
    uint32_t raw_lines = 0;
    char server_name[64] = "";
    if (error == 0)
        error = query_custom_number(request, L"X-Sample-Seed", &seed);
    if (error == 0)
        error = query_custom_number(request, L"X-Sample-Square", &square);
    if (error == 0)
        error = query_custom_number(request, L"X-Echo-Id", &echo);
    if (error == 0)
        missing_error = query_text(request, WINHTTP_QUERY_CUSTOM, L"X-Missing");
    if (error == 0)
        error = query_text(request, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX);
    if (request != NULL)
        WinHttpCloseHandle(request);
    if (error != 0)
    {
        report_failure("headers", error);
        return;
    }

    size_t raw_length = str_len(header_text);
    size_t line_start = 0;
    for (;;)
    {
        ptrdiff_t line_end = find_ci(header_text, raw_length, line_start, "\r\n");
        if (line_end < 0)
            break;
        if ((size_t)line_end > line_start)
            raw_lines++;
        line_start = (size_t)line_end + 2;
    }
    const char* value;
    size_t value_length;
    if (header_value(header_text, raw_length, "Server", &value, &value_length))
        copy_text(server_name, sizeof(server_name), value, value_length);

    print("headers: seed ");
    print_uint(seed);
    print(", square ");
    print_uint(square);
    print(echo == id ? ", echo id matches" : ", echo id differs");
    print(", server ");
    print(server_name);
    print(", raw lines ");
    print_uint(raw_lines);
    print(", missing header ");
    print_error(missing_error);
    print("\n");
}

static int body_field(const char* name, uint64_t* value)
{
    size_t length = str_len(body);
    ptrdiff_t at = find_ci(body, length, 0, name);
    if (at < 0)
        return 0;
    size_t start = (size_t)at + str_len(name);
    size_t end = start;
    while (end < length && body[end] != '\n')
        end++;
    char field[24];
    copy_text(field, sizeof(field), body + start, end - start);
    uint32_t value32 = 0;
    if (field[0] == '0' && field[1] == 'x')
    {
        if (!parse_u32(field, &value32))
            return 0;
        *value = value32;
        return 1;
    }
    return parse_decimal(field, value);
}

NOINLINE static void test_post(uint32_t n)
{
    DWORD length = 1000 + n % 3000;
    for (DWORD i = 0; i < length; i++)
        post_data[i] = (uint8_t)(i * 7 + n * 13 + (i >> 3));
    uint32_t local_hash = fnv1a(post_data, length);

    HINTERNET request = open_request(L"POST", "/echo", 1);
    DWORD error = send_and_receive(request, L"Content-Type: application/octet-stream", post_data, length);
    DWORD status = 0;
    size_t body_length = 0;
    uint64_t total = 0;
    if (error == 0)
        error = query_number(request, WINHTTP_QUERY_STATUS_CODE, &status);
    if (error == 0)
        error = read_body(request, body, BODY_CAP, &body_length, &total);
    if (request != NULL)
        WinHttpCloseHandle(request);

    uint64_t server_length = 0, server_hash = 0;
    if (error == 0 && (!body_field("length ", &server_length) || !body_field("fnv ", &server_hash)))
        error = ERROR_INVALID_DATA;
    if (error != 0)
    {
        report_failure("post", error);
        return;
    }

    print("post: status ");
    print_uint(status);
    print(", sent ");
    print_uint(length);
    print(", server length ");
    print_uint(server_length);
    print(", server fnv ");
    print_hex(server_hash, 8);
    print(server_length == length && server_hash == local_hash ? ", matches\n" : ", differs\n");
}

NOINLINE static void test_missing(uint32_t n)
{
    char path[48];
    text t = { path, 0, sizeof(path) };
    text_add(&t, "/missing/item?n=");
    text_add_uint(&t, n);

    HINTERNET request = open_request(L"GET", path, 1);
    DWORD error = send_and_receive(request, NULL, NULL, 0);
    DWORD status = 0;
    size_t length = 0;
    uint64_t total = 0;
    if (error == 0)
        error = query_number(request, WINHTTP_QUERY_STATUS_CODE, &status);
    if (error == 0)
        error = query_text(request, WINHTTP_QUERY_STATUS_TEXT, WINHTTP_HEADER_NAME_BY_INDEX);
    if (error == 0)
        error = read_body(request, body, BODY_CAP, &length, &total);
    if (request != NULL)
        WinHttpCloseHandle(request);
    if (error != 0)
    {
        report_failure("missing", error);
        return;
    }

    trim(body);
    print("missing: status ");
    print_uint(status);
    print(" ");
    print(header_text);
    print(", body \"");
    print(body);
    print("\"\n");
}

/* The server closes the connection and sends no response. The request must fail. */
NOINLINE static void test_closed(void)
{
    HINTERNET request = open_request(L"GET", "/close", 1);
    DWORD error = send_and_receive(request, NULL, NULL, 0);
    if (request != NULL)
        WinHttpCloseHandle(request);

    print("closed connection: ");
    if (error == 0)
        print("no error");
    else
        print_error(error);
    print("\n");
}

NOINLINE static void test_early_query(void)
{
    HINTERNET request = open_request(L"GET", "/page", 1);
    DWORD status = 0;
    DWORD error = request != NULL ? query_number(request, WINHTTP_QUERY_STATUS_CODE, &status) : GetLastError();
    if (request != NULL)
        WinHttpCloseHandle(request);
    print("query before send: ");
    print_error(error);
    print("\n");
}

static void print_part(const char* label, const wchar_t* data, DWORD length)
{
    static wchar_t part[512];
    if (length > 511)
        length = 511;
    for (DWORD i = 0; i < length; i++)
        part[i] = data[i];
    part[length] = 0;
    print(label);
    print_w(part);
}

NOINLINE static void test_crack(const wchar_t* url)
{
    URL_COMPONENTS parts = { 0 };
    parts.dwStructSize = sizeof(parts);
    parts.dwSchemeLength = (DWORD)-1;
    parts.dwHostNameLength = (DWORD)-1;
    parts.dwUserNameLength = (DWORD)-1;
    parts.dwPasswordLength = (DWORD)-1;
    parts.dwUrlPathLength = (DWORD)-1;
    parts.dwExtraInfoLength = (DWORD)-1;

    print("crack \"");
    print_w(url);
    print("\": ");
    if (!WinHttpCrackUrl(url, 0, 0, &parts))
    {
        print_error(GetLastError());
        print("\n");
        return;
    }
    print_part("scheme ", parts.lpszScheme, parts.dwSchemeLength);
    print_part(", host ", parts.lpszHostName, parts.dwHostNameLength);
    print(", port ");
    print_uint(parts.nPort);
    if (parts.dwUserNameLength > 0)
        print_part(", user ", parts.lpszUserName, parts.dwUserNameLength);
    if (parts.dwPasswordLength > 0)
        print_part(", password ", parts.lpszPassword, parts.dwPasswordLength);
    print_part(", path \"", parts.lpszUrlPath, parts.dwUrlPathLength);
    print_part("\", extra \"", parts.lpszExtraInfo, parts.dwExtraInfoLength);
    print("\"\n");
}

NOINLINE static int run_local(uint32_t n)
{
    if (!start_server())
    {
        report_failure("server start", (DWORD)WSAGetLastError());
        return 2;
    }

    session = WinHttpOpen(USER_AGENT, WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    connection = session != NULL ? WinHttpConnect(session, L"127.0.0.1", server.port, 0) : NULL;
    if (connection == NULL)
    {
        report_failure("winhttp open", GetLastError());
        return 2;
    }

    test_page(n);
    test_async(n);
    test_lines(n);
    test_redirect(n, 1);
    test_redirect(n, 0);
    test_headers(n);
    test_post(n);
    test_missing(n);
    test_cancel();
    test_closed();
    test_early_query();
    test_crack(L"http://user:secret@example.com:8080/docs/index.html?lang=en#top");
    test_crack(L"https://example.org");
    test_crack(L"no scheme here");
    test_crack(L"http://");

    WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
    stop_server();
    return 0;
}

NOINLINE static int run_url(const char* url)
{
    static wchar_t wide_url[2048];
    static wchar_t host[256];
    static wchar_t object[2048];

    if (MultiByteToWideChar(CP_ACP, 0, url, -1, wide_url, 2048) == 0)
    {
        report_failure("url", GetLastError());
        return 3;
    }

    URL_COMPONENTS parts = { 0 };
    parts.dwStructSize = sizeof(parts);
    parts.dwHostNameLength = (DWORD)-1;
    parts.dwUrlPathLength = (DWORD)-1;
    parts.dwExtraInfoLength = (DWORD)-1;
    if (!WinHttpCrackUrl(wide_url, 0, 0, &parts))
    {
        report_failure("url", GetLastError());
        return 3;
    }
    if (parts.dwHostNameLength == 0 || parts.dwHostNameLength >= 256 || parts.dwUrlPathLength + parts.dwExtraInfoLength >= 2047)
    {
        report_failure("url", ERROR_WINHTTP_INVALID_URL);
        return 3;
    }
    for (DWORD i = 0; i < parts.dwHostNameLength; i++)
        host[i] = parts.lpszHostName[i];
    host[parts.dwHostNameLength] = 0;
    DWORD object_length = 0;
    if (parts.dwUrlPathLength == 0)
        object[object_length++] = L'/';
    for (DWORD i = 0; i < parts.dwUrlPathLength; i++)
        object[object_length++] = parts.lpszUrlPath[i];
    for (DWORD i = 0; i < parts.dwExtraInfoLength && parts.lpszExtraInfo[i] != L'#'; i++)
        object[object_length++] = parts.lpszExtraInfo[i];
    object[object_length] = 0;

    session = WinHttpOpen(USER_AGENT, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    connection = session != NULL ? WinHttpConnect(session, host, parts.nPort, 0) : NULL;
    DWORD flags = parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET request = connection != NULL ? WinHttpOpenRequest(connection, L"GET", object, NULL, WINHTTP_NO_REFERER,
                                                 WINHTTP_DEFAULT_ACCEPT_TYPES, flags)
                                           : NULL;
    if (request != NULL)
    {
        WinHttpSetTimeouts(request, 10000, 10000, 10000, 10000);
        DWORD decompression = WINHTTP_DECOMPRESSION_FLAG_ALL;
        WinHttpSetOption(request, WINHTTP_OPTION_DECOMPRESSION, &decompression, sizeof(decompression));
    }

    DWORD error = send_and_receive(request, NULL, NULL, 0);
    DWORD status = 0;
    size_t length = 0;
    uint64_t total = 0;
    char content_type[256] = "unknown";
    if (error == 0)
        error = query_number(request, WINHTTP_QUERY_STATUS_CODE, &status);
    if (error == 0 && query_text(request, WINHTTP_QUERY_CONTENT_TYPE, WINHTTP_HEADER_NAME_BY_INDEX) == 0)
        copy_text(content_type, sizeof(content_type), header_text, str_len(header_text));
    if (error == 0)
    {
        DWORD size = sizeof(wide_url);
        if (!WinHttpQueryOption(request, WINHTTP_OPTION_URL, wide_url, &size))
            wide_url[0] = 0;
        error = read_body(request, body, BODY_CAP, &length, &total);
    }
    if (request != NULL)
        WinHttpCloseHandle(request);
    if (connection != NULL)
        WinHttpCloseHandle(connection);
    if (session != NULL)
        WinHttpCloseHandle(session);
    if (error != 0)
    {
        report_failure("fetch", error);
        return 3;
    }

    page_info info;
    parse_page(body, length, &info);
    static wchar_t title[256];
    if (MultiByteToWideChar(CP_UTF8, 0, info.title, -1, title, 256) == 0)
        title[0] = 0;

    print("url:     ");
    print_w(wide_url);
    print("\nstatus:  ");
    print_uint(status);
    print("\ntype:    ");
    print(content_type);
    print("\nbytes:   ");
    print_uint(total);
    if (total > length)
    {
        print(" (parsed first ");
        print_uint(length);
        print(")");
    }
    print("\ntitle:   ");
    print_w(title);
    print("\nlinks:   ");
    print_uint(info.links);
    print("\n");
    return 0;
}

void entry(void)
{
    const char* argv[3];
    int argc = get_args(argv, 3);

    uint32_t n = 0;
    if (argc == 2 && parse_u32(argv[1], &n) && n <= MAX_N)
        ExitProcess((UINT)run_local(n));

    if (argc == 2)
    {
        size_t length = str_len(argv[1]);
        if (starts_with_ci(argv[1], length, "http://") || starts_with_ci(argv[1], length, "https://"))
            ExitProcess((UINT)run_url(argv[1]));
    }

    print("usage: 25-http_client <n | url>\n");
    print("  n:   number from 0 to 1000000, decimal or 0x-prefixed hex; tests requests to a local server\n");
    print("  url: http:// or https:// address of a page to fetch and parse\n");
    ExitProcess(1);
}
