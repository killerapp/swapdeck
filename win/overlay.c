/* The overlay's window, its readings of this computer, and starting and stopping it.
 *
 * It is a layered window: the picture is drawn by the CPU into a bitmap and handed to Windows, and
 * only when what it says has changed. Nothing here makes a graphics device, so it holds no memory
 * on the card and asks it for no work of its own. */
#include <stdint.h>
#include <stddef.h>

/* What sd_overlay_poll says happened, one at a time and in this order. */
enum { SD_NOTHING, SD_MOVED, SD_YES, SD_NO, SD_PICKED, SD_CLOSED };

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
/* The kernel's graphics calls, which Task Manager's numbers come from too. gdi32 has them. */
typedef LONG NTSTATUS;
#include <d3dkmthk.h>
#include <math.h>
#include <tlhelp32.h>
#include <wchar.h>

static const wchar_t CLASS_NAME[] = L"swapdeck.overlay";

static HWND s_wnd;
static unsigned s_events;               /* a bit for each that poll has yet to tell */
static int s_size = 1;                 /* 0 small, 1 medium, 2 large */
static int s_x, s_y, s_right;          /* a top corner: the right one when s_right */
enum { TEXT = 8192 };
static wchar_t s_text[TEXT];
static int s_stale;
static int s_left = -1;                 /* of a timed pause, in thousandths, or -1 */
static POINT s_grab;                   /* where a drag began, and the window then */
static RECT s_from;

/* The last readings, and card use at the last PAST readings, newest at the end. */
enum { PAST = 30 };
static int32_t s_now[5] = { -1, -1, -1, -1, -1 };
static int32_t s_past[PAST];

static const int FONT_PX[3] = { 15, 19, 26 };
/* The strip's height for a size of text. */
static int tall(int px) { return px * 17 / 10; }
/* The most room a model's name takes, in heights of text. */
enum { NAME_EM = 9 };
/* The share of the card's memory from which its meter stands out. */
#define FULL 0.9f

enum { MENU_OPEN = 1, MENU_SMALL, MENU_MEDIUM, MENU_LARGE, MENU_HIDE, MENU_LINES = 100 };

/* The menu's lines from sd_overlay_menu, and which one was picked. */
static wchar_t s_menu[2048];
static int s_picked;

/* The question on screen: its thread, or 0, and which question it is. Answers come as ANSWER with
 * that number, so one to a question taken away counts for nothing. */
enum { ANSWER = WM_APP, TRAY };
static HANDLE s_asker;
static DWORD s_asker_id;
static WPARAM s_question;
static int s_unask;
static wchar_t s_words[1024];

/* The icon beside the clock: whether it is there, and the message Explorer sends when it has started
 * again and lost it. */
static BOOL s_in_tray;
static UINT s_explorer;
static NOTIFYICONDATAW s_tray;

static BOOL launch(const wchar_t *args) {
    wchar_t path[1024], line[1100];
    DWORD n = GetModuleFileNameW(NULL, path, 1024);
    if (n == 0 || n >= 1024) return FALSE;
    swprintf(line, 1100, L"\"%ls\"%ls", path, args);
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessW(path, line, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) return FALSE;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return TRUE;
}

/* Starts this program's file again with the options this process was given. After an update that file
 * is the new version: Windows remembers the name a program was started by, not where its file went. */
int32_t sd_overlay_again(void) {
    static wchar_t path[1024], line[8192];
    const wchar_t *rest = GetCommandLineW();
    if (*rest == L'"') { rest++; while (*rest && *rest != L'"') rest++; if (*rest) rest++; }
    else while (*rest && *rest != L' ' && *rest != L'\t') rest++;
    DWORD n = GetModuleFileNameW(NULL, path, 1024);
    if (n == 0 || n >= 1024 || swprintf(line, 8192, L"\"%ls\"%ls", path, rest) < 0) return 0;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessW(path, line, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) return 0;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 1;
}

static void open_swapdeck(void) {
    HWND w = FindWindowW(NULL, L"swapdeck");
    if (!w) { launch(L""); return; }
    if (IsIconic(w)) ShowWindow(w, SW_RESTORE);
    SetForegroundWindow(w);
}

/* Takes the corner nearest a side of the screen, so the text grows away from that side. */
static void note_place(void) {
    RECT r;
    MONITORINFO mi;
    GetWindowRect(s_wnd, &r);
    mi.cbSize = sizeof mi;
    GetMonitorInfoW(MonitorFromWindow(s_wnd, MONITOR_DEFAULTTONEAREST), &mi);
    s_right = r.left + r.right > mi.rcMonitor.left + mi.rcMonitor.right;
    s_x = s_right ? r.right : r.left;
    s_y = r.top;
}

/* Adds s_menu's lines to `m`. */
static void add_lines(HMENU m) {
    static wchar_t copy[2048];
    HMENU sub = NULL;
    int id = MENU_LINES;
    wcscpy(copy, s_menu);
    for (wchar_t *line = copy, *end; (end = wcschr(line, L'\n')); line = end + 1, id++) {
        *end = 0;
        if (!*line) { AppendMenuW(m, MF_SEPARATOR, 0, NULL); continue; }
        int inner = *line == L'\t', grey = *line == L'!';
        const wchar_t *text = line + (inner || grey);
        /* A line followed by inner ones opens them. */
        if (!inner && end[1] == L'\t' && (sub = CreatePopupMenu())) { AppendMenuW(m, MF_POPUP, (UINT_PTR)sub, text); continue; }
        AppendMenuW(inner && sub ? sub : m, MF_STRING | (grey ? MF_GRAYED : 0), id, text);
    }
}

static void show_menu(void) {
    HMENU m = CreatePopupMenu();
    POINT p;
    add_lines(m);
    if (s_menu[0]) AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, MENU_OPEN, L"Open swapdeck");
    /* In bold, as it is what a double click does. */
    SetMenuDefaultItem(m, MENU_OPEN, FALSE);
    HMENU sizes = CreatePopupMenu();
    if (sizes) {
        AppendMenuW(sizes, MF_STRING | (s_size == 0 ? MF_CHECKED : 0), MENU_SMALL, L"Small");
        AppendMenuW(sizes, MF_STRING | (s_size == 1 ? MF_CHECKED : 0), MENU_MEDIUM, L"Medium");
        AppendMenuW(sizes, MF_STRING | (s_size == 2 ? MF_CHECKED : 0), MENU_LARGE, L"Large");
        AppendMenuW(m, MF_POPUP, (UINT_PTR)sizes, L"Size");
    }
    AppendMenuW(m, MF_STRING, MENU_HIDE, L"Turn off the overlay");
    GetCursorPos(&p);
    /* A menu only closes on a click elsewhere if its owner is in front. */
    SetForegroundWindow(s_wnd);
    int pick = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, p.x, p.y, 0, s_wnd, NULL);
    /* Windows asks for this after a menu from the tray, or the next one can close at once. */
    PostMessageW(s_wnd, WM_NULL, 0, 0);
    DestroyMenu(m);
    if (pick == MENU_OPEN) open_swapdeck();
    if (pick >= MENU_SMALL && pick <= MENU_LARGE) {
        s_size = pick - MENU_SMALL;
        s_stale = 1;
        s_events |= 1u << SD_MOVED;
    }
    if (pick == MENU_HIDE) s_events |= 1u << SD_CLOSED;
    if (pick >= MENU_LINES) { s_picked = pick - MENU_LINES; s_events |= 1u << SD_PICKED; }
}

