#include <Windows.h>
#include "shared_lib.h"

#define GRID_W 24
#define GRID_H 18
#define CELLS (GRID_W * GRID_H)
#define BASE_CELL_SIZE 24
#define BASE_HUD_HEIGHT 32

#define TIMER_ID 1
#define START_INTERVAL 140
#define MIN_INTERVAL 60
#define AUTO_INTERVAL 30
#define TEST_STEPS_PER_TICK 64
#define AUTO_STEP_LIMIT 5000u

enum
{
    DIR_UP,
    DIR_RIGHT,
    DIR_DOWN,
    DIR_LEFT
};

typedef enum
{
    STATE_RUNNING,
    STATE_PAUSED,
    STATE_OVER,
    STATE_WON
} game_state;

typedef enum
{
    MODE_PLAY,
    MODE_AUTO,
    MODE_TEST
} run_mode;

typedef enum
{
    BRUSH_HUD,
    BRUSH_FIELD_A,
    BRUSH_FIELD_B,
    BRUSH_BODY,
    BRUSH_HEAD,
    BRUSH_FOOD,
    BRUSH_COUNT
} brush_id;

typedef struct
{
    uint8_t x;
    uint8_t y;
} cell;

typedef struct
{
    cell body[CELLS];
    int head;
    int length;
    uint8_t occupied[GRID_H][GRID_W];
    int direction;
    int queue[2];
    int queued;
    cell food;
    uint32_t rng;
    uint32_t score;
    uint32_t steps;
    uint32_t trace;
    game_state state;
} game;

static const int delta_x[4] = { 0, 1, 0, -1 };
static const int delta_y[4] = { -1, 0, 1, 0 };
static const COLORREF brush_colors[BRUSH_COUNT] = {
    RGB(24, 26, 32), RGB(38, 42, 52), RGB(43, 47, 58), RGB(76, 175, 80), RGB(165, 230, 120), RGB(229, 83, 75)
};

static game g_game;
static run_mode g_mode;
static uint32_t g_seed;
static uint32_t g_best;
static int g_cell_size;
static int g_hud_height;
static UINT g_interval;
static HBRUSH g_brushes[BRUSH_COUNT];
static HFONT g_hud_font;
static HFONT g_big_font;

static uint32_t next_random(uint32_t* state)
{
    *state ^= *state << 13;
    *state ^= *state >> 17;
    *state ^= *state << 5;
    return *state;
}

static cell body_cell(const game* s, int index)
{
    return s->body[(s->head - index + CELLS) % CELLS];
}

static int place_food(game* s)
{
    int empty = CELLS - s->length;
    if (empty <= 0)
        return 0;

    int target = (int)(next_random(&s->rng) % (uint32_t)empty);
    for (int y = 0; y < GRID_H; y++)
    {
        for (int x = 0; x < GRID_W; x++)
        {
            if (s->occupied[y][x])
                continue;
            if (target-- == 0)
            {
                s->food.x = (uint8_t)x;
                s->food.y = (uint8_t)y;
                return 1;
            }
        }
    }
    return 0;
}

NOINLINE void game_reset(game* s, uint32_t seed)
{
    memset(s, 0, sizeof(*s));
    s->rng = seed * 2654435761u + 0x6D2B79F5u;
    if (s->rng == 0)
        s->rng = 1;
    s->trace = 2166136261u;

    for (int i = 0; i < 3; i++)
    {
        cell c = { (uint8_t)(GRID_W / 2 - 2 + i), (uint8_t)(GRID_H / 2) };
        s->body[i] = c;
        s->occupied[c.y][c.x] = 1;
    }
    s->head = 2;
    s->length = 3;
    s->direction = DIR_RIGHT;
    s->state = STATE_RUNNING;
    place_food(s);
}

/* Keeps at most two turns. A turn to the same or the opposite direction is ignored. */
static void game_queue_direction(game* s, int direction)
{
    int last = s->queued > 0 ? s->queue[s->queued - 1] : s->direction;
    if (direction == last || direction == (last + 2) % 4 || s->queued == 2)
        return;
    s->queue[s->queued++] = direction;
}

/* The tail cell is free when the snake does not grow, because the tail moves in the same step. */
static int is_blocked(const game* s, int x, int y, int growing)
{
    if (x < 0 || y < 0 || x >= GRID_W || y >= GRID_H)
        return 1;
    if (!s->occupied[y][x])
        return 0;
    cell tail = body_cell(s, s->length - 1);
    return growing || tail.x != x || tail.y != y;
}

