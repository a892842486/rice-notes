// drag an edge or corner to any size, for notes and time tools alike. included by main.cpp after Refit
#pragma once

static int g_edge = 0;      // edges being dragged: 1 left, 2 right, 4 top, 8 bottom
static RECT g_edgeFrom{};   // window and mouse when that drag began
static POINT g_edgeAt{};

// which edges are under this client point, 0 = none
static int EdgeAt(HWND hwnd, POINT p)
{
    RECT rc;
    GetClientRect(hwnd, &rc);
    UINT dpi = GetDpiForWindow(hwnd);
    int thin = MulDiv(10, dpi, 96), corner = MulDiv(24, dpi, 96);
    int e = (p.x < thin ? 1 : p.x >= rc.right - thin ? 2 : 0) | (p.y < thin ? 4 : p.y >= rc.bottom - thin ? 8 : 0);
    if (e & 3) e |= p.y < corner ? 4 : p.y >= rc.bottom - corner ? 8 : 0;
    if (e & 12) e |= p.x < corner ? 1 : p.x >= rc.right - corner ? 2 : 0;
    return e;
}

static LPCWSTR EdgeCursor(int e)
{
    if (e == 5 || e == 10) return IDC_SIZENWSE;
    if (e == 6 || e == 9) return IDC_SIZENESW;
    return e & 3 ? IDC_SIZEWE : IDC_SIZENS;
}

// the box as dragged so far; the moving edges line up with the screen and any other window (Alt = free)
static RECT PullEdges(HWND self, int edge, int minW, int minH)
{
    POINT p;
    GetCursorPos(&p);
    UINT dpi = GetDpiForWindow(self);
    const LONG mw = MulDiv(minW, dpi, 96), mh = MulDiv(minH, dpi, 96);
    RECT r = g_edgeFrom;
    const LONG dx = p.x - g_edgeAt.x, dy = p.y - g_edgeAt.y;
    if (edge & 1) r.left += dx;
    if (edge & 2) r.right += dx;
    if (edge & 4) r.top += dy;
    if (edge & 8) r.bottom += dy;
    if (g_snap && GetKeyState(VK_MENU) >= 0)
    {
        const LONG x = edge & 1 ? r.left : r.right, y = edge & 4 ? r.top : r.bottom;
        LONG bx = MulDiv(14, dpi, 96), by = bx, toX = x, toY = y;
        auto tryX = [&](LONG v) { if (std::abs(v - x) < bx) { bx = std::abs(v - x); toX = v; } };
        auto tryY = [&](LONG v) { if (std::abs(v - y) < by) { by = std::abs(v - y); toY = v; } };
        const RECT area = WorkArea(g_edgeFrom);
        tryX(edge & 1 ? area.left + g_gap : area.right - g_gap);
        tryY(edge & 4 ? area.top + g_gap : area.bottom - g_gap);
        std::vector<HWND> others = ToolWindows();
        for (auto& o : g_notes) others.push_back(o->hwnd);
        for (HWND other : others)
        {
            if (other == self || !IsWindowVisible(other)) continue;
            RECT o;
            GetWindowRect(other, &o);
            tryX(edge & 1 ? o.left : o.right);
            tryX(edge & 1 ? o.right + g_gap : o.left - g_gap);
            tryY(edge & 4 ? o.top : o.bottom);
            tryY(edge & 4 ? o.bottom + g_gap : o.top - g_gap);
        }
        if (edge & 1) r.left = toX; else if (edge & 2) r.right = toX;
        if (edge & 4) r.top = toY; else if (edge & 8) r.bottom = toY;
    }
    if (r.right - r.left < mw) { if (edge & 1) r.left = r.right - mw; else r.right = r.left + mw; }
    if (r.bottom - r.top < mh) { if (edge & 4) r.top = r.bottom - mh; else r.bottom = r.top + mh; }
    return r;
}

static void StartEdge(Note& n, int edge)
{
    FinishGlide();
    g_edge = edge;
    GetWindowRect(n.hwnd, &g_edgeFrom);
    GetCursorPos(&g_edgeAt);
    SetCapture(n.hwnd);
    Blur(n.hwnd, 0);
}

static void EdgeBounds(Note& n, const RECT& r) // also used by arrange.h
{
    const int w = r.right - r.left, h = r.bottom - r.top, d = MulDiv(24, GetDpiForWindow(n.hwnd), 96);
    SetWindowPos(n.hwnd, nullptr, r.left, r.top, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowRgn(n.hwnd, CreateRoundRectRgn(0, 0, w + 1, h + 1, d, d), TRUE);
    PlacePicture(n, 0, 0, 1); // never show an empty edge
    Paint(n);
}

static void DragEdge(Note& n)
{
    EdgeBounds(n, PullEdges(n.hwnd, g_edge, 180, 100));
}

static void EndEdge(Note& n)
{
    g_edge = 0;
    RECT r;
    GetWindowRect(n.hwnd, &r);
    UINT dpi = GetDpiForWindow(n.hwnd);
    n.cw = MulDiv(r.right - r.left, 96, dpi);
    n.ch = MulDiv(r.bottom - r.top, 96, dpi);
    n.x = r.left;
    n.y = r.top;
    n.big = false;
    Blur(n.hwnd, 3);
    Paint(n);
    QueueSave(n.hwnd);
}