/* How near an edge a dragged strip is taken the rest of the way, at 96 dots an inch. */
enum { SNAP = 12 };

/* `at`, or `edge` if it is within `near` of it. */
static int snap(int at, int edge, int within) { return at - edge <= within && edge - at <= within ? edge : at; }

/* Moves (x, y) onto a side of the screen, or of what the taskbar leaves of it, when close. */
static void to_edges(HWND w, int *x, int *y) {
    RECT r;
    MONITORINFO mi;
    GetWindowRect(w, &r);
    int wide = r.right - r.left, high = r.bottom - r.top;
    RECT at = { *x, *y, *x + wide, *y + high };
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoW(MonitorFromRect(&at, MONITOR_DEFAULTTONEAREST), &mi)) return;
    UINT dpi = GetDpiForWindow(w);
    int within = MulDiv(SNAP, dpi ? (int)dpi : 96, 96);
    const RECT *edges[2] = { &mi.rcWork, &mi.rcMonitor };
    for (int i = 0; i < 2; i++) {
        *x = snap(snap(*x, edges[i]->left, within), edges[i]->right - wide, within);
        *y = snap(snap(*y, edges[i]->top, within), edges[i]->bottom - high, within);
    }
}

static LRESULT CALLBACK on_message(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (s_explorer && msg == s_explorer) { s_in_tray = FALSE; return 0; }
    switch (msg) {
    case TRAY:
        if (lp == WM_LBUTTONUP) open_swapdeck();
        if (lp == WM_RBUTTONUP) show_menu();
        return 0;
    case WM_LBUTTONDOWN:
        GetCursorPos(&s_grab);
        GetWindowRect(w, &s_from);
        SetCapture(w);
        return 0;
    case WM_MOUSEMOVE:
        if (GetCapture() == w) {
            POINT p;
            GetCursorPos(&p);
            int x = s_from.left + p.x - s_grab.x, y = s_from.top + p.y - s_grab.y;
            to_edges(w, &x, &y);
            SetWindowPos(w, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            note_place();
        }
        return 0;
    case WM_LBUTTONUP:
        if (GetCapture() == w) { ReleaseCapture(); s_events |= 1u << SD_MOVED; }
        return 0;
    case WM_LBUTTONDBLCLK: open_swapdeck(); return 0;
    /* Not in the middle of a drag. */
    case WM_RBUTTONUP: if (GetCapture() != w) show_menu(); return 0;
    case ANSWER:
        CloseHandle(s_asker);
        s_asker = NULL;
        if (wp == s_question && !s_unask) s_events |= 1u << (lp == IDYES ? SD_YES : SD_NO);
        s_unask = 0;
        return 0;
    case WM_SETCURSOR: SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_SIZEALL)); return TRUE;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_DPICHANGED: case WM_DISPLAYCHANGE: s_stale = 1; return 0;
    case WM_CLOSE: s_events |= 1u << SD_CLOSED; return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

static HFONT font(int px, int weight) {
    return CreateFontW(-px, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
}

/* A picture being drawn, 0xRRGGBB a pixel. */
typedef struct { uint32_t *bits; int w, h; } Canvas;

/* How much of the pixel (x, y) a rounded box covers, 0 to 1. */
static float cover(int x, int y, float left, float top, float w, float h, float radius) {
    float dx = fabsf(x + 0.5f - left - w / 2) - w / 2 + radius;
    float dy = fabsf(y + 0.5f - top - h / 2) - h / 2 + radius;
    float out = sqrtf((dx > 0 ? dx * dx : 0) + (dy > 0 ? dy * dy : 0));
    float in = dx > dy ? dx : dy;
    float c = 0.5f - (out + (in < 0 ? in : 0) - radius);
    return c < 0 ? 0 : c > 1 ? 1 : c;
}

static uint32_t mix(uint32_t under, uint32_t over, float a) {
    uint32_t out = 0;
    for (int s = 0; s < 24; s += 8) {
        float u = (float)(under >> s & 255), o = (float)(over >> s & 255);
        out |= (uint32_t)(u + (o - u) * a + 0.5f) << s;
    }
    return out;
}

static void box(Canvas c, float x, float y, float w, float h, float radius, uint32_t color) {
    if (!c.bits || w <= 0 || h <= 0) return;
    if (radius > w / 2) radius = w / 2;
    if (radius > h / 2) radius = h / 2;
    /* Text drawn so far has to land before the pixels are touched directly. */
    GdiFlush();
    for (int py = (int)y > 0 ? (int)y : 0; py < c.h && py < y + h; py++)
        for (int px = (int)x > 0 ? (int)x : 0; px < c.w && px < x + w; px++) {
            uint32_t *p = &c.bits[py * c.w + px];
            *p = mix(*p, color, cover(px, py, x, y, w, h, radius));
        }
}

enum { BACK = 0x141417, TRACK = 0x34343b, LIGHT = 0xe4e4e7, BLUE = 0x338ced, GREEN = 0x4ade80, AMBER = 0xfbbf24, GREY = 0x71717a };

/* swapdeck's mark: a deck of three cards seen from the side, the middle one sliding out. */
static void logo(Canvas c, float x, float y, float size) {
    float bar = size * 0.22f, gap = size * 0.17f, wide = size * 0.74f;
    box(c, x, y, wide, bar, bar / 2, LIGHT);
    box(c, x + size - wide, y + bar + gap, wide, bar, bar / 2, BLUE);
    box(c, x, y + 2 * (bar + gap), wide, bar, bar / 2, LIGHT);
}

/* A slot holds something that changes, and keeps its width while it does. It is `17 shown 19 other
 * 19 other 20`: as wide as the widest of them. 17 is for numbers, which sit on the right and never
 * get narrower than they have been. 18 is for words, which sit on the left: their room is as wide as
 * the widest of the others, and what is shown is cut with "…" if it doesn't fit. */
enum { SLOT_RIGHT = 17, SLOT_LEFT, SLOT_OR, SLOT_END, SLOTS = 20 };
static int s_widest[SLOTS];

/* Draws `text` from `x` up to the end or the slot's next mark, or only measures it when `c` has nowhere
 * to draw. Gives the x it ended at and leaves `text` there. Bytes below 4 change the ink:
 * 1 quiet, 2 strong, 3 amber. Or they are a picture: 4 the logo, 5 card use lately, 6 its
 * memory, 14 to 16 a green, amber or grey dot. A tab is a line between groups. 7 cuts the text that
 * follows to NAME_EM, and 8 is that much room. Text is cut at `end`, too, unless it is 0. */
static int lay_out(HDC dc, HFONT quiet, HFONT strong, int px, Canvas c, const wchar_t **text, int x, int end) {
    int h = tall(px), draw = c.bits != NULL, slot = 0, capped = 0;
    const wchar_t *p = *text;
    while (*p && *p != SLOT_OR && *p != SLOT_END) {
        if (*p == SLOT_RIGHT || *p == SLOT_LEFT) {
            int right = *p == SLOT_RIGHT, n = slot < SLOTS ? slot++ : SLOTS - 1;
            const wchar_t *shown = p + 1;
            int own = 0, widest = right ? s_widest[n] : 0, others = 0;
            do {
                p++;
                int first = p == shown;
                int wide = lay_out(dc, quiet, strong, px, (Canvas){ NULL, 0, 0 }, &p, 0, 0);
                if (first) own = wide;
                else others = 1;
                if ((right || !first) && wide > widest) widest = wide;
            } while (*p == SLOT_OR);
            if (*p) p++;
            if (!right && !others) widest = own;
            s_widest[n] = widest;
            lay_out(dc, quiet, strong, px, c, &shown, right ? x + widest - own : x, right ? 0 : x + widest);
            x += widest;
            continue;
        }
        if (*p == 1) { SelectObject(dc, quiet); SetTextColor(dc, RGB(176, 176, 184)); p++; continue; }
        if (*p == 2) { SelectObject(dc, strong); SetTextColor(dc, RGB(255, 255, 255)); p++; continue; }
        if (*p == 3) { SelectObject(dc, strong); SetTextColor(dc, RGB(251, 191, 36)); p++; continue; }
        if (*p == L'\t') {
            x += px * 3 / 4;
            box(c, (float)x, h * 0.28f, px / 16.0f + 0.5f, h * 0.44f, 0, 0x3f3f46);
            x += px * 3 / 4 + 1;
            p++;
            continue;
        }
        if (*p == 7) { capped = 1; p++; continue; }
        if (*p == 8) { x += px * NAME_EM; p++; continue; }
        if (*p == 4) {
            float size = px * 0.95f;
            logo(c, (float)x, (h - size) / 2, size);
            x += px;
            p++;
            continue;
        }
        if (*p == 5) {
            float step = px / 8.0f, high = px * 1.05f, foot = (h + high) / 2;
            for (int i = 0; i < PAST; i++) {
                float up = high * s_past[i] / 100;
                box(c, x + i * step, foot - 1, step * 0.72f, 1, 0, TRACK);
                box(c, x + i * step, foot - up, step * 0.72f, up, 0, BLUE);
            }
            x += (int)(PAST * step);
            p++;
            continue;
        }
        if (*p == 6) {
            float wide = px * 3.0f, high = px * 0.32f, top = (h - high) / 2;
            float full = s_now[3] > 0 && s_now[2] > 0 ? (float)s_now[2] / s_now[3] : 0;
            float fill = wide * (full > 1 ? 1 : full);
            box(c, (float)x, top, wide, high, high / 2, TRACK);
            box(c, (float)x, top, full > 0 && fill < high ? high : fill, high, high / 2, full >= FULL ? AMBER : BLUE);
            x += (int)wide;
            p++;
            continue;
        }
        if (*p >= 14 && *p <= 16) {
            float size = px * 0.42f;
            box(c, (float)x, (h - size) / 2, size, size, size / 2, *p == 14 ? GREEN : *p == 15 ? AMBER : GREY);
            x += px * 3 / 4;
            p++;
            continue;
        }
        int n = 0;
        while (p[n] >= 32) n++;
        if (n == 0) { p++; continue; }
        SIZE sz;
        TEXTMETRICW tm;
        GetTextExtentPoint32W(dc, p, n, &sz);
        GetTextMetricsW(dc, &tm);
        int wide = sz.cx, stop = end;
        if (capped && (!stop || x + px * NAME_EM < stop)) stop = x + px * NAME_EM;
        capped = 0;
        if (stop && x + wide > stop) {
            wide = stop > x ? stop - x : 0;
            RECT cut = { x, (h - tm.tmHeight) / 2, x + wide, h };
            if (draw && wide) DrawTextW(dc, p, n, &cut, DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        } else if (draw) TextOutW(dc, x, (h - tm.tmHeight) / 2, p, n);
        x += wide;
        p += n;
    }
    *text = p;
    return x;
}

/* Draws or measures the whole strip. */
static int lay_out_all(HDC dc, HFONT quiet, HFONT strong, int px, Canvas c) {
    const wchar_t *p = s_text;
    SelectObject(dc, quiet);
    SetTextColor(dc, RGB(176, 176, 184));
    return lay_out(dc, quiet, strong, px, c, &p, px * 3 / 4, 0) + px * 3 / 4;
}

static int paint(void) {
    UINT dpi = GetDpiForWindow(s_wnd);
    int px = MulDiv(FONT_PX[s_size], dpi ? (int)dpi : 96, 96);
    int h = tall(px), ok = 0;
    float radius = px * 0.55f;
    HDC screen = GetDC(NULL);
    HDC dc = CreateCompatibleDC(screen);
    HFONT quiet = font(px, FW_NORMAL), strong = font(px, FW_SEMIBOLD);
    HGDIOBJ old_font = SelectObject(dc, quiet);
    /* Another size of text, so none of the widths hold. */
    static int last_px;
    if (px != last_px) ZeroMemory(s_widest, sizeof s_widest);
    last_px = px;
    int w = lay_out_all(dc, quiet, strong, px, (Canvas){ NULL, 0, 0 });

    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    uint32_t *bits = NULL;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    if (bmp && bits) {
        HGDIOBJ old_bmp = SelectObject(dc, bmp);
        for (int i = 0; i < w * h; i++) bits[i] = BACK;
        SetBkMode(dc, TRANSPARENT);
        lay_out_all(dc, quiet, strong, px, (Canvas){ bits, w, h });
        if (s_left >= 0) box((Canvas){ bits, w, h }, radius, h - 3.0f, (w - 2 * radius) * s_left / 1000, 2, 1, AMBER);
        GdiFlush();
        /* GDI leaves alpha at 0. Set it, with a hairline edge so the box shows on dark windows too. */
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            /* Only the edge needs working out. */
            if (x > radius && x < w - radius - 1 && y > 0 && y < h - 1) { bits[y * w + x] |= 0xff000000; continue; }
            float a = cover(x, y, 0, 0, (float)w, (float)h, radius);
            float inner = cover(x, y, 1, 1, w - 2.0f, h - 2.0f, radius - 1);
            uint32_t c = mix(0x4a4a52, bits[y * w + x] & 0xffffff, inner);
            bits[y * w + x] = mix(0, c, a) | (uint32_t)(a * 255 + 0.5f) << 24;
        }
        /* Keep it on a screen that is there, without forgetting where the person put it. */
        POINT at = { s_right ? s_x - w : s_x, s_y }, zero = { 0, 0 };
        RECT r = { at.x, at.y, at.x + w, at.y + h };
        MONITORINFO mi;
        mi.cbSize = sizeof mi;
        GetMonitorInfoW(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST), &mi);
        if (at.x + w > mi.rcMonitor.right) at.x = mi.rcMonitor.right - w;
        if (at.x < mi.rcMonitor.left) at.x = mi.rcMonitor.left;
        if (at.y + h > mi.rcMonitor.bottom) at.y = mi.rcMonitor.bottom - h;
        if (at.y < mi.rcMonitor.top) at.y = mi.rcMonitor.top;
        SIZE sz = { w, h };
        BLENDFUNCTION bf = { AC_SRC_OVER, 0, 242, AC_SRC_ALPHA };
        ok = UpdateLayeredWindow(s_wnd, screen, &at, &sz, dc, &zero, 0, &bf, ULW_ALPHA) != 0;
        SelectObject(dc, old_bmp);
    }
    if (bmp) DeleteObject(bmp);
    SelectObject(dc, old_font);
    DeleteObject(quiet);
    DeleteObject(strong);
    DeleteDC(dc);
    ReleaseDC(NULL, screen);
    return ok;
}

/* Opens the window. `size` below 0 means it has never been placed. 0 if it can't, or one is open. */
int32_t sd_overlay_open(int32_t x, int32_t y, int32_t right, int32_t size) {
    if (FindWindowW(CLASS_NAME, NULL)) return 0;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = on_message;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = CLASS_NAME;
    if (!RegisterClassExW(&wc)) return 0;
    if (size < 0) {
        /* The top right, just under where NVIDIA's own overlay sits. */
        RECT work;
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        s_x = work.right - 16;
        s_y = work.top + 56;
        s_right = 1;
    } else {
        s_x = x; s_y = y; s_right = right != 0;
        s_size = size > 2 ? 2 : size;
    }
    s_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, CLASS_NAME,
                            L"swapdeck overlay", WS_POPUP, s_right ? s_x - 1 : s_x, s_y, 1, 1, NULL, NULL, wc.hInstance, NULL);
    if (!s_wnd) return 0;
    ShowWindow(s_wnd, SW_SHOWNOACTIVATE);
    return 1;
}

