// push & swap while dragging (same rules as ..\Drag.cs), included by main.cpp
#pragma once

struct Item
{
    HWND hwnd;
    RECT origin;            // where it belongs (changes after a swap)
    POINT goal;             // where it is gliding to
    float x, y;             // where it is now
    ULONGLONG shake = 0;    // start time of the "can't move" shake
    bool clear = false;     // blur switched off while it is being pushed around
};

static std::vector<Item> g_items;
static RECT g_start{}, g_home{}, g_vacated{};
static bool g_swapped = false;
static int g_locked = -1;                 // just swapped with this one
static std::vector<int> g_stuck;
static UINT_PTR g_glide = 0;
static ULONGLONG g_glideTick = 0;
constexpr int Gap = 6;

static bool Hit(const RECT& a, const RECT& b)
{
    return a.left < b.right && a.right > b.left && a.top < b.bottom && a.bottom > b.top;
}

static bool Touch(RECT a, RECT b)
{
    if ((long long)(a.right - a.left) * (a.bottom - a.top) > (long long)(b.right - b.left) * (b.bottom - b.top))
        std::swap(a, b);
    POINT c{ (a.left + a.right) / 2, (a.top + a.bottom) / 2 };
    return PtInRect(&b, c) != 0;
}

static RECT WorkArea(const RECT& r)
{
    MONITORINFO mi{ sizeof(mi) };
    GetMonitorInfoW(MonitorFromPoint({ (r.left + r.right) / 2, (r.top + r.bottom) / 2 }, MONITOR_DEFAULTTONEAREST), &mi);
    return mi.rcWork;
}

static bool Inside(const RECT& r, const RECT& area)
{
    return r.left >= area.left && r.top >= area.top && r.right <= area.right && r.bottom <= area.bottom;
}

