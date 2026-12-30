static int ToolBusy(); // tools_proc.h
static bool MusicOpen();   // widgets.h
static void ToggleMusic(); // widgets.h
static bool MusicPlaying(); // widgets.h

static void MarkTools() // which of the + menu's tools are open, and which are running
{
    g_plusRun = ToolBusy();
    if (MusicPlaying()) g_plusRun |= 1 << 6;
    static const int tool[6] = { -1, 3, 2, 0, 1, 4 };
    g_plusOn = 0;
    for (int k = 1; k < 6; k++)
        if (ToolOn(tool[k])) g_plusOn |= 1 << k;
    if (MusicOpen()) g_plusOn |= 1 << 6;
}

static void ToggleBeside(int i); // tools_proc.h

static void PlusPick(int k) // the + menu: 0 note, 1 stopwatch, 2 countdown, 3 clock, 4 pomodoro, 5 alarm, 6 music
{
    static const int tool[6] = { -1, 3, 2, 0, 1, 4 };
    if (k == 0) NewNote(Note{});
    else if (k == 6) ToggleMusic();
    else ToggleBeside(tool[k]);
}

// label the toolbar icon under the mouse
static void TipFor(const Note& n, int code)
{
    static const wchar_t* plus[7] = { L"新增便利貼", L"碼錶", L"倒數計時", L"時鐘", L"番茄鐘", L"鬧鐘", L"音樂跳動" };
    const wchar_t* text = code == 0 ? L"新增與小工具" : code == 1 ? L"顏色" : code == 3 ? (n.pin ? L"取消置頂" : L"置頂")
        : code == 4 ? L"刪除" : code == 5 ? L"隱藏" : code == 6 ? L"更多" : code == 7 ? L"移除圖片"
        : code >= 50 && code <= 56 ? plus[code - 50] : nullptr;
    if (!text) { HideTip(); return; }
    const std::wstring label = std::wstring(text) + (code >= 51 && code <= 56 && (g_plusOn >> (code - 50) & 1) ? L"（開）" : L"");
    RECT rc;
    GetClientRect(n.hwnd, &rc);
    float s = GetDpiForWindow(n.hwnd) / 96.0f;
    s *= BarZoom(rc.right / s);
    float x = 0, y = 28; // from the right edge, and the icon's lower edge
    if (code >= 50) { x = static_cast<float>(196 - 28 * PlusSlot[code - 50] - 14); y = 56; }
    else
    {
        for (int i = 0; i < 4; i++)
            if (BarTop[i] == code) x = static_cast<float>(112 - 28 * i - 14);
        for (int i = 0; i < 3; i++)
            if (BarMenu[i] == code) { x = static_cast<float>(28 * (3 - i) - 14); y = 56; }
    }
    ShowTip(n.hwnd, label.c_str(), { static_cast<LONG>(rc.right - x * s), static_cast<LONG>(y * s) });
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_NCCREATE)
    {
        auto note = static_cast<Note*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        note->hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(note));
    }
    Note* n = reinterpret_cast<Note*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!n) return DefWindowProcW(hwnd, msg, wp, lp);
    if (CaretWake(msg)) g_caretDim = false;

    switch (msg)
    {
    case WM_SYSCOMMAND: // Alt is used for dragging and the wheel: no hidden menu mode after it
        if ((wp & 0xFFF0) == SC_KEYMENU) return 0;
        break;
    case WM_APP + 10: // the caret fades
        Paint(*n);
        return 0;
    case WM_MOUSEACTIVATE: // only this note comes forward
        Solo(hwnd, true);
        return MA_ACTIVATE;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) Solo(hwnd, false);
        break;
    case WM_NCLBUTTONDOWN: // a click anywhere writes, only a drag moves
    {
        POINT p{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
        if (wp != HTCAPTION || DragDetect(hwnd, p)) break;
        SetForegroundWindow(hwnd);
        SetFocus(hwnd);
        ScreenToClient(hwnd, &p);
        n->pen = -1;
        n->caret = n->anchor = HitPoint(*n, static_cast<float>(p.x), static_cast<float>(p.y));
        n->follow = true;
        Paint(*n);
        return 0;
    }
    case WM_RBUTTONUP:
    case WM_NCRBUTTONUP: // right-click: settings, again to close
        TogglePanel(n);
        return 0;
    case WM_NCLBUTTONDBLCLK: // double-click an empty spot: zoom in / back
        if (!n->big)
        {
            RECT now;
            GetWindowRect(hwnd, &now);
            n->home = { now.left, now.top };
        }
        n->big = !n->big;
        Bounce(*n, true);
        Paint(*n);
        QueueSave(hwnd);
        return 0;
    case WM_NCHITTEST: // on text or a check box: select / toggle; anywhere else: drag
    {
        POINT p{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
        POINT in = p;
        ScreenToClient(hwnd, &in);
        const bool wasLow = n->low;
        {
            RECT rc;
            GetClientRect(hwnd, &rc);
            const float k = GetDpiForWindow(hwnd) / 96.0f;
            n->low = in.y >= rc.bottom - 44 * k * BarZoom(rc.right / k);
        }
        int bar = BarHit(hwnd, in);
        if (n->hush)
        {
            POINT c;
            GetCursorPos(&c);
            if (c.x != n->hushAt.x || c.y != n->hushAt.y) n->hush = false;
        }
        if (!n->bar && !n->hush) // the mouse just came in: show the toolbar
        {
            n->bar = true;
            n->more = false;
            g_plusWnd = nullptr;
            SetTimer(hwnd, BarTimer, 200, nullptr);
            Blur(hwnd, 0); // Windows 10 can keep a stale frost: ask for a fresh one
            Blur(hwnd, 3);
            Paint(*n);
        }
        if (n->bar && n->hot != std::max(bar, -1))
        {
            n->hot = std::max(bar, -1);
            if (bar == 0) { g_plusWnd = hwnd; MarkTools(); SetTimer(hwnd, 13, 60, nullptr); } // hovering + opens its menu
            else if (g_plusWnd == hwnd && bar < 50) g_plusWnd = nullptr;
            n->more = bar == 6 || (n->more && (bar == 1 || bar == 4 || bar == 7)); // hovering opens it
            Paint(*n);
            TipFor(*n, n->hot);
        }
        if (n->bar && wasLow != n->low) Paint(*n);
        if (bar >= 0 || EdgeAt(hwnd, in)) return HTCLIENT;
        if (!n->pic.px.empty() && GetAsyncKeyState(VK_SHIFT) < 0) return HTCLIENT; // Shift+drag the picture
        if (CheckAt(*n, p) != std::wstring::npos) return HTCLIENT;
        if (GetKeyState(VK_MENU) < 0) return HTCAPTION; // Alt+drag always moves
        ScreenToClient(hwnd, &p);
        bool over = false;
        HitPoint(*n, static_cast<float>(p.x), static_cast<float>(p.y), &over);
        return over ? HTCLIENT : HTCAPTION;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT)
        {
            POINT p;
            GetCursorPos(&p);
            POINT in = p;
            ScreenToClient(hwnd, &in);
            int edge = BarHit(hwnd, in) >= 0 ? 0 : EdgeAt(hwnd, in);
            SetCursor(LoadCursorW(nullptr, edge ? EdgeCursor(edge)
                : BarHit(hwnd, in) >= 0 || CheckAt(*n, p) != std::wstring::npos ? IDC_HAND : IDC_IBEAM));
            return TRUE;
        }
        break;
    case WM_LBUTTONDBLCLK: // fast clicks arrive as double-clicks: count every one
    case WM_LBUTTONDOWN:
    {
        POINT p{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
        if (int button = BarHit(hwnd, p); button >= 0 && n->bar)
        {
            HideTip();
            if (button == 0) return 0; // + only opens its menu
            if (button == 50) { g_plusWnd = nullptr; Paint(*n); PlusPick(0); }
            else if (button > 50) // tools toggle and the menu stays
            {
                PlusPick(button - 50);
                MarkTools();
                Paint(*n);
            }
            else if (button >= 40) FormatClick(*n, button - 40);
            else BarClick(*n, button);
            return 0;
        }
        if (int edge = EdgeAt(hwnd, p)) { StartEdge(*n, edge); return 0; }
        if (!n->pic.px.empty() && (wp & MK_SHIFT)) // Shift+drag: the picture. Shift+click still selects
        {
            POINT at = p;
            ClientToScreen(hwnd, &at);
            if (DragDetect(hwnd, at))
            {
                n->panning = true;
                n->panAt = p;
                SetCapture(hwnd);
            }
            else
            {
                n->caret = HitPoint(*n, static_cast<float>(p.x), static_cast<float>(p.y));
                Paint(*n);
            }
            return 0;
        }
        POINT screen = p;
        ClientToScreen(hwnd, &screen);
        size_t ls = CheckAt(*n, screen);
        if (ls != std::wstring::npos)
        {
            Snapshot(*n, true);
            n->text[ls] = n->text[ls] == Todo[0] ? Done[0] : Todo[0];
            QueueSave(hwnd);
        }
        else
        {
            n->pen = -1;
            n->caret = HitPoint(*n, static_cast<float>(p.x), static_cast<float>(p.y));
            if (GetKeyState(VK_SHIFT) >= 0) n->anchor = n->caret;
            SetCapture(hwnd);
        }
        Paint(*n);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (g_edge && GetCapture() == hwnd) { DragEdge(*n); return 0; }
        if (n->panning && GetCapture() == hwnd)
        {
            POINT p{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
            PlacePicture(*n, float(p.x - n->panAt.x), float(p.y - n->panAt.y), 1);
            n->panAt = p;
            Paint(*n);
            return 0;
        }
        if (GetCapture() == hwnd)
        {
            size_t i = HitPoint(*n, static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)));
            if (i != n->caret) { n->caret = i; n->follow = true; Paint(*n); }
        }
        return 0;
    case WM_CAPTURECHANGED:
        if (g_edge) EndEdge(*n);
        if (n->panning)
        {
            n->panning = false;
            SavePlace(*n);
        }
        return 0;
    case WM_MOUSEWHEEL:
        if (GetKeyState(VK_MENU) < 0 && !n->pic.px.empty()) // Alt: brightness, Ctrl+Alt: blur
        {
            AltWheel(hwnd, n->pic, GET_WHEEL_DELTA_WPARAM(wp), (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL) != 0,
                [n] { Paint(*n); });
            SavePlace(*n);
            Paint(*n);
            return 0;
        }
        if (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL) // Ctrl+wheel: next / previous size
        {
            n->size = static_cast<uint8_t>((n->size + (GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : 4)) % 5);
            n->cw = n->ch = 0;
            n->big = false;
            Bounce(*n, false);
            QueueSave(hwnd);
            return 0;
        }
        if ((GET_KEYSTATE_WPARAM(wp) & MK_SHIFT) && !n->pic.px.empty())
        {
            PlacePicture(*n, 0, 0, GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1.1f : 1 / 1.1f);
            SavePlace(*n);
            Paint(*n);
            return 0;
        }
    {
        const float want = n->scrollTo - GET_WHEEL_DELTA_WPARAM(wp) / 120.0f * 40 * GetDpiForWindow(hwnd) / 96;
        n->scrollTo = std::clamp(want, 0.0f, n->most);
        if (n->most > 0)
        {
            n->scrollV += (want - n->scrollTo) * 0.12f; // bounce at either end
            n->gliding = true;
            SetTimer(hwnd, 12, 15, nullptr);
        }
        return 0;
    }
    case WM_LBUTTONUP:
        if (GetCapture() == hwnd) ReleaseCapture();
        return 0;
    case WM_ENTERSIZEMOVE:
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
    case WM_MOVING:
    {
        // always start from the real mouse position, so pulling away lets go
        RECT& r = *reinterpret_cast<RECT*>(lp);
        POINT c;
        GetCursorPos(&c);
        OffsetRect(&r, c.x - g_grab.x - r.left, c.y - g_grab.y - r.top);
        g_raw = { r.left, r.top };
        RECT snapped = r;
        if (g_snap && GetKeyState(VK_MENU) >= 0) // hold Alt to place freely
            SnapRect(hwnd, snapped, c, MulDiv(32, GetDpiForWindow(hwnd), 96));
        g_goal = { snapped.left, snapped.top };
        MovePush(snapped, g_swap && GetKeyState(VK_MENU) >= 0);
        SpringStep(hwnd); // same reason: don't rely on the timer alone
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
        for (auto& i : g_items) // remember where the others ended up
            if (auto other = reinterpret_cast<Note*>(GetWindowLongPtrW(i.hwnd, GWLP_USERDATA)))
            {
                other->x = i.goal.x;
                other->y = i.goal.y;
            }
        n->x = end.left;
        n->y = end.top;
        RememberTools(); // tools that were pushed aside
        if (end.left == g_start.left && end.top == g_start.top) // a click, not a drag
        {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(hwnd, &p);
            n->pen = -1;
            n->caret = n->anchor = HitPoint(*n, static_cast<float>(p.x), static_cast<float>(p.y));
        }
        Blur(hwnd, 3);
        Paint(*n);
        QueueSave(hwnd);
        return 0;
    }
    case WM_DROPFILES:
    {
        HDROP drop = reinterpret_cast<HDROP>(wp);
        wchar_t file[MAX_PATH]{};
        DragQueryFileW(drop, 0, file, MAX_PATH);
        DragFinish(drop);
        SetNotePicture(*n, file);
        PaintPanel(); // its card shows the picture too
        return 0;
    }
    case WM_MOVE: // the picture stays put on the screen while the window moves
        if (g_mode == 2 && n->pic.px.empty()) Paint(*n);
        break;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        Paint(*n);
        return 0;

    case WM_IME_SETCONTEXT: // we draw the composing text ourselves
        lp &= ~ISC_SHOWUICOMPOSITIONWINDOW;
        break;
    case WM_IME_STARTCOMPOSITION:
        n->bar = false;
        n->hush = true;
        GetCursorPos(&n->hushAt);
        Snapshot(*n);
        DeleteSelection(*n); // typing replaces the selection
        return 0;
    case WM_IME_COMPOSITION:
        if (HIMC imc = ImmGetContext(hwnd))
        {
            if (lp & GCS_RESULTSTR)
            {
                Insert(*n, ImeString(imc, GCS_RESULTSTR));
                QueueSave(hwnd);
            }
            n->comp = ImeString(imc, GCS_COMPSTR);
            LONG pos = ImmGetCompositionStringW(imc, GCS_CURSORPOS, nullptr, 0);
            n->compCaret = std::min(static_cast<size_t>(std::max(pos, 0L)), n->comp.size());
            ImmReleaseContext(hwnd, imc);
            n->follow = true;
            Paint(*n);
        }
        return 0;
    case WM_IME_ENDCOMPOSITION:
        n->comp.clear();
        n->compCaret = 0;
        Paint(*n);
        break;

    case WM_CHAR:
        if (wp != VK_BACK && wp != VK_RETURN && (wp < 32 || wp == 127)) return 0;
        n->bar = false;
        n->hush = true;
        GetCursorPos(&n->hushAt);
        Snapshot(*n);
        n->follow = true;
        if (wp == VK_BACK)
        {
            if (n->anchor == n->caret) n->anchor = Prev(n->text, n->caret);
            DeleteSelection(*n);
        }
        else if (wp == VK_RETURN)
        {
            DeleteSelection(*n);
            size_t ls = LineStart(n->text, n->caret), len = MarkerLength(n->text, ls);
            if (len == 0 || n->caret < ls + len) Insert(*n, L"\n");
            else
            {
                size_t end = std::min(n->text.find(L'\n', ls), n->text.size());
                size_t word = n->text.find_first_not_of(L" \t\u3000", ls + len);
                if (word == std::wstring::npos || word >= end) // empty item ends the list
                {
                    Erase(*n, ls, len);
                    n->caret = ls;
                }
                else Insert(*n, L"\n" + (IsTodo(n->text, ls) ? Todo : Bullet), 0);
            }
        }
        else if (wp == VK_SPACE)
        {
            DeleteSelection(*n);
            size_t ls = LineStart(n->text, n->caret);
            std::wstring typed = n->text.substr(ls, n->caret - ls);
            if (typed == L"-" || typed == L"[]")
            {
                Erase(*n, ls, typed.size());
                n->caret = ls;
                Insert(*n, typed == L"-" ? Bullet : Todo, 0);
            }
            else Insert(*n, L" ");
        }
        else if (wp >= 32 && wp != 127) Insert(*n, std::wstring(1, static_cast<wchar_t>(wp)));
        else return 0;
        n->anchor = n->caret;
        Paint(*n);
        QueueSave(hwnd);
        return 0;

    case WM_KEYDOWN:
    {
        bool shift = GetKeyState(VK_SHIFT) < 0;
        n->follow = true;
        if (GetKeyState(VK_CONTROL) < 0)
        {
            if (wp == 'N') NewNote(*n);
            else if (wp == 'P' && shift) // take the picture off (the copy stays for the trash and backups)
            {
                n->picName.clear();
                n->pic = Picture{};
                Paint(*n);
                Save();
            }
            else if (wp == 'W') { if (shift) { StayUp(*n); TrashNote(*n); } else CloseNote(*n); } // n may be gone after this
            else if (wp == 'A') { n->anchor = 0; n->caret = n->text.size(); Paint(*n); }
            else if (wp == 'C') Copy(*n);
            else if (wp == 'X') { Snapshot(*n, true); Copy(*n); DeleteSelection(*n); Paint(*n); QueueSave(hwnd); }
            else if (wp == 'V') { Snapshot(*n, true); PasteText(*n); Paint(*n); QueueSave(hwnd); }
            else if (wp == 'Z') { Undo(*n); Paint(*n); QueueSave(hwnd); }
            else if (wp == 'B' || wp == 'I' || wp == 'U' || wp == 'D')
            {
                Format(*n, wp == 'B' ? 1 : wp == 'I' ? 2 : wp == 'U' ? 4 : 8);
                Paint(*n);
                QueueSave(hwnd);
            }
            return 0;
        }
        if (wp == VK_ESCAPE) { SetFocus(nullptr); Save(); return 0; } // stop editing
        n->pen = -1;
        bool selected = n->anchor != n->caret;
        if (wp == VK_LEFT) n->caret = selected && !shift ? std::min(n->anchor, n->caret) : Prev(n->text, n->caret);
        else if (wp == VK_RIGHT) n->caret = selected && !shift ? std::max(n->anchor, n->caret) : Next(n->text, n->caret);
        else if (wp == VK_UP || wp == VK_DOWN || wp == VK_HOME || wp == VK_END) n->caret = LineMove(*n, wp);
        else if (wp == VK_DELETE)
        {
            Snapshot(*n);
            if (!selected) n->anchor = Next(n->text, n->caret);
            DeleteSelection(*n);
            QueueSave(hwnd);
            Paint(*n);
            return 0;
        }
        else return 0;
        if (!shift) n->anchor = n->caret;
        Paint(*n);
        return 0;
    }

    case WM_TIMER:
        if (wp == 13) // keep the running icons in the + menu moving
        {
            if (g_plusWnd != hwnd || !n->bar) KillTimer(hwnd, 13);
            else
            {
                MarkTools();
                static int moving = 0;
                if (g_plusRun || moving) Paint(*n); // one more paint so the icons settle
                moving = g_plusRun;
            }
            return 0;
        }
        if (wp == 12) // wheel glide
        {
            n->scrollV = (n->scrollV + (n->scrollTo - n->scroll) * 0.09f) * 0.68f;
            n->scroll += n->scrollV;
            if (!n->gliding || (std::abs(n->scrollTo - n->scroll) < 0.3f && std::abs(n->scrollV) < 0.3f))
            {
                if (n->gliding) n->scroll = n->scrollTo;
                n->scrollV = 0;
                n->gliding = false;
                KillTimer(hwnd, 12);
            }
            Paint(*n);
            return 0;
        }
        if (wp == BarTimer) // hide the toolbar once the mouse has left
        {
            POINT p;
            GetCursorPos(&p);
            if (WindowFromPoint(p) != hwnd)
            {
                KillTimer(hwnd, BarTimer);
                n->bar = false;
                n->low = false;
                n->hot = -1;
                n->more = false;
                Paint(*n);
            }
        }
        else if (wp == SaveTimer) { KillTimer(hwnd, SaveTimer); Save(); }
        else if (wp == MoveTimer) SpringStep(hwnd);
        return 0;
    case WM_CLOSE: // Alt+F4
        CloseNote(*n);
        return 0;
    case WM_ENDSESSION: // Windows is shutting down
        if (wp) Save();
        return 0;
    case WM_NCDESTROY:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

