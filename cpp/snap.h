// ---------- snapping (same rules as the C# version) ----------

static POINT g_grab{}; // cursor position inside the dragged note
constexpr UINT_PTR MoveTimer = 2;

// Only the snap offset is springy, so free dragging still follows the mouse 1:1.
static POINT g_raw{}, g_goal{};     // where the mouse puts the note / where it snaps to
static float g_off[2]{}, g_vel[2]{}; // current offset from g_raw and its speed
static ULONGLONG g_tick = 0;

static void SpringStep(HWND hwnd)
{
    ULONGLONG now = GetTickCount64();
    float dt = std::min((now - g_tick) / 1000.0f, 0.05f) / 4;
    g_tick = now;
    const float stiffness = 600, damping = 24; // lower damping = bouncier
    float want[2] = { float(g_goal.x - g_raw.x), float(g_goal.y - g_raw.y) };
    for (int step = 0; step < 4; step++)
        for (int i = 0; i < 2; i++)
        {
            g_vel[i] += ((want[i] - g_off[i]) * stiffness - g_vel[i] * damping) * dt;
            g_off[i] += g_vel[i] * dt;
        }
    SetWindowPos(hwnd, nullptr, g_raw.x + std::lround(g_off[0]), g_raw.y + std::lround(g_off[1]),
        0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static std::vector<HWND> ToolWindows(); // in tools.h
static void RememberTools();            // in tools.h

// snapping and push-and-swap can each be turned off from the tray menu
static bool g_snap = true, g_swap = true;
static std::wstring BehaveFile()
{
    std::wstring s = LookFile();
    return s.substr(0, s.rfind(L'\\')) + L"\\behave.dat";
}
static void LoadBehave()
{
    LoadSys();
    const int v = std::ifstream(BehaveFile().c_str(), std::ios::binary).get();
    if (v >= 0 && v < 4) { g_snap = (v & 1) != 0; g_swap = (v & 2) != 0; }
}
static void SaveBehave()
{
    std::ofstream(BehaveFile().c_str(), std::ios::binary).put(static_cast<char>((g_snap ? 1 : 0) | (g_swap ? 2 : 0)));
}
static void ResetBehave() // part of restore defaults (panel.h)
{
    g_snap = g_swap = true;
    g_gap = 6;
    SaveGap();
    std::copy(HotDefault, HotDefault + 5, g_keys);
    g_palOn = true;
    g_taskbar = false;
    for (auto& n : g_notes) ApplyTaskbar(n->hwnd);
    SaveSys();
    RegisterKeys();
    SaveBehave();
}

// line up with screen edges, other notes and tools: 6px gap or aligned sides
static void SnapRect(HWND self, RECT& r, POINT cursor, int dist)
{
    const int gap = g_gap;
    int w = r.right - r.left, h = r.bottom - r.top;
    int x = r.left, y = r.top;
    int bestX = dist, bestY = dist, newX = x, newY = y;
    auto tryX = [&](int v) { if (std::abs(v - x) < bestX) { bestX = std::abs(v - x); newX = v; } };
    auto tryY = [&](int v) { if (std::abs(v - y) < bestY) { bestY = std::abs(v - y); newY = v; } };

    MONITORINFO mi{ sizeof(mi) };
    GetMonitorInfoW(MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST), &mi);
    RECT area = mi.rcWork;
    tryX(area.left + gap); tryX(area.right - w - gap);
    tryY(area.top + gap);  tryY(area.bottom - h - gap);

    std::vector<HWND> others = ToolWindows();
    for (auto& p : g_notes) others.push_back(p->hwnd);
    for (HWND other : others)
    {
        if (other == self || !IsWindowVisible(other) || IsAway(other)) continue;
        RECT o, hit;
        GetWindowRect(other, &o);
        if (IntersectRect(&hit, &r, &o)) continue; // already overlapping: don't stick
        if (r.top < o.bottom + dist && r.bottom > o.top - dist)
        {
            tryX(o.right + gap); tryX(o.left - gap - w);
            tryX(o.left);        tryX(o.right - w);
        }
        if (r.left < o.right + dist && r.right > o.left - dist)
        {
            tryY(o.bottom + gap); tryY(o.top - gap - h);
            tryY(o.top);          tryY(o.bottom - h);
        }
    }
    r = { newX, newY, newX + w, newY + h };
}

