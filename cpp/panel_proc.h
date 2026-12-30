static LRESULT CALLBACK PanelProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    POINT at{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
    if (CaretWake(msg)) g_caretDim = false;
    if (msg == WM_APP + 10) { PaintPanel(); return 0; } // the caret fades
    if (g_record >= 0 && (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN))
    {
        const UINT vk = static_cast<UINT>(wp);
        if (vk == VK_CONTROL || vk == VK_MENU || vk == VK_SHIFT || vk == VK_LWIN || vk == VK_RWIN) return 0;
        if (vk != VK_ESCAPE)
        {
            UINT mod = 0;
            if (GetKeyState(VK_CONTROL) < 0) mod |= MOD_CONTROL;
            if (GetKeyState(VK_MENU) < 0) mod |= MOD_ALT;
            if (!mod) return 0; // a global shortcut needs Ctrl or Alt
            if (GetKeyState(VK_SHIFT) < 0) mod |= MOD_SHIFT;
            for (auto& k : g_keys)
                if (k.mod == mod && k.vk == vk) k.vk = 0; // one combination, one job
            g_keys[g_record] = { mod, vk };
            SaveSys();
        }
        EndRecord();
        PaintPanel();
        return 0;
    }
    if (g_naming && NameKey(hwnd, msg, wp, lp)) return 0;
    switch (msg)
    {
    case WM_SYSCHAR:
        return 0; // no beep after recording an Alt combination
    case WM_ENTERSIZEMOVE: // Windows 10 drags a blurred window badly: blur off while it moves
        Blur(hwnd, 0);
        return 0;
    case WM_EXITSIZEMOVE:
        Blur(hwnd, 3);
        return 0;
    case WM_NCHITTEST: // anywhere without a control drags the panel
        ScreenToClient(hwnd, &at);
        return PanelHit(hwnd, at) >= 0 ? HTCLIENT : HTCAPTION;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT)
        {
            POINT c;
            GetCursorPos(&c);
            ScreenToClient(hwnd, &c);
            int code = PanelHit(hwnd, c);
            SetCursor(LoadCursorW(nullptr, code >= 100 && code < 1000 ? IDC_IBEAM : IDC_HAND));
            return TRUE;
        }
        break;
    case WM_LBUTTONDBLCLK:
    case WM_LBUTTONDOWN:
    {
        D2D1_RECT_F r{};
        const int code = PanelHit(hwnd, at, &r);
        if ((code >= 95 && code < 100) || code == 89 || code == 28 || code == 29 || code == 16 || code == 17)
        {
            g_slide = code == 89 ? 5 : code == 16 ? 8 : code == 17 ? 9 : code == 28 || code == 29 ? code - 22 : code - 95;
            SetCapture(hwnd);
            Slide(hwnd, at.x);
        }
        else if (code >= 100 && code < 1000)
        {
            Note& n = *g_notes[code - 100];
            if (!n.pic.px.empty() && (wp & MK_SHIFT)) // Shift+drag the card's picture
            {
                POINT screen = at;
                ClientToScreen(hwnd, &screen);
                if (DragDetect(hwnd, screen))
                {
                    g_pan = code - 100;
                    g_mouseAt = PanelPoint(hwnd, at);
                    SetCapture(hwnd);
                }
                else if (&n == g_write) // only a click: extend the selection
                {
                    D2D1_RECT_F in = TextArea(r);
                    const D2D1_POINT_2F m = PanelPoint(hwnd, at);
                    n.caret = CardPoint(n, in.right - in.left, m.x - in.left, m.y - in.top + g_cardScroll);
                    PaintPanel();
                }
                return 0;
            }
            if (msg == WM_LBUTTONDBLCLK) // show or put away
            {
                StopWriting();
                ShowNote(n, !IsWindowVisible(n.hwnd));
                PaintPanel();
                return 0;
            }
            g_down = g_mouseAt = PanelPoint(hwnd, at);
            if (&n == g_write) // already typing here: place the caret, drag to select
            {
                D2D1_RECT_F in = TextArea(r);
                n.caret = CardPoint(n, in.right - in.left, g_down.x - in.left, g_down.y - in.top + g_cardScroll);
                if (GetKeyState(VK_SHIFT) >= 0) n.anchor = n.caret;
                g_selecting = true;
                PaintPanel();
            }
            else g_held = code - 100; // a click starts typing, a drag swaps
            SetCapture(hwnd);
        }
        return 0;
    }
    case WM_LBUTTONUP:
    {
        if (g_slide >= 0 || g_pan >= 0) { ReleaseCapture(); return 0; }
        if (g_selecting) { ReleaseCapture(); return 0; }
        if (g_held >= 0)
        {
            const int from = g_held;
            const bool dragged = g_dragging;
            const int code = PanelHit(hwnd, at);
            const int to = code >= 2000 && code < 3000 ? (code - 2000) / 10 : code >= 100 && code < 1000 ? code - 100 : -1;
            ReleaseCapture();
            if (from >= static_cast<int>(g_notes.size())) return 0;
            if (dragged && code >= 8000 && code < 8100) // dropped on a folder ("all" takes it out)
            {
                const int i = code - 8001;
                D2D1_RECT_F r;
                if ((code == 8000 || i < static_cast<int>(g_folders.size())) && CardRect(from, r)) // fly in from the hand
                {
                    g_into = from;
                    g_intoCode = code;
                    g_intoFrom = PanelPoint(hwnd, at);
                    g_intoSize = { r.right - r.left, r.bottom - r.top };
                    g_intoZoom = LiftZoom();
                    g_intoAt = GetTickCount64();
                    SetTimer(hwnd, CardTimer, 15, nullptr);
                }
                g_aim = 0;
                g_aimAt = 0;
                if (code == 8000) g_notes[from]->folder = 0;
                else if (i < static_cast<int>(g_folders.size())) g_notes[from]->folder = g_folders[i].id;
                Save();
                RepaintAll(); // it takes the folder's colour
            }
            else if (dragged)
            {
                if (to >= 0 && to != from)
                {
                    D2D1_RECT_F r;
                    if (CardRect(from, r))
                    {
                        const D2D1_POINT_2F m = PanelPoint(hwnd, at);
                        g_flyDrop = { m.x - (r.right - r.left) / 2, m.y - (r.bottom - r.top) / 2 };
                        g_flyFrom = from;
                        g_flyTo = to;
                        g_flyAt = GetTickCount64();
                        SetTimer(hwnd, CardTimer, 15, nullptr);
                    }
                    std::swap(g_notes[from], g_notes[to]);
                    Save();
                }
            }
            else
            {
                D2D1_RECT_F r;
                if (!CardRect(from, r)) return 0;
                StopWriting();
                Note& n = *g_notes[from];
                g_write = &n;
                g_cardScroll = 0;
                D2D1_RECT_F in = TextArea(r);
                n.caret = n.anchor = CardPoint(n, in.right - in.left, g_down.x - in.left, g_down.y - in.top);
            }
            PaintPanel();
            return 0;
        }
        const int code = PanelHit(hwnd, at);
        if (code < 100 || code >= 1000) Pick(code);
        return 0;
    }
    case WM_CAPTURECHANGED:
        g_selecting = false;
        if (g_pan >= 0)
        {
            if (g_pan < static_cast<int>(g_notes.size())) SavePlace(*g_notes[g_pan]);
            g_pan = -1;
        }
        if (g_held >= 0) { g_held = -1; g_dragging = false; PaintPanel(); }
        if (g_slide >= 0)
        {
            const int k = g_slide;
            g_slide = -1;
            if (k <= 2) SaveBg();
            else if (k == 3) SaveTextSize();
            else if (k == 5) SaveGap();
            else if (k >= 6) SaveBar();
            else
            {
                SaveBarSize();
                g_peek = false;
                RepaintAll();
            }
            if (k == 2) { LoadPicture(); RepaintAll(); }
        }
        return 0;
    case WM_RBUTTONUP:
    {
        const int code = PanelHit(hwnd, at);
        if (code >= 8001 && code < 8100 && code - 8001 < static_cast<int>(g_folders.size())) // right-click a folder
        {
            const int id = g_folders[code - 8001].id;
            EndNaming();
            g_folderMenu = g_folderMenu == id && g_folderSel == id ? 0 : id;
            g_folderSel = id;
            PaintPanel();
            return 0;
        }
        if (code >= 2000 && code < 3000 && (code - 2000) % 10 == 7) // right-click the picture icon: take it off
        {
            Note& n = *g_notes[(code - 2000) / 10];
            n.picName.clear();
            n.pic = Picture{};
            Paint(n);
            Save();
            PaintPanel();
            return 0;
        }
        PostMessageW(hwnd, WM_CLOSE, 0, 0); // right-click closes, as it opened
        return 0;
    }
    case WM_NCRBUTTONUP:
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
        return 0;
    case WM_MOUSEWHEEL:
    {
        POINT in = at; // wheel messages carry screen points
        ScreenToClient(hwnd, &in);
        D2D1_RECT_F r{};
        const int card = CardOf(PanelHit(hwnd, in));
        const bool alt = GetAsyncKeyState(VK_MENU) < 0;
        if (card >= 0 && !g_notes[card]->pic.px.empty() && CardRect(card, r)
            && (alt || (GET_KEYSTATE_WPARAM(wp) & MK_SHIFT))) // the same keys as on the note
        {
            Note& n = *g_notes[card];
            const int delta = GET_WHEEL_DELTA_WPARAM(wp);
            if (alt) AltWheel(hwnd, n.pic, delta, (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL) != 0, [] { PaintPanel(); });
            else PlaceBox(n.pic, r.right - r.left, r.bottom - r.top, 0, 0, delta > 0 ? 1.1f : 1 / 1.1f);
            SavePlace(n);
            Paint(n);
            PaintPanel();
            return 0;
        }
        const float most = std::max(0.0f, BuildPanel().height - g_viewH);
        const float want = g_scrollTo - GET_WHEEL_DELTA_WPARAM(wp) / 120.0f * 70;
        g_scrollTo = std::clamp(want, 0.0f, most);
        if (most > 0) g_scrollV += (want - g_scrollTo) * 0.12f; // bounce at either end
        g_gliding = true;
        SetTimer(hwnd, ScrollTimer, 15, nullptr);
        return 0;
    }
    case WM_DROPFILES:
    {
        HDROP drop = reinterpret_cast<HDROP>(wp);
        POINT p{};
        DragQueryPoint(drop, &p);
        wchar_t file[MAX_PATH]{};
        DragQueryFileW(drop, 0, file, MAX_PATH);
        DragFinish(drop);
        const int card = CardOf(PanelHit(hwnd, p));
        if (card >= 0)
        {
            StopWriting();
            SetNotePicture(*g_notes[card], file);
        }
        SetForegroundWindow(hwnd);
        PaintPanel();
        return 0;
    }
    case WM_TIMER:
        if (wp == GlideTimer)
        {
            PaintPanel();
            if (!g_twBusy) KillTimer(hwnd, GlideTimer);
            return 0;
        }
        if (wp == CardTimer)
        {
            const ULONGLONG now = GetTickCount64();
            if (now - g_overAt > 200 && now - g_flyAt > 440 && now - g_aimAt > 200 && now - g_intoAt > IntoMs + 360)
            {
                KillTimer(hwnd, CardTimer);
                g_flyFrom = g_into = -1;
                g_intoCode = 0;
            }
            PaintPanel();
            return 0;
        }
        if (wp != ScrollTimer) break;
        g_scrollV = (g_scrollV + (g_scrollTo - g_scroll) * 0.09f) * 0.68f;
        g_scroll += g_scrollV;
        if (std::abs(g_scrollTo - g_scroll) < 0.3f && std::abs(g_scrollV) < 0.3f)
        {
            g_scroll = g_scrollTo;
            g_scrollV = 0;
            g_gliding = false;
            KillTimer(hwnd, ScrollTimer);
        }
        PaintPanel();
        return 0;
    case WM_MOUSEMOVE:
    {
        if (g_slide >= 0)
        {
            if (g_slide == 4) g_peek = true; // show the toolbars while sizing them
            Slide(hwnd, at.x);
            return 0;
        }
        const D2D1_POINT_2F before = g_mouseAt;
        g_mouseAt = PanelPoint(hwnd, at);
        if (g_pan >= 0)
        {
            D2D1_RECT_F r;
            if (g_pan < static_cast<int>(g_notes.size()) && CardRect(g_pan, r))
            {
                Note& n = *g_notes[g_pan];
                PlaceBox(n.pic, r.right - r.left, r.bottom - r.top, g_mouseAt.x - before.x, g_mouseAt.y - before.y, 1);
                Paint(n);
                PaintPanel();
            }
            return 0;
        }
        if (g_selecting)
        {
            D2D1_RECT_F r;
            if (Note* n = Writing())
                for (size_t i = 0; i < g_notes.size(); i++)
                    if (g_notes[i].get() == n && CardRect(static_cast<int>(i), r))
                    {
                        D2D1_RECT_F in = TextArea(r);
                        n->caret = CardPoint(*n, in.right - in.left, g_mouseAt.x - in.left, g_mouseAt.y - in.top + g_cardScroll);
                        g_follow = true;
                        PaintPanel();
                    }
            return 0;
        }
        if (g_held >= 0)
        {
            if (!g_dragging && std::hypot(g_mouseAt.x - g_down.x, g_mouseAt.y - g_down.y) >= 5)
            {
                StopWriting();
                g_dragging = true;
                g_aim = 0;
                g_aimAt = 0;
            }
            if (g_dragging)
            {
                const int code = PanelHit(hwnd, at);
                const int aim = code >= 8000 && code < 8100 ? code : 0;
                if (aim != g_aim)
                {
                    g_aim = aim;
                    g_aimAt = GetTickCount64();
                    SetTimer(hwnd, CardTimer, 15, nullptr);
                }
                PaintPanel();
            }
            return 0;
        }
        int close = -1; // the card whose lower edge the mouse is close to
        int under = -1; // the card under the mouse
        for (auto& [r, code] : BuildPanel().items)
            if (code >= 100 && code < 2000 && g_mouseAt.x >= r.left && g_mouseAt.x < r.right
                && g_mouseAt.y >= r.top && g_mouseAt.y < r.bottom)
            {
                under = code - 100;
                if (code >= 1000) under = code; // a trash item
                else if (g_mouseAt.y >= r.bottom - 40) close = under;
            }
        if (under != g_over)
        {
            g_sureItem = -1;
            g_over = under;
            g_overAt = GetTickCount64();
            SetTimer(hwnd, CardTimer, 15, nullptr);
        }
        const bool moved = close != g_near;
        g_near = close;
        int code = PanelHit(hwnd, at);
        TRACKMOUSEEVENT t{ sizeof(t), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&t);
        if (code != 70) g_sure = false;
        if (code != 3001) g_sureBin = false;
        if (code != g_hover || moved) { g_hover = code; PaintPanel(); }
        return 0;
    }
    case WM_MOUSELEAVE: g_hover = g_near = g_over = g_sureItem = -1; g_sure = g_sureBin = false; PaintPanel(); return 0;
    case WM_KEYDOWN:
        if (CardKey(msg, wp, lp)) return 0;
        if (wp == VK_ESCAPE) PostMessageW(hwnd, WM_CLOSE, 0, 0);
        return 0;
    case WM_CHAR:
    case WM_IME_STARTCOMPOSITION:
    case WM_IME_COMPOSITION:
        if (CardKey(msg, wp, lp)) return 0;
        break;
    case WM_IME_ENDCOMPOSITION:
        CardKey(msg, wp, lp);
        break;
    case WM_IME_SETCONTEXT: // the card draws the composing text itself
        lp &= ~ISC_SHOWUICOMPOSITIONWINDOW;
        break;
    case WM_ACTIVATE: // clicking elsewhere leaves the panel open: close with the cross, Esc or right-click
        if (LOWORD(wp) == WA_INACTIVE && !g_keepPanel)
        {
            StopWriting();
            PaintPanel();
        }
        return 0;
    case WM_CLOSE:
        StopWriting();
        GiveBack();
        break;
    case WM_NCDESTROY:
        EndRecord();
        if (g_panel == hwnd) { g_panel = nullptr; g_write = nullptr; g_peek = false; }
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void ClosePanel()
{
    if (!g_panel) return;
    StopWriting();
    GiveBack();
    DestroyWindow(g_panel);
}

static int g_openTab = 0; // page the next OpenPanel starts on

static void OpenPanel(Note*)
{
    ClosePanel();
    static bool registered = false;
    if (!registered)
    {
        WNDCLASSW wc{};
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = PanelProc;
        wc.hInstance = g_instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"RicePanel";
        registered = RegisterClassW(&wc) != 0;
    }
    LoadPanel();
    g_hover = g_slide = g_near = g_held = g_pan = -1;
    g_sure = g_sureBin = g_dragging = g_selecting = g_fromTool = false;
    g_tab = g_twTab = g_openTab;
    g_openTab = 0;
    g_scroll = g_scrollTo = g_scrollV = 0;
    g_gliding = false;
    g_over = g_flyFrom = g_into = -1;
    g_aim = g_intoCode = 0;
    g_tw.clear();

    POINT at;
    GetCursorPos(&at);
    RECT area = WorkArea(RECT{ at.x, at.y, at.x, at.y });
    UINT dpi = GetDpiForSystem();
    int w = MulDiv(static_cast<int>(PanelW), dpi, 96), h = MulDiv(static_cast<int>(PanelH), dpi, 96);
    h = std::min<int>(h, area.bottom - area.top - 12);
    g_viewH = h * 96.0f / dpi;
    g_panel = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | (g_pc.pin != 2 ? WS_EX_TOPMOST : 0), L"RicePanel", L"RiceNotes",
        WS_POPUP, (area.left + area.right - w) / 2, (area.top + area.bottom - h) / 2, w, h,
        nullptr, nullptr, g_instance, nullptr);
    if (!g_panel) return;
    DragAcceptFiles(g_panel, TRUE); // drop a picture on a card
    PaintPanel();
    int d = MulDiv(32, dpi, 96);
    SetWindowRgn(g_panel, CreateRoundRectRgn(0, 0, w + 1, h + 1, d, d), TRUE);
    Blur(g_panel, 3);
    ShowWindow(g_panel, SW_SHOW);
    SetForegroundWindow(g_panel);
}

// right-click on a note or tool: open, or close if already open
static void TogglePanel(Note* from)
{
    if (g_panel)
    {
        RECT r;
        GetWindowRect(g_panel, &r);
        // only another program counts as covering: our own note over its middle must not block closing
        const HWND top = WindowFromPoint({ (r.left + r.right) / 2, (r.top + r.bottom) / 2 });
        DWORD who = 0;
        GetWindowThreadProcessId(top, &who);
        if (g_pc.pin == 2 && top != g_panel && who != GetCurrentProcessId())
            SetForegroundWindow(g_panel); // it was hiding behind something: bring it up instead
        else ClosePanel();
        return;
    }
    g_openTab = from ? 1 : 2; // a note opens the notes page, a time tool the widgets page
    OpenPanel(from);
    g_fromTool = !from;
    PaintPanel();
}
