// snap zones, in place of FancyZones: hold Shift while dragging a window, let go over a zone.
// no injection, only the system's move events; switched off it hooks nothing and costs nothing.
// included by main.cpp before panel.h
#pragma once
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")

struct Zone { float x, y, w, h; }; // shares of the work area
static const wchar_t* ZoneNames[4] = { L"兩欄", L"三欄", L"主視窗＋兩格", L"四格" };
static const int ZoneCount[4] = { 2, 3, 3, 4 };
static const Zone Zones[4][4] = {
    { { 0, 0, 0.5f, 1 }, { 0.5f, 0, 0.5f, 1 } },
    { { 0, 0, 0.25f, 1 }, { 0.25f, 0, 0.5f, 1 }, { 0.75f, 0, 0.25f, 1 } },
    { { 0, 0, 0.6f, 1 }, { 0.6f, 0, 0.4f, 0.5f }, { 0.6f, 0.5f, 0.4f, 0.5f } },
    { { 0, 0, 0.5f, 0.5f }, { 0.5f, 0, 0.5f, 0.5f }, { 0, 0.5f, 0.5f, 0.5f }, { 0.5f, 0.5f, 0.5f, 0.5f } } };

static bool g_zonesOn = false;
static int g_zoneLayout = 1;
static HWINEVENTHOOK g_zoneHook = nullptr;
static HWND g_zoneDrag = nullptr, g_zoneView = nullptr;
static UINT_PTR g_zoneTimer = 0;
static HMONITOR g_zoneMon = nullptr;
static int g_zoneHot = -1;

static RECT ZoneRect(const RECT& work, int i, int gap)
{
    const Zone& z = Zones[g_zoneLayout][i];
    const float w = float(work.right - work.left), h = float(work.bottom - work.top);
    // a full gap at the screen edges, half on each side of a shared line
    return { work.left + static_cast<LONG>(z.x * w) + (z.x <= 0 ? gap : gap / 2),
        work.top + static_cast<LONG>(z.y * h) + (z.y <= 0 ? gap : gap / 2),
        work.left + static_cast<LONG>((z.x + z.w) * w) - (z.x + z.w >= 0.999f ? gap : gap / 2),
        work.top + static_cast<LONG>((z.y + z.h) * h) - (z.y + z.h >= 0.999f ? gap : gap / 2) };
}

static void ZoneHide()
{
    if (g_zoneView) DestroyWindow(g_zoneView); // nothing kept in memory between drags
    g_zoneView = nullptr;
    g_zoneMon = nullptr;
    g_zoneHot = -1;
}

static void ZonePaint(const RECT& work, int gap, float scale)
{
    const int w = work.right - work.left, h = work.bottom - work.top;
    BITMAPINFO bi{};
    bi.bmiHeader = { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB };
    void* bits = nullptr;
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (bmp)
    {
        HGDIOBJ old = SelectObject(mem, bmp);
        RECT all{ 0, 0, w, h };
        g_rt->BindDC(mem, &all);
        g_rt->BeginDraw();
        g_rt->SetTransform(D2D1::Matrix3x2F::Identity());
        g_rt->Clear(D2D1::ColorF(0, 0.0f));
        for (int i = 0; i < ZoneCount[g_zoneLayout]; i++)
        {
            const RECT r = ZoneRect(work, i, gap);
            const auto box = D2D1::RoundedRect(D2D1::RectF(float(r.left - work.left), float(r.top - work.top),
                float(r.right - work.left), float(r.bottom - work.top)), 14 * scale, 14 * scale);
            g_brush->SetColor(D2D1::ColorF(i == g_zoneHot ? T().accent[1] : T().bg, i == g_zoneHot ? 0.45f : 0.3f));
            g_rt->FillRoundedRectangle(box, g_brush);
            g_brush->SetColor(D2D1::ColorF(T().accent[1], 0.8f));
            g_rt->DrawRoundedRectangle(box, g_brush, 1.5f * scale);
        }
        g_rt->EndDraw();
        POINT zero{}, at{ work.left, work.top };
        SIZE size{ w, h };
        BLENDFUNCTION blend{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        UpdateLayeredWindow(g_zoneView, screen, &at, &size, mem, &zero, 0, &blend, ULW_ALPHA);
        SelectObject(mem, old);
        DeleteObject(bmp);
    }
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
}

static void CALLBACK ZoneTick(HWND, UINT, UINT_PTR, DWORD)
{
    if (!g_zoneDrag) return;
    if (GetAsyncKeyState(VK_SHIFT) >= 0) { ZoneHide(); return; }

    POINT p;
    GetCursorPos(&p);
    const HMONITOR mon = MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{ sizeof(info) };
    GetMonitorInfoW(mon, &info);
    if (!g_zoneView)
    {
        static bool registered = false;
        if (!registered)
        {
            WNDCLASSW wc{};
            wc.lpfnWndProc = DefWindowProcW;
            wc.hInstance = g_instance;
            wc.lpszClassName = L"RiceZones";
            registered = RegisterClassW(&wc) != 0;
        }
        g_zoneView = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            L"RiceZones", L"", WS_POPUP, info.rcWork.left, info.rcWork.top, 1, 1, nullptr, nullptr, g_instance, nullptr);
        if (!g_zoneView) return;
        g_zoneMon = nullptr;
    }
    const float scale = GetDpiForWindow(g_zoneView) / 96.0f;
    const int gap = static_cast<int>(g_gap * scale);
    int hot = -1;
    for (int i = 0; i < ZoneCount[g_zoneLayout]; i++)
    {
        const RECT r = ZoneRect(info.rcWork, i, 0); // no dead strip between zones
        if (PtInRect(&r, p)) hot = i;
    }
    if (mon == g_zoneMon && hot == g_zoneHot) return;
    g_zoneMon = mon;
    g_zoneHot = hot;
    ZonePaint(info.rcWork, gap, scale);
    ShowWindow(g_zoneView, SW_SHOWNOACTIVATE);
}

