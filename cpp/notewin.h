// ---------- windows ----------

static void Solo(HWND hwnd, bool alone)
{
    // windows sharing an owner come forward together: the one being used stands on its own
    // until it loses focus, then goes back to the desktop (so Win+D still keeps it)
    SetWindowLongPtrW(hwnd, GWLP_HWNDPARENT, alone ? 0 : reinterpret_cast<LONG_PTR>(FindWindowW(L"Progman", nullptr)));
}

static bool Open(Note& n)
{
    UINT dpi = GetDpiForSystem();
    int w = MulDiv(NoteW(n), dpi, 96), h = MulDiv(NoteH(n), dpi, 96);
    // keep it reachable if the screen layout changed
    int left = GetSystemMetrics(SM_XVIRTUALSCREEN), top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    n.x = std::clamp(n.x, left, left + GetSystemMetrics(SM_CXVIRTUALSCREEN) - 80);
    n.y = std::clamp(n.y, top, top + GetSystemMetrics(SM_CYVIRTUALSCREEN) - 40);

    CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW, L"RiceNote", L"RiceNote", WS_POPUP,
        n.x, n.y, w, h, FindWindowW(L"Progman", nullptr), nullptr, g_instance, &n); // owned by the desktop: stays on Win+D; WM_NCCREATE fills n.hwnd
    if (!n.hwnd) return false;
    if (g_taskbar) ApplyTaskbar(n.hwnd);
    DragAcceptFiles(n.hwnd, TRUE); // drop a picture on the note
    Paint(n);
    // clip the blur a little looser than the drawn corner, so the edge stays smooth
    int d = MulDiv(24, dpi, 96);
    SetWindowRgn(n.hwnd, CreateRoundRectRgn(0, 0, w + 1, h + 1, d, d), TRUE);
    Blur(n.hwnd, 3);
    if (!n.away) // put away last time: stays that way
    {
        Solo(n.hwnd, true); // before showing: otherwise every note on the desktop comes forward with it
        ShowWindow(n.hwnd, SW_SHOW);
    }
    if (n.pin) SetWindowPos(n.hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (!n.away) SetForegroundWindow(n.hwnd);
    return true;
}

static void PopIn(Note& n); // after Spring

// is a visible note already sitting (nearly) here?
static bool Taken(int x, int y, int close)
{
    for (auto& o : g_notes)
        if (o->hwnd && IsWindowVisible(o->hwnd) && std::abs(o->x - x) < close && std::abs(o->y - y) < close) return true;
    return false;
}

// a new note lands like a sheet laid on the last one: offset far enough to see both
static void NewNote(const Note& from)
{
    auto n = std::make_unique<Note>();
    n->color = from.color; // then the colour most notes are wearing
    int worn[4]{};
    for (auto& o : g_notes) worn[o->color & 3]++;
    for (uint8_t c = 0; c < 4; c++)
        if (worn[c] > worn[n->color & 3]) n->color = c;
    n->pin = from.pin; // or a pinned parent would cover it
    const UINT dpi = GetDpiForSystem();
    const int step = MulDiv(36, dpi, 96), w = MulDiv(NoteW(*n), dpi, 96), h = MulDiv(NoteH(*n), dpi, 96);
    const RECT area = WorkArea(RECT{ from.x, from.y, from.x + w, from.y + h });
    const int side = from.x + step + w > area.right ? -step : step; // no room on the right: go left
    int x = from.x + side, y = from.y + step;
    for (int i = 0; i < 40 && Taken(x, y, step / 2); i++)
    {
        x += side;
        y += step;
        if (y + h > area.bottom || x < area.left || x + w > area.right) // start another pile higher up
        {
            x = from.x + side * (i % 4 + 2);
            y = area.top + step;
        }
    }
    n->x = std::clamp<int>(x, area.left, std::max<int>(area.left, area.right - w));
    n->y = std::clamp<int>(y, area.top, std::max<int>(area.top, area.bottom - h));
    Note& ref = *n;
    g_notes.push_back(std::move(n));
    g_alpha = 0; // unseen until the pop-up starts
    g_fadeOnly = &ref.hwnd; // the note being left repaints meanwhile: it must not vanish too
    if (!Open(ref)) { g_alpha = 255; g_fadeOnly = nullptr; g_notes.pop_back(); return; }
    PopIn(ref);
    g_fadeOnly = nullptr;
    Save();
}

// before hiding or destroying the active window, give the focus to the program used before.
// Letting it fall on another note would lift every note on the desktop
static void FocusAway(HWND leaving)
{
    if (GetForegroundWindow() != leaving) return;
    SetForegroundWindow(FocusHome(leaving));
}
static void StayUp(const Note& leaving) { FocusAway(leaving.hwnd); }

// Ctrl+W: an empty note is deleted, others are only put away
static void CloseNote(Note& n)
{
    StayUp(n);
    HWND hwnd = n.hwnd;
    if (n.picName.empty() && n.text.find_first_not_of(L" \r\n\t\u3000") == std::wstring::npos)
    {
        DestroyWindow(hwnd);
        std::erase_if(g_notes, [&](auto& p) { return p.get() == &n; });
    }
    else ShowWindow(hwnd, SW_HIDE);
    Save();
}

// apply the note's size (and zoom) to its window
static void Refit(Note& n, bool fromCentre)
{
    UINT dpi = GetDpiForWindow(n.hwnd);
    float zoom = n.big ? 1.6f : 1.0f;
    int w = static_cast<int>(MulDiv(NoteW(n), dpi, 96) * zoom);
    int h = static_cast<int>(MulDiv(NoteH(n), dpi, 96) * zoom);
    int d = MulDiv(24, dpi, 96);
    RECT r;
    GetWindowRect(n.hwnd, &r);
    RECT area = WorkArea(r);
    // zoom grows around the middle; a size change keeps the toolbar corner still
    int x = fromCentre ? (r.left + r.right - w) / 2 : r.left; // a size change grows to the right
    int y = fromCentre ? (r.top + r.bottom - h) / 2 : r.top;
    if (fromCentre && !n.big) { x = n.home.x; y = n.home.y; } // zooming back: return where it was
    n.x = std::clamp<int>(x, area.left, std::max<int>(area.left, area.right - w));
    n.y = std::clamp<int>(y, area.top, std::max<int>(area.top, area.bottom - h));
    SetWindowPos(n.hwnd, nullptr, n.x, n.y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowRgn(n.hwnd, CreateRoundRectRgn(0, 0, w + 1, h + 1, d, d), TRUE);
}

