// the little label that rises above a note while the mouse rests on a toolbar icon.
// included by main.cpp after notewin.h, before noteproc.h
#pragma once

static HWND g_tip, g_tipOwner;
static std::wstring g_tipText;
static ULONGLONG g_tipFrom;
static int g_tipX, g_tipY, g_tipW, g_tipH, g_tipRise; // rise: +1 comes from below, -1 from above

static void HideTip()
{
    if (!g_tip) return;
    KillTimer(g_tip, 1);
    ShowWindow(g_tip, SW_HIDE);
}

static void PaintTip()
{
    const float t = std::min(1.0f, (GetTickCount64() - g_tipFrom) / 160.0f), ease = 1 - (1 - t) * (1 - t) * (1 - t);
    const int slide = static_cast<int>((1 - ease) * 8 * GetDpiForWindow(g_tip) / 96) * g_tipRise;
    SetWindowPos(g_tip, HWND_TOPMOST, g_tipX, g_tipY + slide, g_tipW, g_tipH, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    const BYTE before = g_alpha;
    g_alpha = static_cast<BYTE>(255 * ease);
    Present(g_tip, T().bg, Mix(T().bg, T().fg, 0.3f), [](HDC dc, int w, int h, float scale)
    {
        IDWriteTextFormat* format = nullptr;
        if (FAILED(g_dwrite->CreateTextFormat(L"Microsoft JhengHei UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 13 * scale, L"zh-TW", &format))) return;
        format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        RECT rc{ 0, 0, w, h };
        g_rt->BindDC(dc, &rc);
        g_rt->BeginDraw();
        g_rt->SetTransform(D2D1::Matrix3x2F::Identity());
        g_brush->SetColor(D2D1::ColorF(Ink()));
        g_rt->DrawTextW(g_tipText.c_str(), static_cast<UINT32>(g_tipText.size()), format,
            D2D1::RectF(0, 0, static_cast<float>(w), static_cast<float>(h)), g_brush);
        g_rt->EndDraw();
        format->Release();
    }, nullptr, 0.97f);
    g_alpha = before;
}

static LRESULT CALLBACK TipProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_TIMER)
    {
        POINT p;
        GetCursorPos(&p);
        if (WindowFromPoint(p) != g_tipOwner) HideTip();
        else if (GetTickCount64() - g_tipFrom < 220) PaintTip();
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// icon: the icon's middle and lower edge, in the owner's client pixels
static void ShowTip(HWND owner, const wchar_t* text, POINT icon)
{
    if (!text) { HideTip(); return; }
    if (!g_tip)
    {
        WNDCLASSW wc{};
        wc.lpfnWndProc = TipProc;
        wc.hInstance = g_instance;
        wc.lpszClassName = L"RiceTip";
        RegisterClassW(&wc);
        g_tip = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            L"RiceTip", L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, g_instance, nullptr);
        if (!g_tip) return;
    }
    const UINT dpi = GetDpiForWindow(owner);
    g_tipOwner = owner;
    g_tipText = text;
    g_tipW = MulDiv(static_cast<int>(g_tipText.size()) * 14 + 30, dpi, 96);
    g_tipH = MulDiv(36, dpi, 96); // twice Present's corner radius: a pill
    RECT win;
    GetWindowRect(owner, &win);
    MONITORINFO mon{ sizeof(mon) };
    GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &mon);
    g_tipX = std::clamp<int>(win.left + icon.x - g_tipW / 2, mon.rcWork.left, mon.rcWork.right - g_tipW);
    g_tipY = win.top - g_tipH - MulDiv(6, dpi, 96); // above the whole note, clear of the mouse
    g_tipRise = 1;
    if (g_tipY < mon.rcWork.top) // no room: under the icon, below the pointer
    {
        g_tipY = win.top + icon.y + MulDiv(24, dpi, 96);
        g_tipRise = -1;
    }
    g_tipFrom = GetTickCount64();
    PaintTip();
    SetTimer(g_tip, 1, 15, nullptr);
}
