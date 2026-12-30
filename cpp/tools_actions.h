static void SavePresets()
{
    std::ofstream(PresetFile().c_str(), std::ios::binary).write(reinterpret_cast<const char*>(Presets), sizeof(Presets));
}

static void CommitTyping()
{
    int i = g_minTool;
    if (i < 0) return;
    g_minTool = -1;
    if (i == 4 && g_changed) // 00:00 is a real time here
    {
        StopRing();
        g_alarm.hour = std::min(g_edit[0], 23);
        g_alarm.minute = std::min(g_edit[1], 59);
        g_alarm.on = 1;
        SetAlarm(); // setting it to this very minute waits for the next day
    }
    else if (g_changed && g_edit[0] * 60 + g_edit[1] > 0)
    {
        ResetTool(g_tool[i]);
        if (i == 2)
        {
            g_cfg.count = std::min(g_edit[0] * 60 + g_edit[1], 999 * 60 + 59);
            SaveTools();
        }
        else if (g_edit[0] > 0)
        {
            g_pomo[g_phase] = std::min(g_edit[0], 180);
            std::ofstream(PomoFile().c_str(), std::ios::binary).write(reinterpret_cast<const char*>(g_pomo), sizeof(g_pomo));
        }
    }
    PaintTool(i);
}

// one step of the field being typed, wrapping around
static void NudgeField(int i, int dir)
{
    int top = g_field ? 59 : i == 4 ? 23 : i == 2 ? 999 : 180;
    g_edit[g_field] = (g_edit[g_field] + dir + top + 1) % (top + 1);
    g_changed = g_fresh = true;
    PaintTool(i);
}

static void ToolClick(int i, int code)
{
    Tool& t = g_tool[i];
    if (code == 3 || code == 4)
    {
        if (g_minTool != i) // start typing; a second click only changes field
        {
            CommitTyping();
            int total = i == 4 ? g_alarm.hour * 60 + g_alarm.minute : static_cast<int>(TotalMs(i) / 1000);
            g_minTool = i;
            g_edit[0] = total / 60;
            g_edit[1] = total % 60;
            g_changed = false;
        }
        g_field = code - 3;
        g_fresh = true;
        SetForegroundWindow(t.hwnd);
        SetFocus(t.hwnd);
        PaintTool(i);
        return;
    }
    // typing already switches the alarm on: that same click must not switch it off again
    const bool turnsOn = i == 4 && code == 0 && g_minTool == 4 && g_changed && !g_alarm.on;
    CommitTyping(); // any other button keeps what was typed
    if (i == 4)
    {
        if (!turnsOn) AlarmClick(code);
        PaintTool(i);
        return;
    }
    if (code == 0 && i == 2 && t.over) ResetTool(t);
    else if (code == 0)
    {
        if (t.running) t.acc = Elapsed(t);
        else t.start = GetTickCount64();
        t.running = !t.running;
        t.rings = 0;
    }
    else if (code == 1) ResetTool(t);
    else if (code == 2)
    {
        if (g_phase == 0) g_phase = ++g_done % 4 == 0 ? 2 : 1;
        else g_phase = 0;
        ResetTool(t);
    }
    else if (code >= 10)
    {
        int n = PresetCount();
        if (code >= 20)
        {
            for (int k = code - 20; k < 3; k++) Presets[k] = Presets[k + 1];
            Presets[3] = 0;
            g_presetHover = -1;
            g_chipFrom = -1;
            std::fill(g_chipCross, g_chipCross + 4, 0.0f);
            SavePresets();
        }
        else if (code == 14)
        {
            if (n < 4) Presets[n] = g_cfg.count;
            SavePresets();
        }
        else if (GetKeyState(VK_SHIFT) < 0)
        {
            Presets[code - 10] = g_cfg.count;
            SavePresets();
        }
        else { g_cfg.count = Presets[code - 10]; ResetTool(t); SaveTools(); }
    }
    PaintTool(i);
}

static void ToggleTool(int i);
static void OpenTool(int i);

static std::wstring ClockFile()
{
    std::wstring s = LookFile();
    return s.substr(0, s.rfind(L'\\')) + L"\\clock.dat";
}

