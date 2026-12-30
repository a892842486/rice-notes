// ---------- first run ----------

// a welcome note with the four time tools beside it
static void Welcome()
{
    UINT dpi = GetDpiForSystem();
    auto px = [&](int v) { return MulDiv(v, dpi, 96); };
    RECT area{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    auto n = std::make_unique<Note>();
    n->size = 4; // the biggest
    n->x = std::max<int>(area.left + px(6), area.right - px(440 + ToolW * 2 + 12 + 24));
    n->y = area.top + px(24);
    n->text = L"嗨，歡迎你～\n" + Bullet + L"拖著空白處就能移動\n" + Bullet + L"點一下開始寫字\n"
        + Bullet + L"滑到右上角：新增、換色、收起\n" + Bullet + L"按右鍵打開設定\n" + Bullet + L"把圖片拖進來貼上\n"
        + Bullet + L"Ctrl+Alt+F 找任何東西\n" + Bullet + L"Ctrl+Alt+H 全部收起\n" + Bullet + L"時間工具的四個角可以拉大小";
    n->style.assign(n->text.size(), 0);
    n->caret = n->anchor = n->text.size();

    // clock and stopwatch in one column, countdown and pomodoro in the next
    const int column[4] = { 0, 1, 1, 0 }, row[4] = { 0, 1, 0, 1 };
    for (int i = 0; i < 4; i++)
    {
        g_cfg.on[i] = 1;
        g_cfg.x[i] = n->x + px(440 + 6 + column[i] * (ToolW + 6));
        g_cfg.y[i] = n->y + px(row[i] * (188 + 6));
    }
    SaveTools();
    g_notes.push_back(std::move(n));
}

// ---------- tray icon ----------

static HANDLE g_mutex = nullptr;

// an Explorer restart takes the desktop-owned windows with it: start over from the saved data
static void RecoverIfLost(HWND tray)
{
    bool lost = false;
    for (auto& n : g_notes) lost = lost || !IsWindow(n->hwnd);
    for (auto& t : g_tool) lost = lost || (t.hwnd && !IsWindow(t.hwnd));
    if (!lost) return;
    Save();
    NOTIFYICONDATAW d{ sizeof(d) };
    d.hWnd = tray;
    d.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &d);
    DropKeys(); // so the new copy can take them
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    CloseHandle(g_mutex); // let the new copy start
    STARTUPINFOW si{ sizeof(si) };
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(exe, nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi))
    {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    PostQuitMessage(0);
}

