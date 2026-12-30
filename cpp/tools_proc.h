static HWND g_pressedOn = nullptr; // a button-up only counts where the button went down

static LRESULT CALLBACK ToolProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    int i = -1;
    for (int k = 0; k < ToolN; k++)
        if (g_tool[k].hwnd == hwnd) i = k;
    if (i < 0) return DefWindowProcW(hwnd, msg, wp, lp);
    Tool& t = g_tool[i];
    switch (msg)
    {
    case WM_SYSCOMMAND:
        if ((wp & 0xFFF0) == SC_KEYMENU) return 0;
        break;
    case WM_NCHITTEST:
    {
        POINT p{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
        ScreenToClient(hwnd, &p);
        const int code = ToolHit(hwnd, i, p);
        const int hot = code == 8 || code == 9 || code >= 30 ? code : 0;
        const int more = code == 32 || code == 8 ? i : -1; // over the colour dot: offer "remove picture"
        const HWND plus = code == 30 || (g_plusWnd == hwnd && code >= 50) ? hwnd : g_plusWnd == hwnd ? nullptr : g_plusWnd;
        if (g_barTool != i || g_barHot != hot || g_toolMore != more || g_plusWnd != plus)
        {
            g_plusWnd = plus;
            if (plus == hwnd) MarkTools(); // open tools show tinted
            g_barTool = i;
            g_barHot = hot;
            g_toolMore = more;
            PaintTool(i);
        }
        const bool panning = !g_toolPic[i].px.empty() && GetAsyncKeyState(VK_SHIFT) < 0; // Shift+drag the picture
        return code >= 0 || CornerAt(hwnd, p) >= 0 || panning ? HTCLIENT : HTCAPTION;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT)
        {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(hwnd, &p);
            int c = ToolHit(hwnd, i, p) >= 0 ? -1 : CornerAt(hwnd, p);
            SetCursor(LoadCursorW(nullptr, c < 0 ? IDC_HAND : EdgeCursor(c)));
            return TRUE;
        }
        break;
    case WM_LBUTTONDBLCLK: // fast clicks count too
    case WM_LBUTTONDOWN:
    {
        g_pressedOn = hwnd;
        POINT p{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
        int code = ToolHit(hwnd, i, p);
        if (!g_toolPic[i].px.empty() && (wp & MK_SHIFT) && code < 0 && CornerAt(hwnd, p) < 0)
        {
            g_toolPan = i;
            g_toolPanAt = p;
            SetCapture(hwnd);
            return 0;
        }
        if (i == 2 && code >= 10 && code < 14)
        {
            g_press = g_presetHover = code - 10;
            g_chipDrag = false;
            g_chipHot = g_chipFrom = -1;
            g_chipDown = g_chipMouse = DesignPoint(hwnd, i, lp);
            g_chipGrab = D2D1::Point2F(g_chipDown.x - ChipRect(g_press).left, g_chipDown.y - ChipRect(g_press).top);
            SetCapture(hwnd);
            PaintTool(i);
            return 0;
        }
        if (code >= 0 || CornerAt(hwnd, p) < 0) return 0;
        g_corner = CornerAt(hwnd, p);
        GetWindowRect(hwnd, &g_edgeFrom);
        GetCursorPos(&g_edgeAt);
        SetCapture(hwnd);
        Blur(hwnd, 0);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (g_toolPan == i && GetCapture() == hwnd)
        {
            POINT p{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
            PlaceIn(hwnd, g_toolPic[i], float(p.x - g_toolPanAt.x), float(p.y - g_toolPanAt.y), 1);
            g_toolPanAt = p;
            PaintTool(i);
            return 0;
        }
        if (g_corner >= 0 && GetCapture() == hwnd) DragCorner(hwnd, i);
        else if (i == 2)
        {
            int over = PresetAt(ToolHit(hwnd, i, { static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) }));
            if (g_press >= 0) // carrying a preset
            {
                g_chipMouse = DesignPoint(hwnd, i, lp);
                if (!g_chipDrag && std::hypot(g_chipMouse.x - g_chipDown.x, g_chipMouse.y - g_chipDown.y) >= 4)
                {
                    g_chipDrag = true;
                    g_chipLiftAt = GetTickCount64();
                    std::fill(g_chipCross, g_chipCross + 4, 0.0f);
                    AnimateChips(hwnd);
                }
                int hot = over == g_press ? -1 : over;
                if (hot != g_chipHot) { g_chipHot = hot; g_chipHotAt = GetTickCount64(); AnimateChips(hwnd); }
                if (g_chipDrag) PaintTool(i);
                return 0;
            }
            bool onCross = ToolHit(hwnd, i, { static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) }) >= 20;
            if (over != g_presetHover || onCross != g_chipOnCross)
            {
                g_presetHover = over;
                g_chipOnCross = onCross;
                AnimateChips(hwnd);
                PaintTool(i);
            }
            TRACKMOUSEEVENT track{ sizeof(track), TME_LEAVE, hwnd, 0 };
            TrackMouseEvent(&track);
        }
        return 0;
    case WM_MOUSELEAVE:
        if (i == 2 && g_presetHover >= 0 && g_press < 0) { g_presetHover = -1; AnimateChips(hwnd); PaintTool(i); }
        return 0;
    case WM_CAPTURECHANGED:
        if (g_toolPan == i)
        {
            g_toolPan = -1;
            SavePos(g_toolPicName[i], g_toolPic[i]);
        }
        if (g_press >= 0) { g_press = g_presetHover = -1; PaintTool(i); }
        if (g_corner >= 0)
        {
            g_corner = -1;
            Blur(hwnd, 3);
            KeepSize(hwnd, i);
        }
        return 0;
    case WM_LBUTTONUP:
    {
        if (g_corner >= 0 || g_toolPan >= 0) { ReleaseCapture(); return 0; }
        if (g_pressedOn != hwnd) return 0; // opened under the mouse: that click was for something else
        g_pressedOn = nullptr;
        int code = ToolHit(hwnd, i, { static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) });
        if (i == 2 && g_press >= 0) // released on itself: click; on another preset: swap
        {
            int from = g_press, to = PresetAt(code);
            bool dragged = g_chipDrag;
            g_press = -1;
            g_presetHover = to;
            ReleaseCapture();
            if (!dragged) ToolClick(i, 10 + from);
            else if (to >= 0 && to != from)
            {
                std::swap(Presets[from], Presets[to]);
                SavePresets();
                D2D1_POINT_2F at = DesignPoint(hwnd, i, lp);
                g_chipDrop = D2D1::Point2F(at.x - g_chipGrab.x, at.y - g_chipGrab.y);
                g_chipFrom = from;
                g_chipTo = to;
                g_chipFlyAt = GetTickCount64();
            }
            AnimateChips(hwnd);
            PaintTool(i);
            return 0;
        }
        if (code >= 100) // the speaker and its list
        {
            CommitTyping();
            if (code == 100)
            {
                g_soundPick = g_soundPick == i ? -1 : i;
                StopSound();
            }
            else
            {
                g_soundOf[SoundSlot(i)] = code - 101;
                SaveSounds();
                StopSound();
                PlayTool(i); // hear it
            }
            PaintTool(i);
        }
        else if (code >= 50) // tools toggle and the menu stays, as on the notes; a new note closes it
        {
            g_plusWnd = code == 50 ? nullptr : hwnd;
            PlusPick(code - 50);
            MarkTools();
            PaintTool(i); // nothing to draw if it has just closed itself
        }
        else if (code == 9) { FocusAway(hwnd); g_barTool = g_toolMore = -1; ToggleTool(i); }
        else if (code == 8) { g_toolMore = -1; DropToolPicture(i); }
        else if (code == 30) NewNote(Note{});
        else if (code == 31)
        {
            g_toolPin[i] = !g_toolPin[i];
            SetWindowPos(hwnd, g_toolPin[i] ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            std::ofstream(ToolPinFile().c_str(), std::ios::binary).write(reinterpret_cast<const char*>(g_toolPin), sizeof(g_toolPin));
            PaintTool(i);
        }
        else if (code == 32) // the dot: next colour
        {
            g_toolColor = (g_toolColor + 1) % 4;
            std::ofstream(ToolColorFile().c_str(), std::ios::binary).put(static_cast<char>(g_toolColor));
            PaintTools();
        }
        else if (code >= 0) ToolClick(i, code);
        return 0;
    }
    case WM_RBUTTONUP: // Shift + right-click a preset: keep the current time there
    {
        const int code = ToolHit(hwnd, i, { static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) });
        if (i == 2 && (wp & MK_SHIFT) && code >= 10 && code < 14)
        {
            Presets[code - 10] = g_cfg.count;
            SavePresets();
            PaintTool(i);
        }
        return 0;
    }
    case WM_MOUSEACTIVATE: // only this tool comes forward, as with notes
        Solo(hwnd, true);
        return MA_ACTIVATE;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) Solo(hwnd, false);
        break;
    case WM_DROPFILES:
    {
        HDROP drop = reinterpret_cast<HDROP>(wp);
        wchar_t file[MAX_PATH]{};
        DragQueryFileW(drop, 0, file, MAX_PATH);
        DragFinish(drop);
        SetToolPicture(i, file);
        return 0;
    }
    case WM_KEYDOWN: // Ctrl+Shift+P: take the picture off
        if (wp == 'P' && GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_SHIFT) < 0)
        {
            DropToolPicture(i);
            return 0;
        }
        break;
    case WM_MOVE: // keep the picture still on the screen
        if (g_mode == 2) PaintTool(i);
        break;
    case WM_NCLBUTTONDBLCLK: // no maximise
        if (i == 0) NextClock();
        return 0;
    case WM_CHAR:
    {
        if (g_minTool != i) return 0;
        int& value = g_edit[g_field];
        if (wp >= L'0' && wp <= L'9')
        {
            int digit = static_cast<int>(wp - L'0'), next = g_fresh ? digit : value * 10 + digit;
            value = next <= (g_field ? 59 : i == 4 ? 23 : 999) ? next : digit;
            g_changed = true;
            g_fresh = false;
        }
        else if (wp == VK_BACK) { value /= 10; g_changed = true; g_fresh = false; }
        else if ((i == 2 || i == 4) && (wp == VK_TAB || wp == L':')) { g_field ^= 1; g_fresh = true; }
        else if (wp == VK_RETURN) { CommitTyping(); return 0; }
        else if (wp == VK_ESCAPE) g_minTool = -1;
        PaintTool(i);
        return 0;
    }
    case WM_KILLFOCUS:
        if (g_minTool == i) CommitTyping();
        return 0;
    case WM_NCRBUTTONUP: TogglePanel(nullptr); return 0;
    case WM_MOUSEWHEEL: // while stopped: over the minutes or the seconds, one per notch
        if (g_soundPick == i) return 0;
        if (!g_toolPic[i].px.empty()) // Alt: this picture's brightness, Shift: its size
        {
            const int delta = GET_WHEEL_DELTA_WPARAM(wp);
            const bool alt = GetAsyncKeyState(VK_MENU) < 0;
            if (alt || (GET_KEYSTATE_WPARAM(wp) & MK_SHIFT))
            {
                if (alt) AltWheel(hwnd, g_toolPic[i], delta, (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL) != 0, [i] { PaintTool(i); });
                else PlaceIn(hwnd, g_toolPic[i], 0, 0, delta > 0 ? 1.1f : 1 / 1.1f);
                SavePos(g_toolPicName[i], g_toolPic[i]);
                PaintTool(i);
                return 0;
            }
        }
        if (g_minTool == i && !(GET_KEYSTATE_WPARAM(wp) & MK_CONTROL))
        {
            NudgeField(i, GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : -1);
            return 0;
        }
        CommitTyping();
        if (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL) StepSize(hwnd, i, GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : -1);
        else if (i == 1 && !t.running)
        {
            g_pomo[g_phase] = std::clamp(g_pomo[g_phase] + (GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : -1), 1, 180);
            ResetTool(t);
            std::ofstream(PomoFile().c_str(), std::ios::binary).write(reinterpret_cast<const char*>(g_pomo), sizeof(g_pomo));
            PaintTool(i);
        }
        else if (i == 4)
        {
            POINT at{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
            ScreenToClient(hwnd, &at);
            int step = ToolHit(hwnd, i, at) == 4 ? 1 : 60;
            const int next = (g_alarm.hour * 60 + g_alarm.minute + (GET_WHEEL_DELTA_WPARAM(wp) > 0 ? step : 1440 - step)) % 1440;
            g_alarm.hour = next / 60;
            g_alarm.minute = next % 60;
            SetAlarm();
            PaintTool(i);
        }
        else if (i == 2 && !t.running)
        {
            POINT at{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
            ScreenToClient(hwnd, &at);
            int step = ToolHit(hwnd, i, at) == 4 ? 1 : 60;
            g_cfg.count = std::clamp(g_cfg.count + (GET_WHEEL_DELTA_WPARAM(wp) > 0 ? step : -step), 1, 999 * 60 + 59);
            ResetTool(t);
            SaveTools();
            PaintTool(i);
        }
        return 0;
    case WM_ENTERSIZEMOVE: // same springy snap and push as the notes
    {
        StartPush(hwnd);
        RECT r;
        GetWindowRect(hwnd, &r);
        GetCursorPos(&g_grab);
        g_grab.x -= r.left;
        g_grab.y -= r.top;
        g_raw = g_goal = { r.left, r.top };
        g_off[0] = g_off[1] = g_vel[0] = g_vel[1] = 0;
        g_tick = GetTickCount64();
        SetTimer(hwnd, MoveTimer, 10, nullptr);
        Blur(hwnd, 0);
        return 0;
    }
    case WM_MOVING: // hold Alt to place freely
    {
        RECT& r = *reinterpret_cast<RECT*>(lp);
        POINT c;
        GetCursorPos(&c);
        OffsetRect(&r, c.x - g_grab.x - r.left, c.y - g_grab.y - r.top);
        g_raw = { r.left, r.top };
        RECT snapped = r;
        if (g_snap && GetKeyState(VK_MENU) >= 0)
            SnapRect(hwnd, snapped, c, MulDiv(32, GetDpiForWindow(hwnd), 96));
        g_goal = { snapped.left, snapped.top };
        MovePush(snapped, g_swap && GetKeyState(VK_MENU) >= 0);
        SpringStep(hwnd);
        OffsetRect(&r, std::lround(g_off[0]), std::lround(g_off[1]));
        return TRUE;
    }
    case WM_EXITSIZEMOVE:
    {
        KillTimer(hwnd, MoveTimer);
        RECT now;
        GetWindowRect(hwnd, &now);
        RECT me{ g_goal.x, g_goal.y, g_goal.x + now.right - now.left, g_goal.y + now.bottom - now.top };
        RECT end = DropPush(me, g_swap && GetKeyState(VK_MENU) >= 0);
        if (end.left != me.left || end.top != me.top) // glide into the swapped place
        {
            g_items.push_back({ hwnd, end, { end.left, end.top }, float(now.left), float(now.top) });
            RunGlide();
        }
        else Place(hwnd, end.left, end.top);
        g_cfg.x[i] = end.left;
        g_cfg.y[i] = end.top;
        RememberTools();
        for (auto& item : g_items) // notes that were pushed aside
            if (std::any_of(g_notes.begin(), g_notes.end(), [&](auto& p) { return p->hwnd == item.hwnd; }))
            {
                auto note = reinterpret_cast<Note*>(GetWindowLongPtrW(item.hwnd, GWLP_USERDATA));
                note->x = item.goal.x;
                note->y = item.goal.y;
            }
        Save();
        Blur(hwnd, 3);
        PaintTool(i);
        return 0;
    }
    case WM_TIMER:
        if (wp == MoveTimer) { SpringStep(hwnd); return 0; }
        if (g_barTool == i)
        {
            POINT p;
            GetCursorPos(&p);
            if (WindowFromPoint(p) != hwnd) { g_barTool = g_toolMore = -1; if (g_plusWnd == hwnd) g_plusWnd = nullptr; PaintTool(i); }
        }
        if (wp == ChipTimer)
        {
            if (!StepChips()) { KillTimer(hwnd, ChipTimer); g_chipFrom = -1; }
            PaintTool(i);
            return 0;
        }
        if ((i == 1 || i == 2) && t.running && !t.over && static_cast<long long>(Elapsed(t)) >= TotalMs(i))
        {
            t.over = true;
            t.rings = 3;
        }
        if (t.rings > 0 && GetTickCount64() - t.rung >= SoundGap(i))
        {
            PlayTool(i);
            t.rung = GetTickCount64();
            t.rings--;
        }
        if (i == 4) // the time left counts down by the minute
        {
            const std::time_t target = g_snooze ? g_snooze : g_alarmNext;
            const long long left = target ? (target - std::time(nullptr) + 59) / 60 : -1;
            if (left != t.shown) { t.shown = left; PaintTool(i); }
        }
        if (i == 0 || t.running)
        {
            // don't redraw while a window is being dragged, or when nothing visible changed
            GUITHREADINFO gui{ sizeof(gui) };
            if (GetGUIThreadInfo(GetCurrentThreadId(), &gui) && (gui.flags & GUI_INMOVESIZE)) return 0;
            long long key;
            if (i == 0)
            {
                SYSTEMTIME now;
                GetLocalTime(&now);
                key = now.wDay * 1440 + now.wHour * 60 + now.wMinute;
            }
            else
            {
                long long ms = static_cast<long long>(Elapsed(t)), left = TotalMs(i) - ms;
                key = i == 3 ? ms / 1000 : left > 0 ? (left + 999) / 1000 : left / 1000 - 1;
            }
            if (key != t.shown) { t.shown = key; PaintTool(i); }
        }
        return 0;
    case WM_CLOSE: ToggleTool(i); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void OpenTool(int i)
{
    static bool registered = false;
    if (!registered)
    {
        WNDCLASSW wc{};
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = ToolProc;
        wc.hInstance = g_instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"RiceTool";
        registered = RegisterClassW(&wc) != 0;
    }
    UINT dpi = GetDpiForSystem();
    int w = MulDiv(g_size[i][0] ? g_size[i][0] : ToolW, dpi, 96);
    int h = MulDiv(g_size[i][1] ? g_size[i][1] : ToolH[i], dpi, 96);
    int d = MulDiv(24, dpi, 96);
    // bring it back if the screen it was on is gone
    RECT area = WorkArea(RECT{ g_cfg.x[i], g_cfg.y[i], g_cfg.x[i] + w, g_cfg.y[i] + h });
    g_cfg.x[i] = std::clamp<int>(g_cfg.x[i], area.left, std::max<int>(area.left, area.right - w));
    g_cfg.y[i] = std::clamp<int>(g_cfg.y[i], area.top, std::max<int>(area.top, area.bottom - h));
    HWND hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW, L"RiceTool", ToolNames[i], WS_POPUP,
        g_cfg.x[i], g_cfg.y[i], w, h, FindWindowW(L"Progman", nullptr), nullptr, g_instance, nullptr); // owned by the desktop: stays on Win+D
    if (!hwnd) return;
    g_tool[i].hwnd = hwnd;
    DragAcceptFiles(hwnd, TRUE); // drop a picture on the tool
    ImmAssociateContext(hwnd, nullptr); // no input method here: digits stay digits
    PaintTool(i);
    SetWindowRgn(hwnd, CreateRoundRectRgn(0, 0, w + 1, h + 1, d, d), TRUE);
    Blur(hwnd, 3);
    if (!g_startAway[i])
    {
        Solo(hwnd, true); // before showing: opening one tool must not lift every note
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    }
    std::ifstream(ToolPinFile().c_str(), std::ios::binary).read(reinterpret_cast<char*>(g_toolPin), sizeof(g_toolPin));
    if (g_toolPin[i]) SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetTimer(hwnd, 1, i == 3 ? 50 : 200, nullptr);
}

static void ToggleTool(int i)
{
    Tool& t = g_tool[i];
    g_cfg.on[i] = !t.hwnd;
    if (g_minTool == i) g_minTool = -1;
    if (i == 4 && t.hwnd) StopRing(); // closing it silences it
    if (t.hwnd && t.over) StopSound();
    if (g_soundPick == i) g_soundPick = -1;
    if (t.hwnd)
    {
        HWND hwnd = t.hwnd;
        t.hwnd = nullptr;
        DestroyWindow(hwnd);
        if (t.over) ResetTool(t); // a finished one starts over; anything else keeps its time
    }
    else OpenTool(i);
    SaveTools();
}

// from a + menu: a tool that would open under the mouse goes beside that window instead
static void ToggleBeside(int i)
{
    POINT mouse;
    GetCursorPos(&mouse);
    const HWND from = WindowFromPoint(mouse);
    const bool was = g_tool[i].hwnd != nullptr;
    ToggleTool(i);
    const HWND hwnd = g_tool[i].hwnd;
    if (was || !hwnd || !from) return;
    RECT r, o;
    GetWindowRect(hwnd, &r);
    GetWindowRect(from, &o);
    if (!PtInRect(&r, mouse)) return;
    const RECT area = WorkArea(o);
    const int w = r.right - r.left, h = r.bottom - r.top;
    int x = o.left - w - 8;
    if (x < area.left) x = o.right + 8;
    x = std::clamp<int>(x, area.left, std::max<int>(area.left, area.right - w));
    const int y = std::clamp<int>(o.top, area.top, std::max<int>(area.top, area.bottom - h));
    Place(hwnd, x, y);
    g_cfg.x[i] = x;
    g_cfg.y[i] = y;
    SaveTools();
    PaintTool(i);
}

// which + menu icons should move: bit 1 stopwatch, 2 countdown, 4 pomodoro, 5 alarm armed
static int ToolBusy()
{
    auto on = [](int i) { return g_tool[i].running && !g_tool[i].over; };
    return (on(3) ? 1 << 1 : 0) | (on(2) ? 1 << 2 : 0) | (on(1) ? 1 << 4 : 0) | (g_alarm.on ? 1 << 5 : 0);
}

// a countdown or pomodoro that runs out while put away comes back to say so
static void ToolDue()
{
    for (int i = 1; i <= 2; i++)
    {
        Tool& t = g_tool[i];
        if (t.hwnd || !t.running || t.over || static_cast<long long>(Elapsed(t)) < TotalMs(i)) continue;
        g_cfg.on[i] = 1;
        OpenTool(i);
        SaveTools();
    }
}

static void StartTools()
{
    std::ifstream f(ToolFile().c_str(), std::ios::binary);
    OldCfg c;
    if (f.read(reinterpret_cast<char*>(&c), sizeof(c)))
    {
        for (int i = 0; i < 4; i++) { g_cfg.on[i] = c.on[i]; g_cfg.x[i] = c.x[i]; g_cfg.y[i] = c.y[i]; }
        g_cfg.count = c.count;
    }
    AlarmWin w;
    if (std::ifstream(AlarmWinFile().c_str(), std::ios::binary).read(reinterpret_cast<char*>(&w), sizeof(w)))
    {
        g_cfg.on[4] = w.on;
        g_cfg.x[4] = w.x;
        g_cfg.y[4] = w.y;
    }
    else
    {
        // the first alarm kept { armed, minutes after midnight, on, x, y } in alarm.dat
        int old[5];
        if (std::ifstream(AlarmFile().c_str(), std::ios::binary).read(reinterpret_cast<char*>(old), sizeof(old)))
        {
            const int at = std::clamp(old[1], 0, 1439);
            g_alarm = { at / 60, at % 60, old[0] ? 127 : 0, old[0] ? 1 : 0 }; // it rang daily
            g_cfg.on[4] = old[2];
            g_cfg.x[4] = old[3];
            g_cfg.y[4] = old[4];
            SaveAlarm();
            SaveTools();
        }
    }
    LoadAlarm();
    LoadSounds();
    g_cfg.count = std::clamp(g_cfg.count, 1, 999 * 60 + 59);
    std::ifstream style(ClockFile().c_str(), std::ios::binary);
    int s = 0;
    if (style.read(reinterpret_cast<char*>(&s), sizeof(s))) g_clockStyle = std::clamp(s, 0, 14);
    g_h12 = std::ifstream(HourFile().c_str(), std::ios::binary).get() == 1;
    ToolH[0] = ClockH[g_clockStyle];
    std::ifstream pre(PresetFile().c_str(), std::ios::binary);
    int saved[4];
    if (pre.read(reinterpret_cast<char*>(saved), sizeof(saved)))
        for (int k = 0; k < 4; k++) Presets[k] = std::clamp(saved[k], 0, 999 * 60 + 59);
    else // the older file kept minutes
    {
        std::wstring old = PresetFile();
        old.replace(old.rfind(L"presets2"), 8, L"presets");
        std::ifstream before(old.c_str(), std::ios::binary);
        if (before.read(reinterpret_cast<char*>(saved), sizeof(saved)))
            for (int k = 0; k < 4; k++) Presets[k] = std::clamp(saved[k], 0, 999) * 60;
    }
    std::ifstream pomo(PomoFile().c_str(), std::ios::binary);
    int minutes[3];
    if (pomo.read(reinterpret_cast<char*>(minutes), sizeof(minutes)))
        for (int k = 0; k < 3; k++) g_pomo[k] = std::clamp(minutes[k], 1, 180);
    std::ifstream sizes(SizeFile().c_str(), std::ios::binary);
    int z[ToolN][2]{};
    sizes.read(reinterpret_cast<char*>(z), sizeof(z));
    if (sizes.gcount() >= 4 * sizeof(z[0])) // older files hold four tools
        for (int k = 0; k < ToolN; k++)
            for (int j = 0; j < 2; j++) g_size[k][j] = z[k][j] ? std::clamp(z[k][j], 80, 4000) : 0;
    const int colour = std::ifstream(ToolColorFile().c_str(), std::ios::binary).get();
    if (colour >= 0 && colour < 4) g_toolColor = colour;
    for (int i = 0; i < ToolN; i++)
        if (g_cfg.on[i]) OpenTool(i);
}