/* How much of a timed pause is left, in thousandths, or -1. It is drawn at the next show. */
void sd_overlay_countdown(int32_t left) {
    if (left > 1000) left = 1000;
    if (left != s_left) s_stale = 1;
    s_left = left;
}

/* Sets the text (UTF-8) and draws it if it differs. */
void sd_overlay_show(const uint8_t *text, size_t len) {
    static wchar_t next[TEXT];
    int n = len > 0 ? MultiByteToWideChar(CP_UTF8, 0, (const char *)text, (int)len, next, TEXT - 1) : 0;
    next[n] = 0;
    /* With another number of groups the slots mean other things. */
    static int last_groups;
    int groups = 0;
    for (int i = 0; i < n; i++) groups += next[i] == L'\t';
    if (groups != last_groups) ZeroMemory(s_widest, sizeof s_widest);
    last_groups = groups;
    if (s_stale || wcscmp(next, s_text) != 0) {
        wcscpy(s_text, next);
        s_stale = !paint();
    }
    /* Other always-on-top windows can end up over it. */
    SetWindowPos(s_wnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

/* What the menu says between "Open swapdeck" and the sizes. See `Strip.menu`. */
void sd_overlay_menu(const uint8_t *lines, size_t len) {
    int n = len > 0 ? MultiByteToWideChar(CP_UTF8, 0, (const char *)lines, (int)len, s_menu, 2047) : 0;
    s_menu[n] = 0;
}

static DWORD WINAPI ask(void *question) {
    int pick = MessageBoxW(NULL, s_words, L"swapdeck", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2 | MB_TOPMOST | MB_SETFOREGROUND);
    PostMessageW(s_wnd, ANSWER, (WPARAM)question, pick);
    return 0;
}

/* Asks on a thread of its own, so the strip goes on meanwhile. 0 if a question is still up. */
int32_t sd_overlay_ask(const uint8_t *text, size_t len) {
    if (s_asker) return 0;
    s_words[MultiByteToWideChar(CP_UTF8, 0, (const char *)text, (int)len, s_words, 1023)] = 0;
    s_unask = 0;
    s_asker = CreateThread(NULL, 0, ask, (void *)++s_question, 0, &s_asker_id);
    return s_asker != NULL;
}

static BOOL CALLBACK close_question(HWND w, LPARAM unused) {
    (void)unused;
    PostMessageW(w, WM_COMMAND, IDNO, 0);
    return TRUE;
}

/* Takes the question away. */
void sd_overlay_unask(void) {
    s_unask = 1;
    if (s_asker) EnumThreadWindows(s_asker_id, close_question, 0);
}

/* Sleeps until there is input or `wait_ms` has passed, deals with the input, and says what happened.
 * `place` gets x, y, right, size and the menu's line that was picked. */
int32_t sd_overlay_poll(int32_t wait_ms, int32_t *place, size_t len) {
    MSG m;
    if (!s_events) MsgWaitForMultipleObjects(0, NULL, FALSE, (DWORD)wait_ms, QS_ALLINPUT);
    while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
    /* It may not have been on screen yet the last time. */
    if (s_asker && s_unask) EnumThreadWindows(s_asker_id, close_question, 0);
    if (s_stale && s_text[0]) s_stale = !paint();
    if (len >= 5) place[4] = s_picked;
    if (len >= 4) { place[0] = s_x; place[1] = s_y; place[2] = s_right; place[3] = s_size; }
    for (int e = SD_MOVED; e <= SD_CLOSED; e++)
        if (s_events & 1u << e) { s_events &= ~(1u << e); return e; }
    return SD_NOTHING;
}

static HICON make_icon(int size);

/* Puts the icon beside the clock, or changes its words (UTF-8). It says so again after a failure, as
 * Explorer may not be ready yet when Windows starts. */
void sd_overlay_tray(const uint8_t *tip, size_t len) {
    wchar_t next[512];
    int n = len > 0 ? MultiByteToWideChar(CP_UTF8, 0, (const char *)tip, (int)len, next, 511) : 0;
    if (n > 127) n = 127;
    next[n] = 0;
    if (s_in_tray && wcscmp(next, s_tray.szTip) == 0) return;
    if (!s_tray.cbSize) {
        s_tray.cbSize = sizeof s_tray;
        s_tray.hWnd = s_wnd;
        s_tray.uID = 1;
        s_tray.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        s_tray.uCallbackMessage = TRAY;
        s_tray.hIcon = make_icon(GetSystemMetrics(SM_CXSMICON));
        s_explorer = RegisterWindowMessageW(L"TaskbarCreated");
    }
    wcscpy(s_tray.szTip, next);
    s_in_tray = Shell_NotifyIconW(s_in_tray ? NIM_MODIFY : NIM_ADD, &s_tray);
}

void sd_overlay_untray(void) {
    if (s_in_tray) Shell_NotifyIconW(NIM_DELETE, &s_tray);
    if (s_tray.hIcon) DestroyIcon(s_tray.hIcon);
    s_tray.hIcon = NULL;
    s_in_tray = FALSE;
}

/* Puts the strip away or brings it back. The window itself stays, as the icon belongs to it. */
void sd_overlay_hide(int32_t hidden) {
    if (hidden) ShowWindow(s_wnd, SW_HIDE);
    else if (!IsWindowVisible(s_wnd)) ShowWindow(s_wnd, SW_SHOWNOACTIVATE);
}

int32_t sd_overlay_supported(void) { return 1; }
int32_t sd_overlay_alive(void) { return FindWindowW(CLASS_NAME, NULL) != NULL; }
int32_t sd_overlay_start(void) { return sd_overlay_alive() || launch(L" --overlay"); }
int32_t sd_overlay_stop(void) { HWND w = FindWindowW(CLASS_NAME, NULL); return !w || PostMessageW(w, WM_CLOSE, 0, 0); }

/* The graphics cards. The strip is about the one with the most memory of its own; any others, when
 * there are some, show only if asked for. */
enum { MOST_CARDS = 4, MOST_ENGINES = 64 };
typedef struct {
    D3DKMT_HANDLE handle;
    LUID id;
    ULONGLONG memory;
    D3DKMT_ADAPTERADDRESS where;
    ULONG engines, segments;
    /* What engines_busy saw last. */
    struct { LONGLONG ran, at, busy_at; } seen[MOST_ENGINES];
    ULONG turn;
    BOOL warm, scan;
    /* NVIDIA's handle for it, and card_busy's last number. */
    BOOL nv_tried;
    void *nv;
    double before;
} Card;
static Card s_cards[MOST_CARDS];
static int s_count;
static Card *s_card;                    /* the one with the most memory, or NULL */

static BOOL card_info(D3DKMT_HANDLE card, KMTQUERYADAPTERINFOTYPE type, void *data, UINT size) {
    D3DKMT_QUERYADAPTERINFO q;
    ZeroMemory(&q, sizeof q);
    q.hAdapter = card;
    q.Type = type;
    q.pPrivateDriverData = data;
    q.PrivateDriverDataSize = size;
    return D3DKMTQueryAdapterInfo(&q) >= 0;
}

static BOOL statistics(const Card *c, D3DKMT_QUERYSTATISTICS *q) {
    q->AdapterLuid = c->id;
    return D3DKMTQueryStatistics(q) >= 0;
}

/* Cards are numbered by where they sit, as nvidia-smi numbers them. */
static int place_of(const Card *c) {
    return (int)(c->where.BusNumber << 8 | c->where.DeviceNumber << 3 | c->where.FunctionNumber);
}

/* A second card counts from this much memory of its own, so built-in graphics don't. */
#define SECOND_CARD (3ULL << 30)

static void find_card(void) {
    D3DKMT_ADAPTERINFO all[32];
    D3DKMT_ENUMADAPTERS2 list;
    ULONGLONG memory[32];
    BOOL taken[32] = { FALSE };
    int best = -1;
    if (s_card) return;
    ZeroMemory(&list, sizeof list);
    list.NumAdapters = 32;
    list.pAdapters = all;
    if (D3DKMTEnumAdapters2(&list) < 0) return;
    for (ULONG i = 0; i < list.NumAdapters; i++) {
        D3DKMT_ADAPTERTYPE kind;
        D3DKMT_SEGMENTSIZEINFO size;
        ZeroMemory(&kind, sizeof kind);
        ZeroMemory(&size, sizeof size);
        memory[i] = 0;
        if (card_info(all[i].hAdapter, KMTQAITYPE_ADAPTERTYPE, &kind, sizeof kind) && !kind.SoftwareDevice &&
            card_info(all[i].hAdapter, KMTQAITYPE_GETSEGMENTSIZE, &size, sizeof size)) {
            taken[i] = TRUE;
            memory[i] = size.DedicatedVideoMemorySize;
            if (best < 0 || memory[i] > memory[best]) best = (int)i;
        }
    }
    /* The biggest first, so it is kept, then any other card worth showing. */
    for (ULONG k = 0; k <= list.NumAdapters && best >= 0 && s_count < MOST_CARDS; k++) {
        ULONG i = k == 0 ? (ULONG)best : k - 1;
        if (k > 0 && ((int)i == best || !taken[i] || memory[i] < SECOND_CARD)) continue;
        Card c;
        ZeroMemory(&c, sizeof c);
        c.handle = all[i].hAdapter;
        c.id = all[i].AdapterLuid;
        c.memory = memory[i];
        c.before = -1;
        BOOL found = card_info(c.handle, KMTQAITYPE_ADAPTERADDRESS, &c.where, sizeof c.where);
        BOOL again = FALSE;
        for (int j = 0; j < s_count; j++) again |= place_of(&s_cards[j]) == place_of(&c);
        if (k > 0 && (!found || again)) continue;
        D3DKMT_QUERYSTATISTICS q;
        ZeroMemory(&q, sizeof q);
        q.Type = D3DKMT_QUERYSTATISTICS_ADAPTER;
        if (statistics(&c, &q)) {
            c.engines = q.QueryResult.AdapterInformation.NodeCount;
            c.segments = q.QueryResult.AdapterInformation.NbSegments;
        }
        all[i].hAdapter = 0;
        s_cards[s_count++] = c;
    }
    for (ULONG i = 0; i < list.NumAdapters; i++) {
        D3DKMT_CLOSEADAPTER done = { all[i].hAdapter };
        if (done.hAdapter) D3DKMTCloseAdapter(&done);
    }
    if (!s_count) return;
    for (int i = 1; i < s_count; i++)
        for (int j = i; j > 0 && place_of(&s_cards[j]) < place_of(&s_cards[j - 1]); j--) {
            Card t = s_cards[j]; s_cards[j] = s_cards[j - 1]; s_cards[j - 1] = t;
        }
    /* Of two the same size, the one numbered first. */
    s_card = &s_cards[0];
    for (int i = 1; i < s_count; i++) if (s_cards[i].memory > s_card->memory) s_card = &s_cards[i];
}

/* How busy the busiest part of the card was since it was last asked, in %, or -1.
 *
 * A card has a dozen or so engines, most of them always idle, and asking one takes half a
 * millisecond. So the first, which does the drawing and computing on the cards tried, is asked every
 * time, and so is any that worked in the last minute. The others wait their turn, one every other time, and what one did
 * meanwhile is spread over the whole wait, so an engine that works in bursts mustn't be among them.
 *
 * Windows adds a piece of work when it ends, so one second can read 5% and the next 150%. */
static double engines_busy(Card *c) {
    ULONG count = c->engines < MOST_ENGINES ? c->engines : MOST_ENGINES;
    BOOL ask[MOST_ENGINES], known = FALSE;
    double most = 0;
    LARGE_INTEGER rate, start;
    QueryPerformanceFrequency(&rate);
    QueryPerformanceCounter(&start);
    for (ULONG i = 0; i < count; i++)
        ask[i] = i == 0 || c->seen[i].at == 0 || (c->scan && i == c->turn) ||
                 (c->seen[i].busy_at && start.QuadPart - c->seen[i].busy_at < 60 * rate.QuadPart);
    if (c->scan && count) c->turn = (c->turn + 1) % count;
    c->scan = !c->scan;
    for (ULONG i = 0; i < count; i++) {
        D3DKMT_QUERYSTATISTICS q;
        LARGE_INTEGER now;
        if (!ask[i]) { known = TRUE; continue; }
        ZeroMemory(&q, sizeof q);
        q.Type = D3DKMT_QUERYSTATISTICS_NODE;
        q.QueryNode.NodeId = i;
        if (!statistics(c, &q)) return -1;
        QueryPerformanceCounter(&now);
        LONGLONG ran = q.QueryResult.NodeInformation.GlobalInformation.RunningTime.QuadPart;
        if (c->seen[i].at) {
            /* Engines count the time they ran in units of 100 ns. */
            double passed = (double)(now.QuadPart - c->seen[i].at) * 1e7 / (double)rate.QuadPart;
            double busy = passed > 0 ? 100.0 * (double)(ran - c->seen[i].ran) / passed : 0;
            if (busy > most) most = busy;
            if (busy > 0.5) c->seen[i].busy_at = now.QuadPart;
            known = TRUE;
        }
        c->seen[i].ran = ran;
        c->seen[i].at = now.QuadPart;
    }
    if (!known) return -1;
    /* Windows only starts counting once it is asked, so the first difference comes out as 0. */
    if (!c->warm) { c->warm = TRUE; return -1; }
    return most;
}

/* NVIDIA's own number, from the small library that comes with its driver. Windows adds up how long
 * each piece of work held an engine, which can read low when they are many and short. */
typedef struct { uint32_t version, flags; struct { uint32_t present, percent; } use[8]; } NvUse;

static double nvidia_busy(Card *c) {
    typedef void *(__cdecl *Find)(uint32_t);
    typedef int32_t(__cdecl *Start)(void);
    typedef int32_t(__cdecl *List)(void **, uint32_t *);
    typedef int32_t(__cdecl *Bus)(void *, uint32_t *);
    typedef int32_t(__cdecl *Use)(void *, NvUse *);
    static BOOL tried;
    static Bus bus;
    static Use use;
    static void *all[64];
    static uint32_t n;
    if (!tried) {
        tried = TRUE;
        HMODULE lib = LoadLibraryExW(L"nvapi64.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
        Find find = lib ? (Find)(void *)GetProcAddress(lib, "nvapi_QueryInterface") : NULL;
        Start start = find ? (Start)find(0x0150E828) : NULL;
        List list = find ? (List)find(0xE5AC921F) : NULL;
        bus = find ? (Bus)find(0x1BE0B8E5) : NULL;
        use = find ? (Use)find(0x60DED2ED) : NULL;
        if (!(start && list && bus && use && start() == 0 && list(all, &n) == 0)) {
            n = 0;
            if (lib) FreeLibrary(lib);
        }
    }
    if (!c->nv_tried) {
        c->nv_tried = TRUE;
        D3DKMT_ADAPTERADDRESS where;
        uint32_t id;
        ZeroMemory(&where, sizeof where);
        /* The same card as the other readings, when there are several. */
        if (n && card_info(c->handle, KMTQAITYPE_ADAPTERADDRESS, &where, sizeof where))
            for (uint32_t i = 0; i < n && !c->nv; i++)
                if (bus(all[i], &id) == 0 && id == where.BusNumber) c->nv = all[i];
    }
    if (!c->nv) return -1;
    NvUse u;
    ZeroMemory(&u, sizeof u);
    u.version = sizeof u | 1 << 16;
    return use(c->nv, &u) == 0 && (u.use[0].present & 1) ? (double)u.use[0].percent : -1;
}

/* How busy the card is, in %, or -1: the mean of the last two readings, which is steadier. */
static int32_t card_busy(Card *c) {
    double now = nvidia_busy(c);
    if (now < 0) now = engines_busy(c);
    if (now < 0) return -1;
    double mean = c->before < 0 ? now : (c->before + now) / 2;
    c->before = now;
    return mean > 99.5 ? 100 : (int32_t)(mean + 0.5);
}

/* Bytes of the card's own memory in use, by everything or by one process. With `lent` it is the
 * computer's memory that the card uses. */
static ULONGLONG card_used(const Card *c, HANDLE process, BOOL lent) {
    ULONGLONG used = 0;
    for (ULONG i = 0; i < c->segments; i++) {
        D3DKMT_QUERYSTATISTICS q;
        ZeroMemory(&q, sizeof q);
        q.Type = D3DKMT_QUERYSTATISTICS_SEGMENT;
        q.QuerySegment.SegmentId = i;
        /* An aperture is the computer's memory lent to the card. */
        if (!statistics(c, &q) || (q.QueryResult.SegmentInformation.Aperture != 0) != (lent != 0)) continue;
        if (!process) { used += q.QueryResult.SegmentInformation.BytesResident; continue; }
        ZeroMemory(&q, sizeof q);
        q.Type = D3DKMT_QUERYSTATISTICS_PROCESS_SEGMENT;
        q.hProcess = process;
        q.QueryProcessSegment.SegmentId = i;
        if (statistics(c, &q)) used += q.QueryResult.ProcessSegmentInformation.BytesCommitted;
    }
    return used;
}

/* The card's own memory in MiB, or 0 without a card. */
int32_t sd_overlay_card_size(void) { find_card(); return s_card ? (int32_t)(s_card->memory >> 20) : 0; }

/* How many cards there are to show. */
int32_t sd_overlay_cards(void) { find_card(); return s_count; }

/* A card's busy %, °C and memory used in MiB, -1 for what can't be read. */
static void card_readings(Card *c, int32_t *busy, int32_t *heat, int32_t *used) {
    D3DKMT_ADAPTER_PERFDATA perf;
    ZeroMemory(&perf, sizeof perf);
    *busy = card_busy(c);
    *heat = -1;
    if (card_info(c->handle, KMTQAITYPE_ADAPTERPERFDATA, &perf, sizeof perf) && perf.Temperature > 0)
        *heat = (int32_t)((perf.Temperature + 5) / 10);
    *used = (int32_t)(card_used(c, NULL, FALSE) >> 20);
}

/* `out` gets the number of the card the strip is about, then for each other card its number, busy
 * %, °C and memory used. Gives how many others. Nothing is read of them unless this is called. */
int32_t sd_overlay_others(int32_t *out, size_t len) {
    int32_t n = 0;
    find_card();
    if (!s_card || len < 1) return 0;
    out[0] = (int32_t)(s_card - s_cards);
    for (int i = 0; i < s_count && 4 * n + 5 <= (int)len; i++) {
        int32_t *at = out + 1 + 4 * n;
        if (&s_cards[i] == s_card) continue;
        at[0] = i;
        card_readings(&s_cards[i], at + 1, at + 2, at + 3);
        n++;
    }
    return n;
}

static unsigned long long ticks(FILETIME t) { return (unsigned long long)t.dwHighDateTime << 32 | t.dwLowDateTime; }

/* Card busy %, °C, memory used and total in MiB, then CPU busy %. -1 for what can't be read. */
void sd_overlay_readings(int32_t *out, size_t len) {
    if (len < 5) return;
    int32_t memory = s_now[2];
    for (int i = 0; i < 5; i++) out[i] = -1;
    find_card();
    if (s_card) {
        card_readings(s_card, &out[0], &out[1], &out[2]);
        out[3] = (int32_t)(s_card->memory >> 20);
    }
    static unsigned long long last_idle, last_all;
    FILETIME idle, kernel, user;
    if (GetSystemTimes(&idle, &kernel, &user)) {
        /* Kernel time includes idle time. */
        unsigned long long i = ticks(idle), all = ticks(kernel) + ticks(user);
        if (last_all && all > last_all) out[4] = (int32_t)(100 - (i - last_idle) * 100 / (all - last_all));
        last_idle = i;
        last_all = all;
    }
    CopyMemory(s_now, out, sizeof s_now);
    /* The pictures change without the text changing. */
    int32_t busy = out[0] > 0 ? out[0] : 0, moved = memory / 64 != out[2] / 64;
    for (int i = 0; i < PAST; i++) {
        int32_t next = i + 1 < PAST ? s_past[i + 1] : busy;
        if (next != s_past[i]) moved = 1;
        s_past[i] = next;
    }
    if (moved) s_stale = 1;
    /* Hand back, once, the memory that only starting up needed. What is used stays or comes back. */
    static int turn;
    if (turn < 10 && ++turn == 10) SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
}

/* Every program running, a line each: its process id, a space and its file name. How many bytes. */
int32_t sd_overlay_programs(uint8_t *out, size_t len) {
    PROCESSENTRY32W e;
    size_t at = 0;
    HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (all == INVALID_HANDLE_VALUE) return 0;
    e.dwSize = sizeof e;
    for (BOOL more = Process32FirstW(all, &e); more; more = Process32NextW(all, &e)) {
        wchar_t line[MAX_PATH + 16];
        char utf8[1024];
        swprintf(line, MAX_PATH + 16, L"%lu %ls\n", e.th32ProcessID, e.szExeFile);
        int got = WideCharToMultiByte(CP_UTF8, 0, line, -1, utf8, sizeof utf8, NULL, NULL) - 1;
        if (got <= 0 || at + (size_t)got > len) continue;
        CopyMemory(out + at, utf8, (size_t)got);
        at += (size_t)got;
    }
    CloseHandle(all);
    return (int32_t)at;
}

/* Adds `text` and a new line to `out`, with any line breaks in it as spaces. How many bytes. */
static size_t add_text(uint8_t *out, size_t room, const wchar_t *text, int n) {
    int got = room > 1 && n > 0 ? WideCharToMultiByte(CP_UTF8, 0, text, n, (char *)out, (int)room - 1, NULL, NULL) : 0;
    for (int i = 0; i < got; i++) if (out[i] == '\n' || out[i] == '\r') out[i] = ' ';
    if (got > 0) out[got++] = '\n';
    return (size_t)got;
}

/* Every llama-swap running, two lines each: its program's path and its command. How many bytes. */
int32_t sd_overlay_swaps(uint8_t *out, size_t len) {
    typedef LONG(NTAPI * Ask)(HANDLE, int, void *, ULONG, ULONG *);
    static ULONG_PTR room[8192];
    Ask ask = (Ask)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess");
    HANDLE all = ask ? CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0) : INVALID_HANDLE_VALUE;
    PROCESSENTRY32W e;
    size_t at = 0;
    if (all == INVALID_HANDLE_VALUE) return 0;
    e.dwSize = sizeof e;
    for (BOOL more = Process32FirstW(all, &e); more; more = Process32NextW(all, &e)) {
        wchar_t path[1024];
        DWORD n = 1024;
        struct { USHORT bytes, most; wchar_t *text; } *cmd = (void *)room;
        if (_wcsnicmp(e.szExeFile, L"llama-swap", 10)) continue;
        HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID);
        if (!p) continue;
        /* 60 is ProcessCommandLineInformation, there since Windows 8.1. */
        if (QueryFullProcessImageNameW(p, 0, path, &n) && ask(p, 60, room, sizeof room, NULL) >= 0) {
            size_t a = add_text(out + at, len - at, path, (int)n);
            size_t b = a ? add_text(out + at + a, len - at - a, cmd->text, cmd->bytes / 2) : 0;
            if (b) at += a + b;
        }
        CloseHandle(p);
    }
    CloseHandle(all);
    return (int32_t)at;
}

static int32_t process_memory(uint32_t pid, BOOL lent) {
    find_card();
    HANDLE p = s_card ? OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, pid) : NULL;
    if (!p) return 0;
    ULONGLONG used = card_used(s_card, p, lent);
    CloseHandle(p);
    return (int32_t)(used >> 20);
}