static std::wstring HourFile()
{
    std::wstring s = LookFile();
    return s.substr(0, s.rfind(L'\\')) + L"\\clock12.dat";
}

static void ToggleHour12()
{
    g_h12 = !g_h12;
    std::ofstream(HourFile().c_str(), std::ios::binary).put(g_h12 ? 1 : 0);
    PaintTool(0);
}

// choose a style: the window springs to the new height while the new face fades in
static void Bounds(HWND hwnd, int i, int x, int y, int w, int h); // below

static void SetClock(int style)
{
    g_clockStyle = style;
    ToolH[0] = ClockH[g_clockStyle];
    std::ofstream(ClockFile().c_str(), std::ios::binary).write(reinterpret_cast<const char*>(&g_clockStyle), sizeof(int));
    HWND hwnd = g_tool[0].hwnd;
    if (!hwnd) return;
    FinishGlide();
    RECT r;
    GetWindowRect(hwnd, &r);
    UINT dpi = GetDpiForWindow(hwnd);
    int w = MulDiv(g_size[0][0] ? g_size[0][0] : ToolW, dpi, 96);
    int h = MulDiv(g_size[0][1] ? g_size[0][1] : ToolH[0], dpi, 96);
    RECT area = WorkArea(r);
    int y = std::clamp<int>(r.top, area.top, std::max<int>(area.top, area.bottom - h));
    if (g_panel) // picked in the settings: switch at once, so the panel's own animation isn't held up
    {
        Bounds(hwnd, 0, r.left, y, w, h);
        PaintTool(0);
        return;
    }
    const ULONGLONG from = GetTickCount64();
    Spring(hwnd, r, RECT{ r.left, y, r.left + w, y + h }, [&]
    {
        g_alpha = static_cast<BYTE>(std::min<ULONGLONG>(255, 40 + (GetTickCount64() - from)));
        PaintTool(0);
    });
    g_alpha = 255;
    PaintTool(0);
}
static void NextClock() { SetClock((g_clockStyle + 1) % 15); } // double-click on the clock

static int ToolHit(HWND hwnd, int i, POINT client)
{
    Fit fit = FitOf(hwnd, i);
    float k = 96.0f / GetDpiForWindow(hwnd);
    RECT rc;
    GetClientRect(hwnd, &rc);
    const float z = BarZoom(rc.right * k);
    const float s = k / z, X = client.x * s, Y = client.y * s, W = rc.right * s;
    if (Y >= 0 && Y < 28 && X >= W - 112 && X < W)
    {
        const int top[4] = { 30, 31, 32, 9 };
        return top[std::min(static_cast<int>((X - (W - 112)) / 28), 3)];
    }
    if (g_plusWnd == hwnd && Y >= 28 && Y < 56 && X >= W - 196 && X < W) // seven icons, as on the notes
        return 50 + PlusAt[std::min(static_cast<int>((X - (W - 196)) / 28), 6)];
    if (g_toolMore == i && !g_toolPic[i].px.empty() && Y >= 28 && Y < 56 && X >= W - 56 && X < W - 28) return 8;
    float x = (client.x * k - fit.x) / fit.z, y = (client.y * k - fit.y) / fit.z;
    for (auto& [r, code] : Buttons(i))
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return code;
    return -1;
}

static std::wstring SizeFile()
{
    std::wstring s = LookFile();
    return s.substr(0, s.rfind(L'\\')) + L"\\toolsize.dat";
}