NOINLINE void game_step(game* s)
{
    if (s->state != STATE_RUNNING)
        return;

    if (s->queued > 0)
    {
        s->direction = s->queue[0];
        s->queue[0] = s->queue[1];
        s->queued--;
    }

    cell head = body_cell(s, 0);
    int x = head.x + delta_x[s->direction];
    int y = head.y + delta_y[s->direction];
    int growing = x == s->food.x && y == s->food.y;
    if (is_blocked(s, x, y, growing))
    {
        s->state = STATE_OVER;
        return;
    }

    if (!growing)
    {
        cell tail = body_cell(s, s->length - 1);
        s->occupied[tail.y][tail.x] = 0;
        s->length--;
    }
    s->head = (s->head + 1) % CELLS;
    s->body[s->head].x = (uint8_t)x;
    s->body[s->head].y = (uint8_t)y;
    s->occupied[y][x] = 1;
    s->length++;
    s->steps++;
    s->trace = (s->trace ^ (uint32_t)(x | y << 8)) * 16777619u;

    if (growing)
    {
        s->score += 10;
        if (!place_food(s))
            s->state = STATE_WON;
    }
}

/* Counts the free cells that the head can reach from (x, y). Stops at `limit`. */
NOINLINE int reachable_cells(const game* s, int x, int y, int growing, int limit)
{
    static uint8_t seen[GRID_H][GRID_W];
    static cell queue[CELLS];
    memset(seen, 0, sizeof(seen));

    int read = 0, write = 0;
    seen[y][x] = 1;
    queue[write].x = (uint8_t)x;
    queue[write].y = (uint8_t)y;
    write++;
    while (read < write && write < limit)
    {
        cell c = queue[read++];
        for (int d = 0; d < 4; d++)
        {
            int nx = c.x + delta_x[d];
            int ny = c.y + delta_y[d];
            if (is_blocked(s, nx, ny, growing) || seen[ny][nx])
                continue;
            seen[ny][nx] = 1;
            queue[write].x = (uint8_t)nx;
            queue[write].y = (uint8_t)ny;
            write++;
        }
    }
    return write;
}

/* Moves toward the food, but only into an area that has space for the whole body. */
NOINLINE int choose_direction(const game* s)
{
    cell head = body_cell(s, 0);
    int best = -1, best_safe = 0, best_distance = 0, best_space = 0;

    for (int d = 0; d < 4; d++)
    {
        if (d == (s->direction + 2) % 4)
            continue;
        int x = head.x + delta_x[d];
        int y = head.y + delta_y[d];
        int growing = x == s->food.x && y == s->food.y;
        if (is_blocked(s, x, y, growing))
            continue;

        int space = reachable_cells(s, x, y, growing, s->length + 1);
        int safe = space > s->length;
        int distance = (x > s->food.x ? x - s->food.x : s->food.x - x) + (y > s->food.y ? y - s->food.y : s->food.y - y);
        int better;
        if (best < 0)
            better = 1;
        else if (safe != best_safe)
            better = safe;
        else if (safe)
            better = distance < best_distance;
        else
            better = space > best_space;

        if (better)
        {
            best = d;
            best_safe = safe;
            best_distance = distance;
            best_space = space;
        }
    }
    return best >= 0 ? best : s->direction;
}

static UINT play_interval(const game* s)
{
    int interval = START_INTERVAL - (int)(s->score / 10) * 3;
    return (UINT)(interval < MIN_INTERVAL ? MIN_INTERVAL : interval);
}

static void print_result(const game* s)
{
    print("seed ");
    print_uint(g_seed);
    print(": score ");
    print_uint(s->score);
    print(", length ");
    print_uint((uint64_t)s->length);
    print(", steps ");
    print_uint(s->steps);
    print(", result ");
    print(s->state == STATE_OVER ? "game over" : s->state == STATE_WON ? "won" : "step limit");
    print(", trace ");
    print_hex(s->trace, 8);
    print("\n");
}

static void fill_cell(HDC dc, int x, int y, int inset, HBRUSH brush)
{
    RECT r = { x * g_cell_size + inset, g_hud_height + y * g_cell_size + inset,
               (x + 1) * g_cell_size - inset, g_hud_height + (y + 1) * g_cell_size - inset };
    FillRect(dc, &r, brush);
}

