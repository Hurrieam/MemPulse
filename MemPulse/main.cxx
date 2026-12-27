#define NOMINMAX
#include <windows.h>
#include <gdiplus.h>
#include <algorithm>
#include <array>
#include <string>

#pragma comment(lib, "gdiplus.lib")

namespace {
constexpr int limit = 2048, width = 464, height = 500;
constexpr SIZE_T MiB = 1024 * 1024;
constexpr UINT_PTR timer = 1;
enum {
    Input = 100,
    Minus,
    Plus,
    FirstPreset,
    Apply = FirstPreset + 4,
    Release
};
constexpr int presets[] = {128, 256, 512, 1024};

std::array<void *, limit> blocks{};
int allocated = 0, target = 0;
DWORD pageSize;
HWND edit;
std::wstring status = L"就绪";
bool error = false;

void report(HWND window, std::wstring message, bool failed = false) {
    error = failed;
    status = message;
    InvalidateRect(window, nullptr, FALSE);
}

void stopWithError(HWND window, const wchar_t *action) {
    DWORD code = GetLastError();
    KillTimer(window, timer);
    target = allocated;
    report(window, std::wstring(action) + L"失败（错误码 " + std::to_wstring(code) + L"），请重试", true);
}

// Keep each tick bounded so the user can change the target or release mid-allocation.
void step(HWND window) {
    for (int i = 0; i < 16 && allocated != target; ++i) {
        if (allocated < target) {
            auto block =
                static_cast<BYTE *>(VirtualAlloc(nullptr, MiB, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
            if (!block) return stopWithError(window, L"分配");
            volatile BYTE *bytes = block;
            for (SIZE_T offset = 0; offset < MiB; offset += pageSize)
                bytes[offset] = 1;
            blocks[allocated++] = block;
        } else {
            if (!VirtualFree(blocks[allocated - 1], 0, MEM_RELEASE)) return stopWithError(window, L"释放");
            blocks[--allocated] = nullptr;
        }
    }
    if (allocated == target) {
        KillTimer(window, timer);
        report(window, allocated ? L"已达到目标" : L"已全部释放");
    } else {
        report(window,
               (allocated < target ? L"正在分配至 " : L"正在释放至 ") + std::to_wstring(target) + L" MiB");
    }
}

int readValue() {
    wchar_t text[16]{};
    if (!GetWindowText(edit, text, 16) || GetWindowTextLength(edit) > 4) return -1;
    int n = 0;
    for (auto p = text; *p; ++p) {
        if (*p < L'0' || *p > L'9') return -1;
        n = n * 10 + (*p - L'0');
    }
    return n <= limit ? n : -1;
}

void command(HWND window, int id) {
    int value = readValue();
    if (id == Release)
        value = 0;
    else if (id >= FirstPreset && id < Apply)
        value = presets[id - FirstPreset];
    else if (value < 0) {
        KillTimer(window, timer);
        target = allocated;
        report(window, L"请输入 0 到 2048 之间的整数", true);
        SetFocus(edit);
        SendMessage(edit, EM_SETSEL, 0, -1);
        return;
    } else if (id == Minus || id == Plus)
        value = std::clamp(value + (id == Plus ? 1 : -1), 0, limit);

    SetWindowText(edit, std::to_wstring(value).c_str());
    if (id != Release && id != Apply) return;
    target = value;
    if (target != allocated && !SetTimer(window, timer, 16, nullptr))
        return stopWithError(window, L"启动计时器");
    step(window);
}

UINT dpi;
int px(int n) {
    return MulDiv(n, dpi, 96);
}
constexpr COLORREF paper = RGB(245, 247, 251), ink = RGB(23, 35, 58), muted = RGB(83, 99, 124),
                   white = RGB(255, 255, 255), blue = RGB(40, 84, 211), mint = RGB(94, 235, 194);
HFONT fonts[5]{};
void clearFonts() {
    for (auto &font : fonts) {
        if (font) DeleteObject(font);
        font = nullptr;
    }
}

void layout(HWND window) {
    clearFonts();
    int sizes[] = {14, 16, 20, 42, 24};
    for (int i = 0; i < 5; ++i)
        fonts[i] = CreateFont(-px(sizes[i]), 0, 0, 0, i ? FW_SEMIBOLD : FW_NORMAL, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                              i >= 2 ? L"Segoe UI" : L"Microsoft YaHei UI");
    SendMessage(edit, WM_SETFONT, (WPARAM)fonts[4], TRUE);
    auto place = [&](int id, int x, int y, int w, int h) {
        MoveWindow(GetDlgItem(window, id), px(x), px(y), px(w), px(h), TRUE);
    };
    place(Input, 109, 265, 148, 34);
    place(Minus, 48, 260, 46, 44);
    place(Plus, 370, 260, 46, 44);
    for (int i = 0; i < 4; ++i)
        place(FirstPreset + i, 48 + 94 * i, 320, 86, 36);
    place(Apply, 48, 378, 224, 46);
    place(Release, 284, 378, 132, 46);
    InvalidateRect(window, nullptr, TRUE);
}

void box(HDC dc, int x, int y, int w, int h, int r, COLORREF color) {
    using namespace Gdiplus;
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.ScaleTransform(dpi / 96.f, dpi / 96.f);
    GraphicsPath path;
    int d = 2 * r;
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
    SolidBrush brush(Color(GetRValue(color), GetGValue(color), GetBValue(color)));
    g.FillPath(&brush, &path);
}

void label(HDC dc, const std::wstring &text, int x, int y, int w, int h, int font, COLORREF color,
           UINT align = DT_LEFT) {
    RECT rect{px(x), px(y), px(x + w), px(y + h)};
    auto old = SelectObject(dc, fonts[font]);
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    DrawText(dc, text.c_str(), -1, &rect, DT_SINGLELINE | DT_VCENTER | align | DT_NOPREFIX);
    SelectObject(dc, old);
}

void paint(HDC dc) {
    RECT area{0, 0, px(width), px(height)};
    SetDCBrushColor(dc, paper);
    FillRect(dc, &area, (HBRUSH)GetStockObject(DC_BRUSH));
    box(dc, 24, 18, 32, 32, 9, blue);
    {
        Gdiplus::Graphics g(dc);
        g.ScaleTransform(dpi / 96.f, dpi / 96.f);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::Pen pen(Gdiplus::Color(255, 255, 255), 2);
        Gdiplus::Point points[] = {{29, 35}, {34, 35}, {38, 26}, {42, 41}, {46, 32}, {48, 35}, {51, 35}};
        g.DrawLines(&pen, points, 7);
    }
    label(dc, L"MemPulse", 66, 17, 170, 32, 2, ink);
    label(dc, L"内存分配工具", 280, 18, 160, 32, 0, muted, DT_RIGHT);
    box(dc, 24, 66, 416, 126, 16, ink);
    label(dc, L"已分配内存", 48, 80, 180, 24, 0, RGB(196, 209, 230));
    label(dc, std::to_wstring(allocated), 46, 100, 106, 56, 3, white);
    label(dc, L"MiB", 52 + 24 * int(std::to_wstring(allocated).size()), 118, 70, 32, 1, mint);
    label(dc, L"上限  2048 MiB", 250, 120, 166, 30, 0, RGB(196, 209, 230), DT_RIGHT);
    box(dc, 48, 163, 368, 8, 4, RGB(59, 75, 100));
    if (allocated) box(dc, 48, 163, std::max(8, MulDiv(368, allocated, limit)), 8, 4, mint);
    box(dc, 24, 208, 416, 240, 16, white);
    label(dc, L"目标内存", 48, 222, 140, 30, 1, ink);
    label(dc, L"0 – 2048 MiB", 248, 222, 168, 30, 0, muted, DT_RIGHT);
    box(dc, 100, 259, 264, 46, 10, GetFocus() == edit ? blue : RGB(204, 213, 228));
    box(dc, 102, 261, 260, 42, 8, white);
    label(dc, L"MiB", 274, 260, 72, 44, 1, muted, DT_RIGHT);
    COLORREF dot = error ? RGB(188, 42, 49) : allocated != target ? blue : RGB(12, 139, 109);
    box(dc, 28, 470, 8, 8, 4, dot);
    label(dc, status, 46, 458, 394, 32, 0, error ? dot : muted);
}

void button(const DRAWITEMSTRUCT &b) {
    int id = b.CtlID;
    bool primary = id == Apply, down = b.itemState & ODS_SELECTED;
    int w = id < FirstPreset ? 46 : primary ? 224 : id == Release ? 132 : 86;
    int h = id < FirstPreset ? 44 : id >= Apply ? 46 : 36;
    FillRect(b.hDC, &b.rcItem, (HBRUSH)GetStockObject(WHITE_BRUSH));
    COLORREF bg =
        primary ? (down ? RGB(28, 60, 160) : blue) : (down ? RGB(215, 225, 246) : RGB(238, 242, 250));
    box(b.hDC, 0, 0, w, h, 9, bg);
    wchar_t text[32];
    GetWindowText(b.hwndItem, text, 32);
    label(b.hDC, text, 0, 0, w, h, id < FirstPreset ? 2 : 1, primary ? white : ink, DT_CENTER);
    if (b.itemState & ODS_FOCUS) {
        RECT rect = b.rcItem;
        InflateRect(&rect, -px(5), -px(5));
        DrawFocusRect(b.hDC, &rect);
    }
}

constexpr DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
RECT frame() {
    RECT r{0, 0, px(width), px(height)};
    AdjustWindowRectExForDpi(&r, style, FALSE, 0, dpi);
    return r;
}

LRESULT CALLBACK wndProc(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        SYSTEM_INFO info{};
        GetSystemInfo(&info);
        pageSize = info.dwPageSize;
        dpi = GetDpiForWindow(window);
        auto child = [&](int id, const wchar_t *caption) {
            return CreateWindowEx(0, id == Input ? L"EDIT" : L"BUTTON", caption,
                                  WS_VISIBLE | WS_CHILD | WS_TABSTOP |
                                      (id == Input ? ES_NUMBER | ES_RIGHT : BS_OWNERDRAW),
                                  0, 0, 1, 1, window, (HMENU)(INT_PTR)id, GetModuleHandle(nullptr), nullptr);
        };
        edit = child(Input, L"0");
        if (!edit) return -1;
        SendMessage(edit, EM_SETLIMITTEXT, 15, 0);
        if (!child(Minus, L"−") || !child(Plus, L"+")) return -1;
        for (int i = 0; i < 4; ++i)
            if (!child(FirstPreset + i, std::to_wstring(presets[i]).c_str())) return -1;
        if (!child(Apply, L"应用目标") || !child(Release, L"全部释放")) return -1;
        layout(window);
        return 0;
    }
    case WM_DPICHANGED: {
        dpi = HIWORD(wp);
        auto pos = reinterpret_cast<RECT *>(lp);
        auto r = frame();
        SetWindowPos(window, nullptr, pos->left, pos->top, r.right - r.left, r.bottom - r.top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        layout(window);
        return 0;
    }
    case WM_SETFOCUS:
        SetFocus(edit);
        SendMessage(edit, EM_SETSEL, 0, -1);
        return 0;
    case WM_COMMAND:
        if (LOWORD(wp) == Input) {
            if (HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS)
                InvalidateRect(window, nullptr, FALSE);
        } else if (HIWORD(wp) == BN_CLICKED && LOWORD(wp) >= Minus && LOWORD(wp) <= Release)
            command(window, LOWORD(wp));
        return 0;
    case WM_TIMER:
        if (wp == timer && target != allocated) step(window);
        return 0;
    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)wp, ink);
        SetBkColor((HDC)wp, white);
        return (LRESULT)GetStockObject(WHITE_BRUSH);
    case WM_DRAWITEM:
        button(*reinterpret_cast<DRAWITEMSTRUCT *>(lp));
        return TRUE;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(window, &ps);
        HDC buffer = CreateCompatibleDC(dc);
        auto bitmap = CreateCompatibleBitmap(dc, px(width), px(height));
        auto old = SelectObject(buffer, bitmap);
        paint(buffer);
        BitBlt(dc, 0, 0, px(width), px(height), buffer, 0, 0, SRCCOPY);
        SelectObject(buffer, old);
        DeleteObject(bitmap);
        DeleteDC(buffer);
        EndPaint(window, &ps);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(window, timer);
        while (allocated)
            VirtualFree(blocks[--allocated], 0, MEM_RELEASE);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(window, msg, wp, lp);
}
} // namespace

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int show) {
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token;
    if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) return 1;
    WNDCLASS wc{};
    wc.lpfnWndProc = wndProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"MemPulseWindow";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    dpi = GetDpiForSystem();
    auto r = frame();
    HWND window = RegisterClass(&wc) ? CreateWindowEx(0, wc.lpszClassName, L"MemPulse", style, CW_USEDEFAULT,
                                                      CW_USEDEFAULT, r.right - r.left, r.bottom - r.top,
                                                      nullptr, nullptr, instance, nullptr)
                                     : nullptr;
    int result = 1;
    if (window) {
        // The initial monitor can have a different DPI from the system default.
        r = frame();
        SetWindowPos(window, nullptr, 0, 0, r.right - r.left, r.bottom - r.top,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        ShowWindow(window, show);
        MSG msg{};
        int rc;
        while ((rc = GetMessage(&msg, nullptr, 0, 0)) > 0) {
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
                if (msg.hwnd == edit)
                    command(window, Apply);
                else
                    SendMessage(msg.hwnd, BM_CLICK, 0, 0);
                continue;
            }
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_TAB) {
                SetFocus(GetNextDlgTabItem(window, GetFocus(), GetKeyState(VK_SHIFT) < 0));
                continue;
            }
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        if (!rc) result = (int)msg.wParam;
    } else
        MessageBox(nullptr, L"无法创建窗口", L"MemPulse", MB_ICONERROR);
    clearFonts();
    Gdiplus::GdiplusShutdown(token);
    return result;
}
