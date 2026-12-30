// screenshot pinned on the desktop: Ctrl+Alt+S (or the palette), drag a box, it stays on top.
// Ctrl+Alt+T instead copies the text in the box; so does T on a pinned picture.
// included by main.cpp before palette.h
#pragma once
#include <thread>
#include "ocr.h"

struct ShotBitmap // a top-down 32-bit bitmap with its own DC
{
    HDC dc = nullptr;
    HBITMAP bmp = nullptr;
    HGDIOBJ old = nullptr;
    DWORD* px = nullptr;
    int w = 0, h = 0;
    bool Make(int width, int height)
    {
        Free();
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = width;
        bi.bmiHeader.biHeight = -height;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bmp = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, reinterpret_cast<void**>(&px), nullptr, 0);
        if (!bmp) return false;
        dc = CreateCompatibleDC(nullptr);
        old = SelectObject(dc, bmp);
        w = width;
        h = height;
        return true;
    }
    void Free()
    {
        if (dc) { SelectObject(dc, old); DeleteDC(dc); }
        if (bmp) DeleteObject(bmp);
        dc = nullptr; bmp = nullptr; px = nullptr; w = h = 0;
    }
};

struct ShotPin { ShotBitmap src; float zoom = 1; };

static HWND g_shotHost = nullptr, g_shotPick = nullptr;
static ShotBitmap g_shotFull, g_shotDim, g_shotBack;
static POINT g_shotFrom{}, g_shotTo{};
static bool g_shotDrag = false, g_shotRead = false; // read: the box is for its text
static HWND g_shotToast = nullptr;

static uint32_t ShotAccent() { return T().accent[1]; }

// ---------- the pinned picture ----------

// draw at its zoom with round corners and a thin accent edge; position and size change in one go
static void ShotShow(HWND hwnd, ShotPin& pin, POINT at)
{
    const int w = std::max(1, static_cast<int>(pin.src.w * pin.zoom + 0.5f));
    const int h = std::max(1, static_cast<int>(pin.src.h * pin.zoom + 0.5f));
    ShotBitmap out;
    if (!out.Make(w, h)) return;
    SetStretchBltMode(out.dc, HALFTONE);
    SetBrushOrgEx(out.dc, 0, 0, nullptr);
    StretchBlt(out.dc, 0, 0, w, h, pin.src.dc, 0, 0, pin.src.w, pin.src.h, SRCCOPY);
    GdiFlush();
    const float r = std::min(8 * GetDpiForSystem() / 96.0f, std::min(w, h) / 2.0f);
    const int rim = static_cast<int>(r) + 2;
    const uint32_t edge = ShotAccent();
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
        {
            DWORD& p = out.px[y * w + x];
            if (x >= rim && x < w - rim && y >= rim && y < h - rim) { p |= 0xFF000000; continue; }
            const float qx = std::fabs(x + 0.5f - w / 2.0f) - (w / 2.0f - r);
            const float qy = std::fabs(y + 0.5f - h / 2.0f) - (h / 2.0f - r);
            const float d = std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - r;
            const float a = std::clamp(0.5f - d, 0.0f, 1.0f), line = 0.75f * std::clamp(d + 2.0f, 0.0f, 1.0f);
            DWORD made = static_cast<DWORD>(a * 255 + 0.5f) << 24;
            for (int k = 0; k < 24; k += 8) // premultiplied
            {
                const float c = (p >> k & 255) * (1 - line) + (edge >> k & 255) * line;
                made |= static_cast<DWORD>(c * a + 0.5f) << k;
            }
            p = made;
        }
    SIZE size{ w, h };
    POINT zero{};
    BLENDFUNCTION blend{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(hwnd, nullptr, &at, &size, out.dc, &zero, 0, &blend, ULW_ALPHA);
    out.Free();
}

static void ShotCopy(HWND hwnd, const ShotBitmap& b)
{
    if (!OpenClipboard(hwnd)) return;
    EmptyClipboard();
    const size_t bytes = static_cast<size_t>(b.w) * b.h * 4;
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPINFOHEADER) + bytes))
    {
        auto head = static_cast<BITMAPINFOHEADER*>(GlobalLock(mem));
        *head = { sizeof(BITMAPINFOHEADER), b.w, b.h, 1, 32, BI_RGB };
        DWORD* rows = reinterpret_cast<DWORD*>(head + 1);
        for (int y = 0; y < b.h; y++) // the clipboard wants the bottom row first
            std::copy(b.px + y * b.w, b.px + (y + 1) * b.w, rows + (b.h - 1 - y) * b.w);
        GlobalUnlock(mem);
        if (!SetClipboardData(CF_DIB, mem)) GlobalFree(mem);
    }
    CloseClipboard();
}