static void draw_game(HDC dc, const RECT* client)
{
    RECT hud = { 0, 0, client->right, g_hud_height };
    FillRect(dc, &hud, g_brushes[BRUSH_HUD]);
    for (int y = 0; y < GRID_H; y++)
    {
        for (int x = 0; x < GRID_W; x++)
            fill_cell(dc, x, y, 0, g_brushes[(x + y) % 2 ? BRUSH_FIELD_B : BRUSH_FIELD_A]);
    }

    int inset = g_cell_size / 12;
    for (int i = g_game.length - 1; i >= 0; i--)
    {
        cell c = body_cell(&g_game, i);
        fill_cell(dc, c.x, c.y, inset, g_brushes[i == 0 ? BRUSH_HEAD : BRUSH_BODY]);
    }

    if (g_game.state != STATE_WON)
    {
        HGDIOBJ old_brush = SelectObject(dc, g_brushes[BRUSH_FOOD]);
        HGDIOBJ old_pen = SelectObject(dc, GetStockObject(NULL_PEN));
        int left = g_game.food.x * g_cell_size;
        int top = g_hud_height + g_game.food.y * g_cell_size;
        Ellipse(dc, left + inset * 2, top + inset * 2, left + g_cell_size - inset * 2 + 1, top + g_cell_size - inset * 2 + 1);
        SelectObject(dc, old_pen);
        SelectObject(dc, old_brush);
    }

    char text[128];
    static const char* const mode_names[] = { "", "   [auto]", "   [test]" };
    wsprintfA(text, "Score %u   Length %d   Best %u%s", g_game.score, g_game.length, g_best, mode_names[g_mode]);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(230, 230, 230));
    HGDIOBJ old_font = SelectObject(dc, g_hud_font);
    RECT hud_text = { g_cell_size / 2, 0, client->right, g_hud_height };
    DrawTextA(dc, text, -1, &hud_text, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    const char* overlay = NULL;
    if (g_game.state == STATE_PAUSED)
        overlay = "Paused - press P";
    else if (g_game.state == STATE_OVER)
        overlay = g_mode == MODE_PLAY ? "Game over - press R" : "Game over";
    else if (g_game.state == STATE_WON)
        overlay = g_mode == MODE_PLAY ? "Board full - press R" : "Board full";
    else if (g_mode != MODE_PLAY && g_game.steps >= AUTO_STEP_LIMIT)
        overlay = "Step limit";
    if (overlay != NULL)
    {
        RECT field = { 0, g_hud_height, client->right, client->bottom };
        SelectObject(dc, g_big_font);
        SetTextColor(dc, RGB(255, 255, 255));
        DrawTextA(dc, overlay, -1, &field, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    SelectObject(dc, old_font);
}

static void on_paint(HWND window)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(window, &ps);
    RECT client;
    GetClientRect(window, &client);

    HDC buffer = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, client.right, client.bottom);
    HGDIOBJ old_bitmap = SelectObject(buffer, bitmap);
    draw_game(buffer, &client);
    BitBlt(dc, 0, 0, client.right, client.bottom, buffer, 0, 0, SRCCOPY);
    SelectObject(buffer, old_bitmap);
    DeleteObject(bitmap);
    DeleteDC(buffer);

    EndPaint(window, &ps);
}

static void on_timer(HWND window)
{
    int steps = g_mode == MODE_TEST ? TEST_STEPS_PER_TICK : 1;
    for (int i = 0; i < steps && g_game.state == STATE_RUNNING; i++)
    {
        if (g_mode != MODE_PLAY)
        {
            if (g_game.steps >= AUTO_STEP_LIMIT)
                break;
            g_game.queued = 0;
            game_queue_direction(&g_game, choose_direction(&g_game));
        }
        game_step(&g_game);
    }
    if (g_game.score > g_best)
        g_best = g_game.score;

    if (g_mode == MODE_PLAY)
    {
        UINT interval = play_interval(&g_game);
        if (interval != g_interval)
        {
            g_interval = interval;
            SetTimer(window, TIMER_ID, g_interval, NULL);
        }
    }
    else if (g_game.state != STATE_RUNNING || g_game.steps >= AUTO_STEP_LIMIT)
    {
        KillTimer(window, TIMER_ID);
        print_result(&g_game);
        if (g_mode == MODE_TEST)
        {
            DestroyWindow(window);
            return;
        }
    }
    InvalidateRect(window, NULL, FALSE);
}

static void on_key(HWND window, WPARAM key)
{
    if (key == VK_ESCAPE)
    {
        DestroyWindow(window);
        return;
    }
    if (g_mode != MODE_PLAY)
        return;

    switch (key)
    {
    case VK_UP:
    case 'W':
        game_queue_direction(&g_game, DIR_UP);
        break;
    case VK_RIGHT:
    case 'D':
        game_queue_direction(&g_game, DIR_RIGHT);
        break;
    case VK_DOWN:
    case 'S':
        game_queue_direction(&g_game, DIR_DOWN);
        break;
    case VK_LEFT:
    case 'A':
        game_queue_direction(&g_game, DIR_LEFT);
        break;
    case 'P':
        if (g_game.state == STATE_RUNNING || g_game.state == STATE_PAUSED)
            g_game.state = g_game.state == STATE_RUNNING ? STATE_PAUSED : STATE_RUNNING;
        break;
    case 'R':
        game_reset(&g_game, g_seed + g_game.steps);
        g_interval = play_interval(&g_game);
        SetTimer(window, TIMER_ID, g_interval, NULL);
        break;
    default:
        return;
    }
    InvalidateRect(window, NULL, FALSE);
}

