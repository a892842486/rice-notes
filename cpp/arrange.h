// tidy up notes and tools, and start with Windows. included by main.cpp before palette.h
#pragma once
#pragma comment(lib, "advapi32.lib")

static std::vector<std::pair<HWND, POINT>> g_before; // positions before the last tidy

static std::vector<std::pair<HWND, RECT>> g_filled; // places and sizes before the last fill

// give a note or a tool this rectangle and remember it
static void SetBox(HWND hwnd, const RECT& r)
{
    for (auto& n : g_notes)
        if (n->hwnd == hwnd)
        {
            UINT dpi = GetDpiForWindow(hwnd);
            EdgeBounds(*n, r);
            n->x = r.left;
            n->y = r.top;
            n->cw = MulDiv(r.right - r.left, 96, dpi);
            n->ch = MulDiv(r.bottom - r.top, 96, dpi);
            n->big = false;
            return;
        }
    for (int i = 0; i < ToolN; i++)
        if (g_tool[i].hwnd == hwnd)
        {
            Bounds(hwnd, i, r.left, r.top, r.right - r.left, r.bottom - r.top);
            KeepSize(hwnd, i);
        }
}

// share the whole screen among everything showing
static void FillAll()
{
    FinishGlide();
    std::vector<HWND> all;
    for (auto& n : g_notes)
        if (!n->pin && IsWindowVisible(n->hwnd)) all.push_back(n->hwnd);
    for (HWND h : ToolWindows())
        if (IsWindowVisible(h)) all.push_back(h);
    if (all.empty()) return;
    POINT at;
    GetCursorPos(&at);
    RECT area = WorkArea(RECT{ at.x, at.y, at.x, at.y });
    const int count = static_cast<int>(all.size());
    const int cols = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(count))));
    const int rows = (count + cols - 1) / cols;
    const long tall = (area.bottom - area.top - Gap * (rows + 1)) / rows;
    g_filled.clear();
    for (int i = 0; i < count; i++)
    {
        const int row = i / cols, inRow = std::min(cols, count - row * cols); // a short last row stretches
        const long wide = (area.right - area.left - Gap * (inRow + 1)) / inRow;
        RECT before, r;
        GetWindowRect(all[i], &before);
        r.left = area.left + Gap + (i % cols) * (wide + Gap);
        r.top = area.top + Gap + row * (tall + Gap);
        r.right = r.left + wide;
        r.bottom = r.top + tall;
        g_filled.push_back({ all[i], before });
        SetBox(all[i], r);
    }
    Save();
}

// glide windows to their new places and remember them
static void GlideTo(const std::vector<std::pair<HWND, POINT>>& moves)
{
    FinishGlide();
    for (auto& [hwnd, to] : moves)
    {
        if (!IsWindow(hwnd) || !IsWindowVisible(hwnd)) continue;
        RECT r;
        GetWindowRect(hwnd, &r);
        g_items.push_back({ hwnd, r, to, float(r.left), float(r.top) });
        for (auto& n : g_notes)
            if (n->hwnd == hwnd) { n->x = to.x; n->y = to.y; }
    }
    RememberTools();
    Save();
    RunGlide();
}

// 0 left, 1 right: columns. 2 top, 3 bottom: rows
static void Tidy(int side)
{
    g_filled.clear();
    std::vector<HWND> all;
    for (auto& n : g_notes)
        if (!n->pin) all.push_back(n->hwnd); // pinned ones stay where they are, as with fill
    for (HWND h : ToolWindows()) all.push_back(h);
    POINT at;
    GetCursorPos(&at);
    RECT area = WorkArea(RECT{ at.x, at.y, at.x, at.y });
    long wide = area.right - area.left, tall = area.bottom - area.top;
    bool rows = side >= 2;
    long along = Gap, across = Gap, thick = 0;
    std::vector<std::pair<HWND, POINT>> moves;
    g_before.clear();
    for (HWND h : all)
    {
        if (!IsWindowVisible(h)) continue;
        RECT r;
        GetWindowRect(h, &r);
        long w = r.right - r.left, t = r.bottom - r.top;
        long len = rows ? w : t, deep = rows ? t : w;
        if (along > Gap && along + len + Gap > (rows ? wide : tall)) // next row / column
        {
            across += thick + Gap;
            along = Gap;
            thick = 0;
        }
        long x = rows ? along : across, y = rows ? across : along;
        if (side == 1) x = wide - across - w;
        if (side == 3) y = tall - across - t;
        // never off screen, even when there are too many
        x = std::clamp(x, 0L, std::max(0L, wide - w));
        y = std::clamp(y, 0L, std::max(0L, tall - t));
        g_before.push_back({ h, { r.left, r.top } });
        moves.push_back({ h, { area.left + x, area.top + y } });
        along += len + Gap;
        thick = std::max(thick, deep);
    }
    GlideTo(moves);
}

static void UndoTidy()
{
    if (g_before.empty()) return;
    GlideTo(g_before);
    g_before.clear();
}

// back to how it was before the last tidy or fill
static void UndoLayout()
{
    if (g_filled.empty()) { UndoTidy(); return; }
    for (auto& [hwnd, r] : g_filled)
        if (IsWindow(hwnd)) SetBox(hwnd, r);
    g_filled.clear();
    Save();
}

static const wchar_t* RunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static bool AutoStart()
{
    return RegGetValueW(HKEY_CURRENT_USER, RunKey, L"RiceNotesCpp", RRF_RT_REG_SZ, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
}
static void ToggleAutoStart()
{
    if (AutoStart()) { RegDeleteKeyValueW(HKEY_CURRENT_USER, RunKey, L"RiceNotesCpp"); return; }
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring cmd = L"\"" + std::wstring(exe) + L"\"";
    RegSetKeyValueW(HKEY_CURRENT_USER, RunKey, L"RiceNotesCpp", REG_SZ, cmd.c_str(),
        static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
}