// ---------- text out of a picture ----------

struct ShotText { bool ok = false; std::wstring text; };

// a small note near the bottom of the screen that goes away by itself
static void ShotToast(const std::wstring& s)
{
    if (g_shotToast) DestroyWindow(g_shotToast);
    const float k = GetDpiForSystem() / 96.0f;
    const int w = static_cast<int>(420 * k), h = static_cast<int>(44 * k);
    ShotBitmap out;
    if (!out.Make(w, h)) return;
    POINT mouse;
    GetCursorPos(&mouse);
    MONITORINFO info{ sizeof(info) };
    GetMonitorInfoW(MonitorFromPoint(mouse, MONITOR_DEFAULTTONEAREST), &info);
    POINT at{ (info.rcWork.left + info.rcWork.right - w) / 2, info.rcWork.bottom - h - static_cast<int>(40 * k) };
    g_shotToast = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
        L"RiceShot", L"", WS_POPUP, at.x, at.y, w, h, nullptr, nullptr, g_instance, nullptr);
    IDWriteTextFormat* f = nullptr;
    if (!g_shotToast || FAILED(g_dwrite->CreateTextFormat(L"Microsoft JhengHei UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 14, L"zh-TW", &f))) { out.Free(); return; }
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    RECT rc{ 0, 0, w, h };
    g_rt->BindDC(out.dc, &rc);
    g_rt->BeginDraw();
    g_rt->SetTransform(D2D1::Matrix3x2F::Scale(k, k));
    g_rt->Clear(D2D1::ColorF(0, 0.0f));
    const D2D1_ROUNDED_RECT box = D2D1::RoundedRect(D2D1::RectF(1, 1, 419, 43), 12, 12);
    g_brush->SetColor(D2D1::ColorF(T().bg, 0.96f));
    g_rt->FillRoundedRectangle(box, g_brush);
    g_brush->SetColor(D2D1::ColorF(ShotAccent(), 0.7f));
    g_rt->DrawRoundedRectangle(box, g_brush, 1);
    g_brush->SetColor(D2D1::ColorF(Ink()));
    g_rt->DrawText(s.c_str(), static_cast<UINT32>(s.size()), f, D2D1::RectF(14, 0, 406, 44), g_brush, D2D1_DRAW_TEXT_OPTIONS_CLIP);
    g_rt->SetTransform(D2D1::Matrix3x2F::Identity());
    g_rt->EndDraw();
    f->Release();
    SIZE size{ w, h };
    POINT zero{};
    BLENDFUNCTION blend{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(g_shotToast, nullptr, &at, &size, out.dc, &zero, 0, &blend, ULW_ALPHA);
    out.Free();
    ShowWindow(g_shotToast, SW_SHOWNA);
    SetTimer(g_shotToast, 3, 2200, nullptr);
}

// recognise on a worker thread, so nothing freezes; the answer comes back to the host window
static void ShotReadText(HDC from, int x, int y, int w, int h)
{
    // small print reads better doubled; very large pictures have to be shrunk
    const float by = std::min(2.0f, static_cast<float>(OcrLongestSide()) / std::max(w, h));
    const int bw = std::max(40, static_cast<int>(w * by)), bh = std::max(40, static_cast<int>(h * by));
    ShotBitmap big;
    if (!big.Make(bw, bh)) return;
    SetStretchBltMode(big.dc, HALFTONE);
    SetBrushOrgEx(big.dc, 0, 0, nullptr);
    StretchBlt(big.dc, 0, 0, bw, bh, from, x, y, w, h, SRCCOPY);
    GdiFlush();
    std::vector<uint32_t> px(big.px, big.px + static_cast<size_t>(bw) * bh);
    big.Free();
    ShotToast(L"辨識中…");
    std::thread([px = std::move(px), bw, bh, host = g_shotHost]() mutable
    {
        auto got = new ShotText;
        got->ok = OcrText(std::move(px), bw, bh, got->text);
        if (!PostMessageW(host, WM_APP + 1, 0, reinterpret_cast<LPARAM>(got))) delete got;
    }).detach();
}

static void ShotGotText(const ShotText& got)
{
    if (!got.ok) { ShotToast(L"無法辨識，請先在 Windows 語言設定安裝文字辨識"); return; }
    if (got.text.empty()) { ShotToast(L"沒有找到文字"); return; }
    if (!OpenClipboard(g_shotHost)) { ShotToast(L"剪貼簿忙線中，再試一次"); return; }
    EmptyClipboard();
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (got.text.size() + 1) * sizeof(wchar_t)))
    {
        wchar_t* to = static_cast<wchar_t*>(GlobalLock(mem));
        std::copy(got.text.c_str(), got.text.c_str() + got.text.size() + 1, to);
        GlobalUnlock(mem);
        if (!SetClipboardData(CF_UNICODETEXT, mem)) GlobalFree(mem);
    }
    CloseClipboard();
    std::wstring first = got.text.substr(0, got.text.find(L'\r'));
    if (first.size() > 22) first = first.substr(0, 22) + L"…";
    ShotToast(L"已複製：" + first);
}

// drag to move, wheel to resize, Ctrl+C to copy, double click / right click / Esc to close
static LRESULT CALLBACK ShotPinProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    auto pin = reinterpret_cast<ShotPin*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!pin) return DefWindowProcW(hwnd, msg, wp, lp);
    switch (msg)
    {
    case WM_NCHITTEST: return HTCAPTION;
    case WM_NCLBUTTONDBLCLK:
    case WM_NCRBUTTONUP:
        DestroyWindow(hwnd);
        return 0;
    case WM_NCRBUTTONDOWN: return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) DestroyWindow(hwnd);
        else if (wp == 'C' && GetKeyState(VK_CONTROL) < 0) ShotCopy(hwnd, pin->src);
        else if (wp == 'T') ShotReadText(pin->src.dc, 0, 0, pin->src.w, pin->src.h);
        return 0;
    case WM_MOUSEWHEEL:
    {
        RECT r;
        GetWindowRect(hwnd, &r);
        const float least = std::min(1.0f, 40.0f / std::min(pin->src.w, pin->src.h));
        const float zoom = std::clamp(pin->zoom * (GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1.1f : 1 / 1.1f), least, 3.0f);
        const float by = zoom / pin->zoom; // grow around the mouse
        const POINT mouse{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
        pin->zoom = zoom;
        ShotShow(hwnd, *pin, { mouse.x - static_cast<LONG>((mouse.x - r.left) * by), mouse.y - static_cast<LONG>((mouse.y - r.top) * by) });
        return 0;
    }
    case WM_NCDESTROY:
        pin->src.Free();
        delete pin;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void ShotPinAt(const RECT& box, POINT origin) // box: inside the captured picture
{
    auto pin = new ShotPin;
    if (!pin->src.Make(box.right - box.left, box.bottom - box.top)) { delete pin; return; }
    BitBlt(pin->src.dc, 0, 0, pin->src.w, pin->src.h, g_shotFull.dc, box.left, box.top, SRCCOPY);
    const POINT at{ origin.x + box.left, origin.y + box.top };
    HWND hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"RiceShotPin", L"RiceNotes",
        WS_POPUP, at.x, at.y, pin->src.w, pin->src.h, nullptr, nullptr, g_instance, nullptr);
    if (!hwnd) { pin->src.Free(); delete pin; return; }
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pin));
    ShotShow(hwnd, *pin, at); // exactly where it was taken
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
}