static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    switch (message)
    {
    case WM_CREATE:
        for (int i = 0; i < BRUSH_COUNT; i++)
            g_brushes[i] = CreateSolidBrush(brush_colors[i]);
        g_interval = g_mode == MODE_PLAY ? play_interval(&g_game) : AUTO_INTERVAL;
        SetTimer(window, TIMER_ID, g_mode == MODE_TEST ? USER_TIMER_MINIMUM : g_interval, NULL);
        return 0;
    case WM_TIMER:
        if (wparam == TIMER_ID)
            on_timer(window);
        return 0;
    case WM_KEYDOWN:
        on_key(window, wparam);
        return 0;
    case WM_KILLFOCUS:
        if (g_mode == MODE_PLAY && g_game.state == STATE_RUNNING)
        {
            g_game.state = STATE_PAUSED;
            InvalidateRect(window, NULL, FALSE);
        }
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        on_paint(window);
        return 0;
    case WM_DESTROY:
        KillTimer(window, TIMER_ID);
        for (int i = 0; i < BRUSH_COUNT; i++)
            DeleteObject(g_brushes[i]);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(window, message, wparam, lparam);
}

static void show_usage(int own_console)
{
    static const char usage[] =
        "usage: 24-snake [seed] [auto|test]\n"
        "  seed: 32-bit unsigned number, decimal or 0x-prefixed hex\n"
        "  auto: the computer plays\n"
        "  test: the computer plays fast, prints the result and exits\n";
    if (own_console)
        MessageBoxA(NULL, usage, "Snake", MB_OK | MB_ICONINFORMATION);
    else
        print(usage);
}

static HFONT create_font(int points, int dpi, int weight)
{
    return CreateFontA(-MulDiv(points, dpi, 72), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
}

void entry(void)
{
    const char* argv[4];
    int argc = get_args(argv, 4);

    /* A console that has only this process was made for it, for example on a start from Explorer. Close it. */
    DWORD processes[2];
    int own_console = GetConsoleProcessList(processes, 2) == 1;
    if (own_console)
        FreeConsole();

    g_seed = GetTickCount();
    g_mode = MODE_PLAY;
    if (argc >= 2 && !parse_u32(argv[1], &g_seed))
        argc = 0;
    if (argc == 3)
    {
        if (str_eq(argv[2], "auto"))
            g_mode = MODE_AUTO;
        else if (str_eq(argv[2], "test"))
            g_mode = MODE_TEST;
        else
            argc = 0;
    }
    if (argc < 1 || argc > 3)
    {
        show_usage(own_console);
        ExitProcess(1);
    }

    SetProcessDPIAware();
    HDC screen = GetDC(NULL);
    int dpi = GetDeviceCaps(screen, LOGPIXELSX);
    ReleaseDC(NULL, screen);
    g_cell_size = MulDiv(BASE_CELL_SIZE, dpi, 96);
    g_hud_height = MulDiv(BASE_HUD_HEIGHT, dpi, 96);
    g_hud_font = create_font(11, dpi, FW_NORMAL);
    g_big_font = create_font(22, dpi, FW_BOLD);

    game_reset(&g_game, g_seed);

    HINSTANCE instance = GetModuleHandleA(NULL);
    WNDCLASSEXA window_class = { sizeof(window_class) };
    window_class.lpfnWndProc = window_proc;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursorW(NULL, IDC_ARROW);
    window_class.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    window_class.lpszClassName = "SnakeSampleWindow";
    if (!RegisterClassExA(&window_class))
        ExitProcess(2);

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT frame = { 0, 0, GRID_W * g_cell_size, g_hud_height + GRID_H * g_cell_size };
    AdjustWindowRect(&frame, style, FALSE);
    HWND window = CreateWindowExA(0, window_class.lpszClassName, "Snake", style, CW_USEDEFAULT, CW_USEDEFAULT,
                                  frame.right - frame.left, frame.bottom - frame.top, NULL, NULL, instance, NULL);
    if (window == NULL)
        ExitProcess(2);
    ShowWindow(window, g_mode == MODE_TEST ? SW_SHOWNOACTIVATE : SW_SHOW);
    UpdateWindow(window);

    MSG message;
    while (GetMessageA(&message, NULL, 0, 0) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }

    DeleteObject(g_hud_font);
    DeleteObject(g_big_font);
    ExitProcess((UINT)message.wParam);
}