/* MiB of the card's own memory that a process holds, and of the computer's that it uses for the card. */
int32_t sd_overlay_card_memory(uint32_t pid) { return process_memory(pid, FALSE); }
int32_t sd_overlay_lent_memory(uint32_t pid) { return process_memory(pid, TRUE); }

static HICON make_icon(int size) {
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = size;
    bi.bmiHeader.biHeight = -size;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    uint32_t *bits = NULL;
    HBITMAP color = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    HBITMAP mask = CreateBitmap(size, size, 1, 1, NULL);
    HICON icon = NULL;
    if (color && bits && mask) {
        float edge = size * 0.17f;
        for (int i = 0; i < size * size; i++) bits[i] = BACK;
        logo((Canvas){ bits, size, size }, edge, edge + size * 0.02f, size - 2 * edge);
        for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) {
            float a = cover(x, y, 0, 0, (float)size, (float)size, size * 0.22f);
            bits[y * size + x] = (bits[y * size + x] & 0xffffff) | (uint32_t)(a * 255 + 0.5f) << 24;
        }
        ICONINFO ii = { TRUE, 0, 0, mask, color };
        icon = CreateIconIndirect(&ii);
    }
    if (color) DeleteObject(color);
    if (mask) DeleteObject(mask);
    return icon;
}