static void Bounds(HWND hwnd, int i, int x, int y, int w, int h)
{
    int d = MulDiv(24, GetDpiForWindow(hwnd), 96);
    SetWindowPos(hwnd, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowRgn(hwnd, CreateRoundRectRgn(0, 0, w + 1, h + 1, d, d), TRUE);
    PaintTool(i);
}

static void KeepSize(HWND hwnd, int i)
{
    RECT r;
    GetWindowRect(hwnd, &r);
    UINT dpi = GetDpiForWindow(hwnd);
    g_size[i][0] = MulDiv(r.right - r.left, 96, dpi);
    g_size[i][1] = MulDiv(r.bottom - r.top, 96, dpi);
    g_cfg.x[i] = r.left;
    g_cfg.y[i] = r.top;
    SaveTools();
    std::ofstream(SizeFile().c_str(), std::ios::binary).write(reinterpret_cast<const char*>(g_size), sizeof(g_size));
}

// small, tall, wide, big (same shapes as the notes): blink out, then bounce in
static void StepSize(HWND hwnd, int i, int dir)
{
    int now = dir > 0 ? -1 : 0; // a hand-dragged size starts from either end
    for (int k = 0; k < 5; k++)
        if (g_size[i][0] == NoteSizes[k][0] && g_size[i][1] == NoteSizes[k][1]) now = k;
    const int* pick = NoteSizes[(now + dir + 5) % 5]; // the same five shapes as the notes
    UINT dpi = GetDpiForWindow(hwnd);
    int w = MulDiv(pick[0], dpi, 96), h = MulDiv(pick[1], dpi, 96);
    FinishGlide();
    RECT r;
    GetWindowRect(hwnd, &r);
    RECT area = WorkArea(r);
    int x = std::clamp<int>(r.left, area.left, std::max<int>(area.left, area.right - w));
    int y = std::clamp<int>(r.top, area.top, std::max<int>(area.top, area.bottom - h));

    Spring(hwnd, r, RECT{ x, y, x + w, y + h }, [&] { PaintTool(i); });
    KeepSize(hwnd, i);
}

// one shape for everything that is not pinned, all bouncing at once
static void SizeAll(int k)
{
    FinishGlide();
    CommitTyping();
    std::vector<Hop> hops;
    for (auto& n : g_notes)
    {
        if (n->pin || (g_scope && n->folder != std::max(g_scope, 0))) continue;
        RECT a, b;
        GetWindowRect(n->hwnd, &a);
        n->size = static_cast<uint8_t>(k);
        n->cw = n->ch = 0;
        n->big = false;
        Refit(*n, false);
        GetWindowRect(n->hwnd, &b);
        Note* p = n.get();
        if (IsWindowVisible(p->hwnd)) hops.push_back({ p->hwnd, a, b, [p] { Paint(*p); } });
        else Paint(*p);
    }
    for (int i = 0; i < ToolN; i++)
    {
        if (g_toolPin[i] || g_scope > 0) continue; // a folder leaves the tools alone
        g_size[i][0] = NoteSizes[k][0]; // closed tools open in this shape too
        g_size[i][1] = NoteSizes[k][1];
        HWND hwnd = g_tool[i].hwnd;
        if (!hwnd) continue;
        const UINT dpi = GetDpiForWindow(hwnd);
        const int w = MulDiv(NoteSizes[k][0], dpi, 96), h = MulDiv(NoteSizes[k][1], dpi, 96);
        RECT a;
        GetWindowRect(hwnd, &a);
        const RECT area = WorkArea(a);
        const int x = std::clamp<int>(a.left, area.left, std::max<int>(area.left, area.right - w));
        const int y = std::clamp<int>(a.top, area.top, std::max<int>(area.top, area.bottom - h));
        if (IsWindowVisible(hwnd)) hops.push_back({ hwnd, a, RECT{ x, y, x + w, y + h }, [i] { PaintTool(i); } });
        else Bounds(hwnd, i, x, y, w, h);
    }
    SpringAll(hops);
    for (int i = 0; i < ToolN; i++)
        if (g_tool[i].hwnd && !g_toolPin[i] && g_scope <= 0) KeepSize(g_tool[i].hwnd, i);
    std::ofstream(SizeFile().c_str(), std::ios::binary).write(reinterpret_cast<const char*>(g_size), sizeof(g_size));
    Save();
}

// which corner of the window is under this client point, or -1
static int CornerAt(HWND hwnd, POINT p) // edge or corner mask, as on the notes
{
    const int e = EdgeAt(hwnd, p);
    return e ? e : -1;
}

static void DragCorner(HWND hwnd, int i)
{
    const RECT r = PullEdges(hwnd, g_corner, 130, 80);
    Bounds(hwnd, i, r.left, r.top, r.right - r.left, r.bottom - r.top);
}

