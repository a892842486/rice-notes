// taskbar look, in place of TranslucentTB: 0 as Windows, 1 clear, 2 blur, 3 acrylic, plus an optional
// picture laid right behind the bar. included by main.cpp before panel.h
#pragma once

static int g_barLook = 0;
static int g_barTint = 20; // 0-100: strength of the theme colour (and dimming of the picture)
static int g_barPos = 50;  // 0-100: which height of the picture shows through
static int g_barZoom = 100; // 5-300: picture size, in percent of covering the bar
static int g_barPosX = 50;  // 0-100: left to right
static Picture g_barPic;
static HWND g_barWnd = nullptr;
static bool g_barDirty = true;

static void SetBarAccent(HWND bar, int look)
{
    static const auto set = reinterpret_cast<SetCompositionFn>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowCompositionAttribute"));
    if (!set) return;
    const uint32_t c = T().bg;
    const DWORD alpha = look == 3 ? std::max(1, g_barTint * 255 / 100) : g_barTint * 255 / 100;
    // AABBGGRR
    const DWORD tint = alpha << 24 | (c & 0xFF) << 16 | (c & 0xFF00) | (c >> 16 & 0xFF);
    AccentPolicy policy{ look == 1 ? 2 : look == 2 ? 3 : look == 3 ? 4 : 0, 2, look ? tint : 0, 0 };
    CompositionData data{ 19, &policy, sizeof(policy) };
    set(bar, &data);
    if (look == 0) SendNotifyMessageW(bar, WM_DWMCOMPOSITIONCHANGED, 1, 0); // let Windows paint its own again
}

static void ApplyBar(int look)
{
    if (HWND main = FindWindowW(L"Shell_TrayWnd", nullptr)) SetBarAccent(main, look);
    for (HWND other = nullptr; (other = FindWindowExW(nullptr, other, L"Shell_SecondaryTrayWnd", nullptr)) != nullptr; )
        SetBarAccent(other, look);
}