/* Opened from Explorer, swapdeck gets a console of its own that nobody asked for. In a terminal it
 * shares the terminal's, which stays. */
void sd_overlay_hush(void) {
    DWORD ids[2];
    if (GetConsoleProcessList(ids, 2) == 1) FreeConsole();
}

/* This process's main window, once there is one. */
static HWND main_window(void) {
    static HWND w;
    if (w && IsWindow(w)) return w;
    DWORD pid = 0;
    w = FindWindowW(NULL, L"swapdeck");
    if (w) GetWindowThreadProcessId(w, &pid);
    if (pid != GetCurrentProcessId()) w = NULL;
    return w;
}

/* The setup's entry in Windows' list of installed apps: swapdeck.iss's AppId, as Inno Setup names it. */
static const wchar_t UNINSTALL[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{8C5A1D0E-6B7F-4C2A-9E57-3D1F0B94A6C2}_is1";

/* The setup writes the version there once, and swapdeck's own updates replace only the program, so
 * the list would go on naming the first one. A copy that runs from anywhere else leaves it alone. */
void sd_overlay_installed(const uint8_t *version, size_t len) {
    wchar_t now[64], was[64], home[MAX_PATH], exe[MAX_PATH];
    int n = MultiByteToWideChar(CP_UTF8, 0, (const char *)version, (int)len, now, 63);
    if (n <= 0) return;
    now[n] = 0;
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, UNINSTALL, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &key) != ERROR_SUCCESS) return;
    DWORD bytes = sizeof home;
    DWORD got = GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (got && got < MAX_PATH && RegGetValueW(key, NULL, L"InstallLocation", RRF_RT_REG_SZ, NULL, home, &bytes) == ERROR_SUCCESS) {
        size_t at = wcslen(home);
        if (at && !_wcsnicmp(exe, home, at) && !_wcsicmp(exe + at, L"swapdeck.exe")) {
            bytes = sizeof was;
            if (RegGetValueW(key, NULL, L"DisplayVersion", RRF_RT_REG_SZ, NULL, was, &bytes) != ERROR_SUCCESS || wcscmp(was, now))
                RegSetValueExW(key, L"DisplayVersion", 0, REG_SZ, (const BYTE *)now, (DWORD)((wcslen(now) + 1) * sizeof *now));
        }
    }
    RegCloseKey(key);
}