// ---------- choosing the box ----------

static RECT ShotBox()
{
    return { std::max(0L, std::min(g_shotFrom.x, g_shotTo.x)), std::max(0L, std::min(g_shotFrom.y, g_shotTo.y)),
        std::min<LONG>(g_shotFull.w, std::max(g_shotFrom.x, g_shotTo.x)), std::min<LONG>(g_shotFull.h, std::max(g_shotFrom.y, g_shotTo.y)) };
}

static LRESULT CALLBACK ShotPickProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    const POINT mouse{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
    switch (msg)
    {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        BitBlt(g_shotBack.dc, 0, 0, g_shotBack.w, g_shotBack.h, g_shotDim.dc, 0, 0, SRCCOPY);
        if (g_shotDrag)
        {
            RECT b = ShotBox();
            BitBlt(g_shotBack.dc, b.left, b.top, b.right - b.left, b.bottom - b.top, g_shotFull.dc, b.left, b.top, SRCCOPY);
            const uint32_t c = ShotAccent();
            HBRUSH brush = CreateSolidBrush(RGB(c >> 16 & 255, c >> 8 & 255, c & 255));
            InflateRect(&b, 1, 1);
            FrameRect(g_shotBack.dc, &b, brush);
            DeleteObject(brush);
        }
        BitBlt(dc, 0, 0, g_shotBack.w, g_shotBack.h, g_shotBack.dc, 0, 0, SRCCOPY);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN:
        g_shotFrom = g_shotTo = mouse;
        g_shotDrag = true;
        SetCapture(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_MOUSEMOVE:
        if (g_shotDrag) { g_shotTo = mouse; InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;
    case WM_LBUTTONUP:
    {
        if (!g_shotDrag) return 0;
        g_shotTo = mouse;
        g_shotDrag = false;
        const RECT b = ShotBox();
        RECT all;
        GetWindowRect(hwnd, &all);
        ReleaseCapture();
        ShowWindow(hwnd, SW_HIDE);
        if (b.right - b.left >= 8 && b.bottom - b.top >= 8)
        {
            if (g_shotRead) ShotReadText(g_shotFull.dc, b.left, b.top, b.right - b.left, b.bottom - b.top);
            else ShotPinAt(b, { all.left, all.top });
        }
        DestroyWindow(hwnd);
        return 0;
    }
    case WM_RBUTTONUP: DestroyWindow(hwnd); return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) DestroyWindow(hwnd);
        return 0;
    case WM_ACTIVATE: // switching away cancels
        if (LOWORD(wp) == WA_INACTIVE) PostMessageW(hwnd, WM_CLOSE, 0, 0);
        return 0;
    case WM_NCDESTROY:
        g_shotPick = nullptr;
        g_shotDrag = false;
        g_shotFull.Free();
        g_shotDim.Free();
        g_shotBack.Free();
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void StartShot(bool read)
{
    if (g_shotPick) return;
    g_shotRead = read;
    if (g_shotToast) DestroyWindow(g_shotToast); // not part of the picture
    const int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int w = GetSystemMetrics(SM_CXVIRTUALSCREEN), h = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (!g_shotFull.Make(w, h) || !g_shotDim.Make(w, h) || !g_shotBack.Make(w, h))
    {
        g_shotFull.Free();
        g_shotDim.Free();
        g_shotBack.Free();
        return;
    }
    HDC screen = GetDC(nullptr);
    BitBlt(g_shotFull.dc, 0, 0, w, h, screen, x, y, SRCCOPY | CAPTUREBLT); // our own layered notes too
    ReleaseDC(nullptr, screen);
    GdiFlush();
    for (size_t i = 0, n = static_cast<size_t>(w) * h; i < n; i++) // the same picture, a little darker
        g_shotDim.px[i] = (g_shotFull.px[i] >> 1 & 0x7F7F7F) + (g_shotFull.px[i] >> 3 & 0x1F1F1F);
    g_shotPick = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"RiceShotPick", L"RiceNotes", WS_POPUP,
        x, y, w, h, nullptr, nullptr, g_instance, nullptr);
    if (!g_shotPick)
    {
        g_shotFull.Free();
        g_shotDim.Free();
        g_shotBack.Free();
        return;
    }
    ShowWindow(g_shotPick, SW_SHOW);
    SetForegroundWindow(g_shotPick);
    SetFocus(g_shotPick);
}

// from the palette: wait until it has gone, so it is not in the picture
static void ShotSoon(bool read) { SetTimer(g_shotHost, read ? 2 : 1, 200, nullptr); }

static LRESULT CALLBACK ShotHostProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    // one class for the hidden host (hot keys, answers) and for the toast (its timer)
    if (msg == WM_HOTKEY) { StartShot(wp == 2); return 0; }
    if (msg == WM_TIMER && wp == 3) { DestroyWindow(hwnd); return 0; }
    if (msg == WM_TIMER) { KillTimer(hwnd, wp); StartShot(wp == 2); return 0; }
    if (msg == WM_APP + 1)
    {
        std::unique_ptr<ShotText> got(reinterpret_cast<ShotText*>(lp));
        ShotGotText(*got);
        return 0;
    }
    if (msg == WM_NCDESTROY && hwnd == g_shotToast) g_shotToast = nullptr;
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void InitShot()
{
    WNDCLASSW wc{};
    wc.hInstance = g_instance;
    wc.lpfnWndProc = ShotHostProc;
    wc.lpszClassName = L"RiceShot";
    RegisterClassW(&wc);
    wc.lpfnWndProc = ShotPickProc;
    wc.hCursor = LoadCursorW(nullptr, IDC_CROSS);
    wc.lpszClassName = L"RiceShotPick";
    RegisterClassW(&wc);
    wc.lpfnWndProc = ShotPinProc;
    wc.hCursor = LoadCursorW(nullptr, IDC_SIZEALL);
    wc.lpszClassName = L"RiceShotPin";
    RegisterClassW(&wc);
    g_shotHost = CreateWindowExW(0, L"RiceShot", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, g_instance, nullptr);
    if (!g_shotHost) return;
    // its shortcuts live with the others in hotkeys.h, so the settings can change them
}