static void Place(HWND h, long x, long y)
{
    SetWindowPos(h, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static void CALLBACK GlideStep(HWND, UINT, UINT_PTR, DWORD)
{
    ULONGLONG now = GetTickCount64();
    if (now == g_glideTick) return;
    float step = 1 - std::exp(-float(now - g_glideTick) / 65);
    g_glideTick = now;
    bool moving = false;
    HDWP batch = BeginDeferWindowPos(static_cast<int>(g_items.size())); // move them all in one go
    for (auto& i : g_items)
    {
        float shake = 0;
        if (i.shake)
        {
            float t = std::min((now - i.shake) / 420.0f, 1.0f);
            shake = 11 * (1 - t) * std::sin(t * 3.14159265f * 7);
            if (t >= 1) i.shake = 0;
        }
        else if (i.x == i.goal.x && i.y == i.goal.y) continue;
        i.x += (i.goal.x - i.x) * step;
        i.y += (i.goal.y - i.y) * step;
        if (std::abs(i.goal.x - i.x) < 0.7f) i.x = float(i.goal.x);
        if (std::abs(i.goal.y - i.y) < 0.7f) i.y = float(i.goal.y);
        if (!IsWindow(i.hwnd)) continue;
        if (!i.clear) { Blur(i.hwnd, 0); i.clear = true; } // moving frosted glass is slow
        long x = std::lround(i.x + shake), y = std::lround(i.y);
        if (batch) batch = DeferWindowPos(batch, i.hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        else Place(i.hwnd, x, y);
        moving = true;
    }
    if (batch) EndDeferWindowPos(batch);
    if (!moving)
    {
        GUITHREADINFO gui{ sizeof(gui) };
        bool dragging = GetGUIThreadInfo(GetCurrentThreadId(), &gui) && (gui.flags & GUI_INMOVESIZE);
        if (!dragging) // everything has landed: frost again
            for (auto& i : g_items)
                if (i.clear) { Blur(i.hwnd, 3); i.clear = false; }
        KillTimer(nullptr, g_glide);
        g_glide = 0;
    }
}

static void RunGlide()
{
    if (g_glide) return;
    g_glideTick = GetTickCount64();
    g_glide = SetTimer(nullptr, 0, 10, GlideStep);
}

// put anything still moving straight to its place
static void FinishGlide()
{
    if (g_glide) { KillTimer(nullptr, g_glide); g_glide = 0; }
    for (auto& i : g_items)
    {
        Place(i.hwnd, i.goal.x, i.goal.y);
        if (i.clear) Blur(i.hwnd, 3);
    }
    g_items.clear();
}

static std::vector<HWND> ToolWindows(); // in tools.h

static void StartPush(HWND self)
{
    FinishGlide();
    GetWindowRect(self, &g_start);
    g_home = g_start;
    g_swapped = false;
    g_locked = -1;
    g_stuck.clear();
    // pinned notes stay out of pushing and swapping
    auto pinned = [](HWND h) { return (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0; };
    if (pinned(self)) return;
    std::vector<HWND> others = ToolWindows();
    for (auto& n : g_notes) others.push_back(n->hwnd);
    for (HWND other : others)
    {
        if (other == self || !IsWindowVisible(other) || pinned(other)) continue;
        RECT r;
        GetWindowRect(other, &r);
        g_items.push_back({ other, r, { r.left, r.top }, float(r.left), float(r.top) });
    }
}

// swap places but keep each size: trade order along the axis they sit apart, outer edges stay
static void Trade(RECT& a, RECT& b)
{
    long aw = a.right - a.left, ah = a.bottom - a.top, bw = b.right - b.left, bh = b.bottom - b.top;
    POINT mine, theirs;
    if (std::max(b.left - a.right, a.left - b.right) >= std::max(b.top - a.bottom, a.top - b.bottom))
    {
        bool right = b.left + b.right >= a.left + a.right;
        theirs = { right ? a.left : a.right - bw, a.top };
        mine = { right ? b.right - aw : b.left, b.top };
    }
    else
    {
        bool below = b.top + b.bottom >= a.top + a.bottom;
        theirs = { a.left, below ? a.top : a.bottom - bh };
        mine = { b.left, below ? b.bottom - ah : b.top };
    }
    RECT area = WorkArea(b);
    auto fit = [&](POINT p, long w, long h)
    {
        long x = std::max(area.left, std::min(p.x, area.right - w));
        long y = std::max(area.top, std::min(p.y, area.bottom - h));
        return RECT{ x, y, x + w, y + h };
    };
    a = fit(mine, aw, ah);
    b = fit(theirs, bw, bh);
}

// pushed out of the way right now: don't snap to it
static bool IsAway(HWND h)
{
    for (auto& i : g_items)
        if (i.hwnd == h) return i.goal.x != i.origin.left || i.goal.y != i.origin.top;
    return false;
}

// who has to move where if the dragged note sits at drop (chain push)
static std::vector<RECT> Arrange(const RECT& drop, int skip, std::vector<int>& stuck)
{
    std::vector<RECT> pos;
    for (auto& i : g_items) pos.push_back(i.origin);
    std::vector<char> held(pos.size(), 0);
    RECT area = WorkArea(drop);
    int budget = 1500;

    auto shove = [&](auto&& again, int i, RECT from) -> bool
    {
        if (i == skip || held[i] || budget-- <= 0) return false;
        RECT o = pos[i];
        long w = o.right - o.left, h = o.bottom - o.top;
        long nx = o.left + o.right >= from.left + from.right ? from.right + Gap : from.left - w - Gap;
        long ny = o.top + o.bottom >= from.top + from.bottom ? from.bottom + Gap : from.top - h - Gap;
        // shorter way first; keep the side it is already leaning to
        const Item& it = g_items[i];
        long costX = std::abs(nx - o.left) - (it.goal.x != it.origin.left ? 40 : 0);
        long costY = std::abs(ny - o.top) - (it.goal.y != it.origin.top ? 40 : 0);
        RECT tries[2] = { { nx, o.top, nx + w, o.bottom }, { o.left, ny, o.right, ny + h } };
        if (costY < costX) std::swap(tries[0], tries[1]);
        for (const RECT& next : tries)
        {
            if (!Inside(next, area) || Hit(next, drop)) continue;
            // only a small step aside: rather be covered than fly across the screen
            if (std::abs(next.left - it.origin.left) > w * 6 / 10 || std::abs(next.top - it.origin.top) > h * 6 / 10) continue;
            auto backupPos = pos;
            auto backupHeld = held;
            pos[i] = next;
            held[i] = 1;
            bool ok = true;
            for (int j = 0; j < (int)pos.size() && ok; j++)
                if (j != i && Hit(pos[i], pos[j])) ok = again(again, j, pos[i]);
            if (ok) return true;
            pos = backupPos;
            held = backupHeld;
        }
        return false;
    };

    stuck.clear();
    for (int i = 0; i < (int)pos.size(); i++)
        if (i != skip && !held[i] && Hit(drop, pos[i]) && !shove(shove, i, drop)) stuck.push_back(i);
    return pos;
}

static void Show(const std::vector<RECT>& pos, const std::vector<int>& stuck)
{
    for (size_t i = 0; i < g_items.size(); i++) g_items[i].goal = { pos[i].left, pos[i].top };
    for (int i : stuck)
        if (std::find(g_stuck.begin(), g_stuck.end(), i) == g_stuck.end()) g_items[i].shake = GetTickCount64();
    g_stuck = stuck;
    RunGlide();
}

static void ShowOrigins()
{
    std::vector<RECT> pos;
    for (auto& i : g_items) pos.push_back(i.origin);
    Show(pos, {});
}

// where the others would go if it were let go here. Always worked out from where they belong,
// so whatever was only passed over goes straight back
static std::vector<RECT> Preview(const RECT& me, std::vector<int>& stuck)
{
    int partner = -1;
    RECT was{};
    for (int i = 0; i < (int)g_items.size(); i++)
    {
        if (!Touch(me, g_items[i].origin)) continue;
        // sizes differ (notes and tools), so trade places rather than whole rectangles.
        // Only neighbours trade: a far old place would throw the other one across the screen
        RECT mine = g_home, theirs = g_items[i].origin;
        was = theirs;
        Trade(mine, theirs);
        if (std::abs(theirs.left - was.left) > was.right - was.left + 40
            || std::abs(theirs.top - was.top) > was.bottom - was.top + 40) continue;
        g_items[i].origin = theirs;
        partner = i;
        break;
    }
    auto pos = Arrange(me, partner, stuck);
    if (partner >= 0) g_items[partner].origin = was;
    return pos;
}

// called while dragging; on = false while Alt is held
static void MovePush(const RECT& me, bool on)
{
    if (!on) { ShowOrigins(); return; }
    std::vector<int> stuck;
    auto pos = Preview(me, stuck);
    Show(pos, stuck); // one that has no room just gives a little shake
    // timer messages starve while the mouse moves fast, so step here too
    GlideStep(nullptr, 0, 0, 0);
}

// released: the dragged note stays exactly where it was put. Others move aside when there is
// room; when there is none they stay and it simply lies on top of them
static RECT DropPush(const RECT& me, bool on)
{
    if (!on || (me.left == g_start.left && me.top == g_start.top)) { ShowOrigins(); return me; }
    std::vector<int> stuck;
    auto pos = Preview(me, stuck);
    Show(pos, {});
    return me;
}