// hide every note and tool at once, and bring back exactly those
static std::vector<HWND> g_tucked;
static void ShowTucked()
{
    for (HWND h : g_tucked)
    {
        if (!IsWindow(h)) continue;
        ShowWindow(h, SW_SHOWNA);
        if (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOPMOST) continue;
        // they belong to the desktop: lift them above other programs without taking focus
        SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        SetWindowPos(h, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    g_tucked.clear();
    for (auto& n : g_notes)
        if (IsWindowVisible(n->hwnd)) Paint(*n);
    PaintTools();
}

// hide every note and tool on screen, remembering which
static void TuckAll()
{
    FinishGlide();
    std::vector<HWND> all = ToolWindows();
    for (auto& n : g_notes) all.push_back(n->hwnd);
    for (HWND h : all)
    {
        if (!IsWindowVisible(h)) continue;
        ShowWindow(h, SW_HIDE);
        if (std::find(g_tucked.begin(), g_tucked.end(), h) == g_tucked.end()) g_tucked.push_back(h);
    }
}

// what is put away survives a restart: four tools, then the notes (same values as Note::away)
static std::string g_awayKept;
static std::wstring AwayFile() { return DataFile() + L".hidden"; }
static char AwayOf(HWND h)
{
    if (!h || IsWindowVisible(h)) return 0;
    return std::find(g_tucked.begin(), g_tucked.end(), h) != g_tucked.end() ? 2 : 1;
}
static void KeepAway()
{
    std::string now;
    for (auto& t : g_tool)
    {
        if (t.hwnd && !IsWindow(t.hwnd)) return; // Explorer took the windows: keep what was saved
        now += AwayOf(t.hwnd);
    }
    for (auto& n : g_notes)
    {
        if (!IsWindow(n->hwnd)) return;
        now += AwayOf(n->hwnd);
    }
    if (now == g_awayKept) return;
    std::ofstream f(AwayFile().c_str(), std::ios::binary);
    f.write(now.data(), now.size());
    if (f) g_awayKept = now;
}

// anything on screen: hide it all; nothing on screen: bring it back
static void ToggleTuck()
{
    FinishGlide();
    std::vector<HWND> all = ToolWindows();
    for (auto& n : g_notes) all.push_back(n->hwnd);
    bool hid = false;
    for (HWND h : all)
    {
        if (!IsWindowVisible(h)) continue;
        ShowWindow(h, SW_HIDE);
        if (std::find(g_tucked.begin(), g_tucked.end(), h) == g_tucked.end()) g_tucked.push_back(h);
        hid = true;
    }
    if (hid) return;
    if (g_tucked.empty()) g_tucked = all; // each was closed one by one: show them all
    ShowTucked();
}

// bring the next visible note to the front
static void NextNote()
{
    const size_t count = g_notes.size();
    size_t at = count - 1;
    for (size_t i = 0; i < count; i++)
        if (g_notes[i]->hwnd == GetForegroundWindow()) at = i;
    for (size_t step = 1; step <= count; step++)
    {
        HWND next = g_notes[(at + step) % count]->hwnd;
        if (!IsWindowVisible(next)) continue;
        Solo(next, true); // only this one comes forward
        SetWindowPos(next, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        SetForegroundWindow(next);
        return;
    }
}

// ---------- the tray menu, drawn in the theme like everything else ----------

static HWND g_menu = nullptr, g_menuFor = nullptr;
static int g_menuHot = -1;
constexpr int MenuW = 172, MenuRow = 34, MenuH = 6 + MenuRow * 3 + 9 + MenuRow + 6, MenuRows = 4;
static const int MenuPick[MenuRows] = { 1, 8, 4, 3 }; // new, show or put away, settings, quit
static int MenuTop(int i) { return 6 + i * MenuRow + (i == 3 ? 9 : 0); } // a line sets "quit" apart

static void PaintMenu(const POINT* at)
{
    const float k = GetDpiForSystem() / 96.0f;
    const int w = static_cast<int>(MenuW * k), h = static_cast<int>(MenuH * k);
    ShotBitmap out;
    if (!out.Make(w, h)) return;
    const bool own = g_look.font >= 0 && g_look.font < static_cast<int>(g_families.size());
    IDWriteTextFormat* f = nullptr;
    if (FAILED(g_dwrite->CreateTextFormat(own ? g_families[g_look.font].c_str() : L"Microsoft JhengHei UI",
        own ? g_fonts : nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, 15, L"zh-TW", &f))) { out.Free(); return; }
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const uint32_t accent = T().accent[1];
    const wchar_t* names[MenuRows] = { L"新增便利貼", g_tucked.empty() ? L"全部收起" : L"全部顯示", L"設定", L"結束" };
    RECT rc{ 0, 0, w, h };
    g_rt->BindDC(out.dc, &rc);
    g_rt->BeginDraw();
    g_rt->SetTransform(D2D1::Matrix3x2F::Scale(k, k));
    g_rt->Clear(D2D1::ColorF(0, 0.0f));
    const D2D1_ROUNDED_RECT box = D2D1::RoundedRect(D2D1::RectF(0.5f, 0.5f, MenuW - 0.5f, MenuH - 0.5f), 12, 12);
    g_brush->SetColor(D2D1::ColorF(T().bg, 0.97f));
    g_rt->FillRoundedRectangle(box, g_brush);
    g_brush->SetColor(D2D1::ColorF(accent, 0.45f));
    g_rt->DrawRoundedRectangle(box, g_brush, 1);
    g_brush->SetColor(D2D1::ColorF(Ink(), 0.1f));
    const float line = MenuTop(3) - 4.5f;
    g_rt->FillRectangle(D2D1::RectF(16, line, MenuW - 16, line + 1), g_brush);
    for (int i = 0; i < MenuRows; i++)
    {
        const float y = static_cast<float>(MenuTop(i));
        if (i == g_menuHot)
        {
            g_brush->SetColor(D2D1::ColorF(accent, 0.18f));
            g_rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(6, y, MenuW - 6, y + MenuRow), 8, 8), g_brush);
        }
        g_brush->SetColor(D2D1::ColorF(Ink(), i == g_menuHot ? 1.0f : 0.8f));
        g_rt->DrawText(names[i], static_cast<UINT32>(wcslen(names[i])), f,
            D2D1::RectF(20, y, MenuW - 12, y + MenuRow), g_brush);
    }
    g_rt->SetTransform(D2D1::Matrix3x2F::Identity());
    g_rt->EndDraw();
    f->Release();
    SIZE size{ w, h };
    POINT zero{};
    BLENDFUNCTION blend{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(g_menu, nullptr, const_cast<POINT*>(at), &size, out.dc, &zero, 0, &blend, ULW_ALPHA);
    out.Free();
}

static LRESULT CALLBACK MenuProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    const float y = static_cast<short>(HIWORD(lp)) / (GetDpiForSystem() / 96.0f);
    int row = -1;
    for (int i = 0; i < MenuRows; i++)
        if (y >= MenuTop(i) && y < MenuTop(i) + MenuRow) row = i;
    switch (msg)
    {
    case WM_MOUSEMOVE:
    {
        TRACKMOUSEEVENT leave{ sizeof(leave), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&leave);
        if (row != g_menuHot) { g_menuHot = row; PaintMenu(nullptr); }
        return 0;
    }
    case WM_MOUSELEAVE:
        g_menuHot = -1;
        PaintMenu(nullptr);
        return 0;
    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
        if (row >= 0)
        {
            PostMessageW(g_menuFor, WM_APP + 4, MenuPick[row], 0);
            DestroyWindow(hwnd);
        }
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) DestroyWindow(hwnd);
        return 0;
    case WM_ACTIVATE: // click elsewhere to close
        if (LOWORD(wp) == WA_INACTIVE) PostMessageW(hwnd, WM_CLOSE, 0, 0);
        return 0;
    case WM_NCDESTROY:
        g_menu = nullptr;
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void OpenMenu(HWND owner)
{
    if (g_menu) DestroyWindow(g_menu);
    static bool registered = false;
    if (!registered)
    {
        WNDCLASSW wc{};
        wc.lpfnWndProc = MenuProc;
        wc.hInstance = g_instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"RiceMenu";
        registered = RegisterClassW(&wc) != 0;
    }
    const float k = GetDpiForSystem() / 96.0f;
    const int w = static_cast<int>(MenuW * k), h = static_cast<int>(MenuH * k);
    POINT mouse;
    GetCursorPos(&mouse);
    MONITORINFO info{ sizeof(info) };
    GetMonitorInfoW(MonitorFromPoint(mouse, MONITOR_DEFAULTTONEAREST), &info);
    const RECT& area = info.rcWork;
    // above the mouse, kept inside the screen and off the taskbar
    POINT at{ std::max(area.left, std::min<LONG>(mouse.x, area.right - w)),
        std::max(area.top, std::min<LONG>(mouse.y - h, area.bottom - h)) };
    g_menuFor = owner;
    g_menuHot = -1;
    g_menu = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"RiceMenu", L"", WS_POPUP,
        at.x, at.y, w, h, nullptr, nullptr, g_instance, nullptr);
    if (!g_menu) return;
    PaintMenu(&at);
    ShowWindow(g_menu, SW_SHOW);
    SetForegroundWindow(g_menu);
}

static LRESULT CALLBACK TrayProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    static const UINT taskbar = RegisterWindowMessageW(L"TaskbarCreated");
    NOTIFYICONDATAW d{ sizeof(d) };
    d.hWnd = hwnd;
    d.uID = 1;
    d.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    d.uCallbackMessage = WM_APP;
    d.hIcon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
    wcscpy_s(d.szTip, L"RiceNotes C++");
    if (msg == WM_CREATE || msg == taskbar) Shell_NotifyIconW(NIM_ADD, &d);
    if (msg == taskbar) SetTimer(hwnd, 2, 3000, nullptr); // give the new desktop a moment
    if (msg == WM_TIMER && wp == 2) { KillTimer(hwnd, 2); RecoverIfLost(hwnd); return 0; }
    if (msg == WM_CREATE) PostMessageW(hwnd, WM_APP + 2, 0, 0); // register once the window can be found
    if (msg == WM_CREATE) LoadBarLook();
    if (msg == WM_APP + 2) RegisterKeys();
    if (msg == WM_HOTKEY)
    {
        if (wp == 11) NewNote(Note{});
        if (wp == 12) ToggleTuck();
        if (wp == 13) NextNote();
        if (wp == 14) TogglePalette();
        if (wp == 15) FillAll();
        if (wp == 16) StartShot(false);
        if (wp == 17) StartShot(true);
        if (wp == 18) OpenClips();
    }
    int pick = 0;
    if (msg == WM_APP && lp == WM_LBUTTONDBLCLK) pick = 2;
    if (msg == WM_APP && lp == WM_RBUTTONUP) OpenMenu(hwnd);
    if (msg == WM_APP + 4) pick = static_cast<int>(wp); // chosen in the menu
    if (msg == WM_APP + 1) pick = 41; // uninstall asked from Windows or the settings panel
    if (msg == WM_APP + 3) pick = 40; // install asked from the settings panel
    if (pick == 1) NewNote(Note{});
    if (pick == 4) OpenPanel(nullptr);
    if (pick == 8) ToggleTuck();
    if (pick == 2) ShowTucked();
    if (pick == 2)
        for (auto& n : g_notes)
        {
            ShowWindow(n->hwnd, SW_SHOW);
            Paint(*n);
            SetForegroundWindow(n->hwnd);
        }
    if (pick == 40) InstallApp(hwnd);
    if (pick == 3 || (pick == 41 && UninstallApp(hwnd))) { KeepAway(); Save(); RestoreTaskbar(); Shell_NotifyIconW(NIM_DELETE, &d); PostQuitMessage(0); }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// Win+D raises the desktop over windows that are not (or no longer quite) owned by it,
// such as the one just used: watch for that and lift them back
static bool UnderDesktop(HWND h)
{
    for (HWND up = GetWindow(h, GW_HWNDPREV); up; up = GetWindow(up, GW_HWNDPREV))
    {
        if (!IsWindowVisible(up)) continue;
        wchar_t name[16]{};
        GetClassNameW(up, name, 16);
        if ((!wcscmp(name, L"WorkerW") || !wcscmp(name, L"Progman"))
            && FindWindowExW(up, nullptr, L"SHELLDLL_DefView", nullptr)) return true;
    }
    return false;
}
static std::vector<HWND> g_lifted; // held on top for as long as the desktop is showing (Win+D)

// true when no other program's window is above the desktop icons, as after Win+D
static bool DesktopShowing(const std::vector<HWND>& ours)
{
    HWND front = GetForegroundWindow();
    if (!front) return false;
    wchar_t name[16]{};
    GetClassNameW(front, name, 16);
    if (wcscmp(name, L"Progman") && wcscmp(name, L"WorkerW") && std::find(ours.begin(), ours.end(), front) == ours.end())
        return false;
    for (HWND up = GetTopWindow(nullptr); up; up = GetWindow(up, GW_HWNDNEXT)) // front to back
    {
        if (!IsWindowVisible(up)) continue;
        GetClassNameW(up, name, 16);
        if ((!wcscmp(name, L"WorkerW") || !wcscmp(name, L"Progman"))
            && FindWindowExW(up, nullptr, L"SHELLDLL_DefView", nullptr)) return true;
        DWORD process = 0, cloaked = 0;
        GetWindowThreadProcessId(up, &process);
        const auto style = GetWindowLongPtrW(up, GWL_EXSTYLE);
        RECT r{};
        GetWindowRect(up, &r);
        if (process == GetCurrentProcessId() || IsIconic(up) || (style & (WS_EX_TOPMOST | WS_EX_TOOLWINDOW))
            || IsRectEmpty(&r) || !GetWindowTextLengthW(up)) continue;
        DwmGetWindowAttribute(up, 14 /* DWMWA_CLOAKED */, &cloaked, sizeof(cloaked));
        if (!cloaked) return false;
    }
    return false;
}
static bool Pinned(HWND h)
{
    for (auto& n : g_notes) if (n->hwnd == h) return !!n->pin;
    for (int i = 0; i < ToolN; i++) if (g_tool[i].hwnd == h) return !!g_toolPin[i];
    for (int i = 0; i < 3; i++) if (g_widget[i] == h) return !!g_wpin[i];
    return false;
}
// another window took over: put the lifted ones back, just behind it
static void DropLifted(const std::vector<HWND>& ours)
{
    HWND front = GetForegroundWindow();
    if (g_lifted.empty() || !front || std::find(ours.begin(), ours.end(), front) != ours.end()) return;
    wchar_t name[32]{};
    GetClassNameW(front, name, 32);
    for (const wchar_t* shell : { L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd" })
        if (!wcscmp(name, shell)) return;
    const bool top = (GetWindowLongPtrW(front, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
    for (HWND h : g_lifted)
        if (IsWindow(h) && !Pinned(h))
            SetWindowPos(h, top ? HWND_NOTOPMOST : front, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    g_lifted.clear();
}

static void CALLBACK StayOnDesktop(HWND, UINT, UINT_PTR, DWORD);

// Windows 10 can keep the text of a window that has since been hidden inside another's frost:
// when one goes away, switch the others' blur off and, a moment later, on again
static void RefreshFrost(const std::vector<HWND>& all)
{
    static std::vector<HWND> shown, off;
    static ULONGLONG since = 0;
    GUITHREADINFO gui{ sizeof(gui) };
    if (GetGUIThreadInfo(GetCurrentThreadId(), &gui) && (gui.flags & GUI_INMOVESIZE)) return;
    if (!off.empty() && GetTickCount64() - since >= 100) // the screen has been redrawn without it
    {
        for (HWND h : off)
            if (IsWindow(h)) Blur(h, 3);
        off.clear();
    }
    std::vector<HWND> now;
    for (HWND h : all)
        if (IsWindowVisible(h)) now.push_back(h);
    const bool gone = std::any_of(shown.begin(), shown.end(),
        [&](HWND h) { return std::find(now.begin(), now.end(), h) == now.end(); });
    shown = now;
    if (!gone) return;
    for (HWND h : now) Blur(h, 0);
    off = now;
    since = GetTickCount64();
}
// bring the notes back the moment the desktop takes over, not at the next 150ms tick (less flicker)
static void CALLBACK FrontChanged(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD)
{
    StayOnDesktop(nullptr, 0, 0, 0);
}

static void CALLBACK StayOnDesktop(HWND, UINT, UINT_PTR, DWORD)
{
    static const HWINEVENTHOOK hook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
        nullptr, FrontChanged, 0, 0, WINEVENT_OUTOFCONTEXT);
    AlarmTick(); // rings even while its window is put away
    ToolDue();
    KeepTaskbar();
    KeepAway();
    std::vector<HWND> all = ToolWindows();
    for (auto& n : g_notes) all.push_back(n->hwnd);
    DropLifted(all);
    RefreshFrost(all);
    // lift them all as soon as the desktop shows, so a later click on it has nothing to cover
    const bool showing = DesktopShowing(all);
    for (HWND h : all)
    {
        if (!IsWindowVisible(h)) continue; // put away on purpose
        if (IsIconic(h)) ShowWindow(h, SW_SHOWNOACTIVATE);
        else if (!showing && !UnderDesktop(h)) continue;
        if (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOPMOST) continue; // pinned: stays pinned
        const UINT keep = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER;
        SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, keep);
        g_lifted.push_back(h);
    }
}