static void ZoneDrop()
{
    if (!g_zoneView || g_zoneHot < 0) return;
    MONITORINFO info{ sizeof(info) };
    GetMonitorInfoW(g_zoneMon, &info);
    const RECT to = ZoneRect(info.rcWork, g_zoneHot, static_cast<int>(g_gap * GetDpiForWindow(g_zoneView) / 96.0f));
    // Windows 10 windows have an unseen rim: aim the part that shows
    RECT win, seen;
    GetWindowRect(g_zoneDrag, &win);
    if (FAILED(DwmGetWindowAttribute(g_zoneDrag, DWMWA_EXTENDED_FRAME_BOUNDS, &seen, sizeof(seen)))) seen = win;
    SetWindowPos(g_zoneDrag, nullptr, to.left - (seen.left - win.left), to.top - (seen.top - win.top),
        to.right - to.left + (seen.left - win.left) + (win.right - seen.right),
        to.bottom - to.top + (seen.top - win.top) + (win.bottom - seen.bottom),
        SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
}

static void ZoneStop()
{
    if (g_zoneTimer) KillTimer(nullptr, g_zoneTimer);
    g_zoneTimer = 0;
    ZoneHide();
    g_zoneDrag = nullptr;
}

// moving or resizing? decided by where the drag began: the size alone misleads, as a snapped or
// maximised window shrinks back the moment it is moved
static bool ZoneMoving(HWND hwnd)
{
    if (IsZoomed(hwnd)) return true;
    RECT seen;
    if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &seen, sizeof(seen))) && !GetWindowRect(hwnd, &seen))
        return false;
    const int k = GetDpiForWindow(hwnd);
    seen.left += MulDiv(2, k, 96);
    seen.right -= MulDiv(2, k, 96);
    seen.bottom -= MulDiv(2, k, 96);
    seen.top += MulDiv(8, k, 96);
    POINT p;
    GetCursorPos(&p);
    return PtInRect(&seen, p) != 0;
}

static void CALLBACK ZoneEvent(HWINEVENTHOOK, DWORD event, HWND hwnd, LONG object, LONG, DWORD, DWORD)
{
    if (object != OBJID_WINDOW || !hwnd) return;
    if (event == EVENT_SYSTEM_MOVESIZESTART)
    {
        ZoneStop();
        if (!(GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_THICKFRAME)) return; // fixed-size windows stay as they are
        if (!ZoneMoving(hwnd)) return;
        g_zoneDrag = hwnd;
        g_zoneTimer = SetTimer(nullptr, 0, 30, ZoneTick);
    }
    else if (hwnd == g_zoneDrag)
    {
        ZoneDrop();
        ZoneStop();
    }
}

static std::wstring ZoneFile() { return SizeSetting(L"zones.dat"); }
static void ZoneHook()
{
    if (g_zonesOn && !g_zoneHook)
        g_zoneHook = SetWinEventHook(EVENT_SYSTEM_MOVESIZESTART, EVENT_SYSTEM_MOVESIZEEND, nullptr, ZoneEvent,
            0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    else if (!g_zonesOn && g_zoneHook)
    {
        UnhookWinEvent(g_zoneHook);
        g_zoneHook = nullptr;
        ZoneStop();
    }
}
static void SaveZones()
{
    const char data[2] = { static_cast<char>(g_zonesOn), static_cast<char>(g_zoneLayout) };
    std::ofstream(ZoneFile().c_str(), std::ios::binary).write(data, 2);
}
static void StartZones()
{
    char data[2];
    if (std::ifstream(ZoneFile().c_str(), std::ios::binary).read(data, 2))
    {
        g_zonesOn = data[0] != 0;
        g_zoneLayout = data[1] & 3;
    }
    ZoneHook();
}