/* 0 while the main window is minimised. */
int32_t sd_overlay_shown(void) { HWND w = main_window(); return !w || !IsIconic(w); }

/* Gives this process's main window the logo. 0 until there is a window. */
int32_t sd_overlay_brand(void) {
    HWND w = main_window();
    if (!w) return 0;
    UINT dpi = GetDpiForWindow(w);
    int big = MulDiv(32, dpi ? (int)dpi : 96, 96), small = MulDiv(16, dpi ? (int)dpi : 96, 96);
    SendMessageW(w, WM_SETICON, ICON_BIG, (LPARAM)make_icon(big));
    SendMessageW(w, WM_SETICON, ICON_SMALL, (LPARAM)make_icon(small));
    return 1;
}

#else
/* Only Windows has it. */
int32_t sd_overlay_open(int32_t x, int32_t y, int32_t right, int32_t size) { (void)x; (void)y; (void)right; (void)size; return 0; }
void sd_overlay_show(const uint8_t *text, size_t len) { (void)text; (void)len; }
int32_t sd_overlay_poll(int32_t wait_ms, int32_t *place, size_t len) { (void)wait_ms; (void)place; (void)len; return SD_CLOSED; }
int32_t sd_overlay_programs(uint8_t *out, size_t len) { (void)out; (void)len; return 0; }
int32_t sd_overlay_swaps(uint8_t *out, size_t len) { (void)out; (void)len; return 0; }
int32_t sd_overlay_card_memory(uint32_t pid) { (void)pid; return 0; }
int32_t sd_overlay_card_size(void) { return 0; }
int32_t sd_overlay_cards(void) { return 0; }
int32_t sd_overlay_others(int32_t *out, size_t len) { (void)out; (void)len; return 0; }
int32_t sd_overlay_lent_memory(uint32_t pid) { (void)pid; return 0; }
void sd_overlay_menu(const uint8_t *lines, size_t len) { (void)lines; (void)len; }
void sd_overlay_countdown(int32_t left) { (void)left; }
int32_t sd_overlay_ask(const uint8_t *text, size_t len) { (void)text; (void)len; return 0; }
void sd_overlay_unask(void) {}
void sd_overlay_installed(const uint8_t *version, size_t len) { (void)version; (void)len; }
void sd_overlay_tray(const uint8_t *tip, size_t len) { (void)tip; (void)len; }
void sd_overlay_untray(void) {}
void sd_overlay_hide(int32_t hidden) { (void)hidden; }
int32_t sd_overlay_brand(void) { return 1; }
int32_t sd_overlay_shown(void) { return 1; }
void sd_overlay_hush(void) {}
int32_t sd_overlay_supported(void) { return 0; }
int32_t sd_overlay_alive(void) { return 0; }
int32_t sd_overlay_start(void) { return 0; }
int32_t sd_overlay_stop(void) { return 0; }
int32_t sd_overlay_again(void) { return 0; }
void sd_overlay_readings(int32_t *out, size_t len) { for (size_t i = 0; i < len; i++) out[i] = -1; }
#endif