// the picture window: click-through, kept just under the main taskbar
static void KeepBarPic()
{
    HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (!g_barLook || g_barPic.px.empty() || !tray)
    {
        if (g_barWnd) ShowWindow(g_barWnd, SW_HIDE);
        return;
    }
    if (!g_barWnd)
    {
        WNDCLASSW wc{};
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"RiceBarPic";
        RegisterClassW(&wc);
        g_barWnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST,
            wc.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, nullptr);
        if (!g_barWnd) return;
        g_barDirty = true;
    }
    RECT r;
    GetWindowRect(tray, &r);
    static RECT last{};
    static uint32_t colour = 0;
    const int w = r.right - r.left, h = r.bottom - r.top;
    if (w > 0 && h > 0 && (g_barDirty || !EqualRect(&r, &last) || colour != T().bg))
    {
        g_barDirty = false;
        last = r;
        colour = T().bg;
        BITMAPINFO info{ { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB } };
        void* bits = nullptr;
        HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
        HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bitmap)
        {
            HGDIOBJ old = SelectObject(dc, bitmap);
            DWORD* out = static_cast<DWORD*>(bits);
            const float s = std::max(float(w) / g_barPic.w, float(h) / g_barPic.h) * g_barZoom / 100.0f;
            const float left = (g_barPic.w - w / s) * g_barPosX / 100.0f, top = (g_barPic.h - h / s) * g_barPos / 100.0f;
            const float dim = g_barTint * 0.009f;
            const int n = std::clamp(static_cast<int>(std::ceil(1 / s)), 1, 4); // average when shrunk
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++)
                {
                    int sum[3]{}, hits = 0;
                    for (int j = 0; j < n; j++)
                        for (int i = 0; i < n; i++)
                        {
                            const float fx = left + (x + (i + 0.5f) / n) / s, fy = top + (y + (j + 0.5f) / n) / s;
                            if (fx < 0 || fy < 0 || fx >= g_barPic.w || fy >= g_barPic.h) continue; // past the picture
                            const DWORD p = g_barPic.px[static_cast<size_t>(fy) * g_barPic.w + static_cast<size_t>(fx)];
                            for (int c = 0; c < 3; c++) sum[c] += p >> (c * 8) & 255;
                            hits++;
                        }
                    DWORD mixed = 0; // clear where there is no picture
                    if (hits)
                    {
                        mixed = 0xFF000000;
                        for (int c = 0; c < 3; c++)
                        {
                            const float from = float(sum[c]) / hits;
                            mixed |= static_cast<DWORD>(from + (float(colour >> (c * 8) & 255) - from) * dim) << (c * 8);
                        }
                    }
                    out[y * w + x] = mixed;
                }
            POINT at{ r.left, r.top }, zero{};
            SIZE size{ w, h };
            BLENDFUNCTION blend{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
            UpdateLayeredWindow(g_barWnd, screen, &at, &size, dc, &zero, 0, &blend, ULW_ALPHA);
            SelectObject(dc, old);
            DeleteObject(bitmap);
        }
        DeleteDC(dc);
        ReleaseDC(nullptr, screen);
    }
    SetWindowPos(g_barWnd, tray, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

// Windows puts its own look back now and then, so this runs on the 150ms timer; off = nothing to do
static void KeepTaskbar()
{
    if (!g_barLook) return;
    ApplyBar(g_barLook);
    KeepBarPic();
}
static void RestoreTaskbar()
{
    if (!g_barLook) return;
    ApplyBar(0);
    if (g_barWnd) ShowWindow(g_barWnd, SW_HIDE);
}

static void SaveBar()
{
    std::ofstream f(SizeSetting(L"taskbar.dat").c_str(), std::ios::binary);
    f.put(static_cast<char>(g_barLook)).put(static_cast<char>(g_barTint)).put(static_cast<char>(g_barPos));
    f.put(static_cast<char>(std::max(0, g_barZoom - 100))).put(static_cast<char>(g_barPosX));
    f.put(static_cast<char>(g_barZoom & 255)).put(static_cast<char>(g_barZoom >> 8));
}
static void RefreshBar() // after the strength or position slider moved
{
    g_barDirty = true;
    KeepTaskbar();
}
static void SetBarLook(int look)
{
    g_barLook = look;
    ApplyBar(look);
    KeepBarPic();
    SaveBar();
}
static bool LoadBarPic()
{
    Picture pic;
    Decode(SizeSetting(L"taskbar.img"), 2560, pic);
    if (pic.px.empty()) return false;
    g_barPic = std::move(pic);
    g_barDirty = true;
    return true;
}
static void SetBarPicture(const std::wstring& from) // empty = take it away
{
    const std::wstring to = SizeSetting(L"taskbar.img");
    if (from.empty())
    {
        DeleteFileW(to.c_str());
        g_barPic = Picture{};
    }
    else
    {
        Picture test;
        Decode(from, 2560, test);
        if (test.px.empty() || !CopyFileW(from.c_str(), to.c_str(), FALSE)) return; // not a picture
        LoadBarPic();
        // a first picture did not show until the taskbar was right-clicked: do that refresh ourselves
        if (g_barLook)
        {
            ApplyBar(0);
            ApplyBar(g_barLook);
            if (HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr))
                SetWindowPos(tray, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
    }
    KeepTaskbar();
}
static void LoadBarLook()
{
    std::ifstream f(SizeSetting(L"taskbar.dat").c_str(), std::ios::binary);
    const int look = f.get(), tint = f.get(), pos = f.get(), zoom = f.get();
    if (look >= 0 && look <= 3) g_barLook = std::min(look, 2); // acrylic is gone: it lagged and looked like blur
    if (zoom >= 0 && zoom <= 200) g_barZoom = 100 + zoom;
    const int posX = f.get(), low = f.get(), high = f.get();
    if (posX >= 0 && posX <= 100) g_barPosX = posX;
    if (low >= 0 && high >= 0) g_barZoom = std::clamp(low | high << 8, 5, 300);
    if (tint >= 0 && tint <= 100) g_barTint = tint;
    if (pos >= 0 && pos <= 100) g_barPos = pos;
    LoadBarPic();
}
