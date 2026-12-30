// a springy move from one box to another, shared by notes and time tools; the blur is off meanwhile
struct Hop { HWND hwnd; RECT a, b; std::function<void()> paint; };
static void SpringAll(const std::vector<Hop>& hops) // all of them bounce together
{
    if (hops.empty()) return;
    for (auto& j : hops) Blur(j.hwnd, 0);
    const ULONGLONG from = GetTickCount64();
    for (float t = 0; t < 1; )
    {
        t = std::min(1.0f, (GetTickCount64() - from) / 380.0f);
        const float u = t - 1, e = 1 + u * u * (2.6f * u + 1.6f); // overshoots, then settles
        auto at = [&](LONG p, LONG q) { return static_cast<int>(std::lround(p + (q - p) * e)); };
        for (auto& j : hops)
        {
            const int d = MulDiv(24, GetDpiForWindow(j.hwnd), 96);
            const int l = at(j.a.left, j.b.left), top = at(j.a.top, j.b.top);
            const int w = at(j.a.right - j.a.left, j.b.right - j.b.left), h = at(j.a.bottom - j.a.top, j.b.bottom - j.b.top);
            SetWindowPos(j.hwnd, nullptr, l, top, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
            SetWindowRgn(j.hwnd, CreateRoundRectRgn(0, 0, w + 1, h + 1, d, d), TRUE);
            j.paint();
        }
        Sleep(6);
    }
    for (auto& j : hops) Blur(j.hwnd, 3);
}
template <class F> static void Spring(HWND hwnd, RECT a, RECT b, F paint)
{
    SpringAll({ Hop{ hwnd, a, b, paint } });
}

static void Bounce(Note& n, bool fromCentre)
{
    RECT a, b;
    GetWindowRect(n.hwnd, &a);
    Refit(n, fromCentre);
    GetWindowRect(n.hwnd, &b);
    Spring(n.hwnd, a, b, [&] { Paint(n); });
}

// a new note floats up: small and faint, then springs to full size
static void PopIn(Note& n)
{
    RECT b;
    GetWindowRect(n.hwnd, &b);
    RECT a = b;
    InflateRect(&a, -(b.right - b.left) / 6, -(b.bottom - b.top) / 6);
    OffsetRect(&a, 0, MulDiv(22, GetDpiForWindow(n.hwnd), 96));
    const ULONGLONG from = GetTickCount64();
    Spring(n.hwnd, a, b, [&]
    {
        g_alpha = static_cast<BYTE>(std::min<ULONGLONG>(255, 40 + (GetTickCount64() - from)));
        Paint(n);
    });
    g_alpha = 255;
    Paint(n);
}

static void BarClick(Note& n, int button)
{
    HWND hwnd = n.hwnd;
    if (button == 0) { NewNote(n); return; }
    if (button == 4) { StayUp(n); TrashNote(n); return; } // n is gone after this
    if (button == 6) { n.more = true; Paint(n); return; }
    if (button == 7) { n.more = false; DropNotePicture(n); return; }
    if (button == 5) { CloseNote(n); return; } // n may be gone after this
    if (button == 1) n.color = (n.color + 1) % 4;
    else if (button == 2)
    {
        n.size = (n.size + 1) % 5;
        n.cw = n.ch = 0;
        n.big = false;
        Bounce(n, false);
    }
    else if (button == 3)
    {
        n.pin = !n.pin;
        SetWindowPos(hwnd, n.pin ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    Paint(n);
    QueueSave(hwnd); // don't write the file on every click
}

static void Erase(Note& n, size_t at, size_t len)
{
    n.text.erase(at, len);
    n.style.erase(n.style.begin() + at, n.style.begin() + at + len);
}

// remember the state before an edit; quick typing is grouped into one step
static void Snapshot(Note& n, bool force = false)
{
    ULONGLONG now = GetTickCount64();
    if (force || n.undo.empty() || now - n.lastEdit > 700) n.undo.push_back({ n.text, n.style });
    if (n.undo.size() > 100) n.undo.erase(n.undo.begin());
    n.lastEdit = now;
}

static void Undo(Note& n)
{
    if (n.undo.empty()) return;
    n.text = n.undo.back().first;
    n.style = n.undo.back().second;
    n.undo.pop_back();
    n.caret = n.anchor = std::min(n.caret, n.text.size());
    n.lastEdit = 0;
}

static void Format(Note& n, uint8_t bit)
{
    size_t from = std::min(n.anchor, n.caret), to = std::max(n.anchor, n.caret);
    if (from == to)
    {
        int now = n.pen >= 0 ? n.pen : from > 0 ? n.style[from - 1] : 0;
        n.pen = now ^ bit;
        return;
    }
    Snapshot(n, true);
    bool all = std::all_of(n.style.begin() + from, n.style.begin() + to, [&](uint8_t s) { return s & bit; });
    for (size_t i = from; i < to; i++) n.style[i] = all ? n.style[i] & ~bit : n.style[i] | bit;
}

static void DeleteSelection(Note& n)
{
    size_t from = std::min(n.anchor, n.caret), to = std::max(n.anchor, n.caret);
    Erase(n, from, to - from);
    n.caret = n.anchor = from;
}

static void Insert(Note& n, const std::wstring& s, int force = -1)
{
    DeleteSelection(n);
    int st = force >= 0 ? force : n.pen >= 0 ? n.pen
        : n.caret > 0 && n.text[n.caret - 1] != L'\n' ? n.style[n.caret - 1] : 0;
    n.style.insert(n.style.begin() + n.caret, s.size(), static_cast<uint8_t>(st));
    n.text.insert(n.caret, s);
    n.caret += s.size();
    n.anchor = n.caret;
}

static void Copy(const Note& n)
{
    size_t from = std::min(n.anchor, n.caret), to = std::max(n.anchor, n.caret);
    if (from == to || !OpenClipboard(n.hwnd)) return;
    std::wstring s;
    for (size_t i = from; i < to; i++)
    {
        if (n.text[i] == L'\n') s += L'\r';
        s += n.text[i];
    }
    EmptyClipboard();
    size_t bytes = (s.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes))
    {
        memcpy(GlobalLock(mem), s.c_str(), bytes);
        GlobalUnlock(mem);
        if (!SetClipboardData(CF_UNICODETEXT, mem)) GlobalFree(mem);
    }
    CloseClipboard();
}

static void PasteText(Note& n)
{
    if (!OpenClipboard(n.hwnd)) return;
    if (HANDLE data = GetClipboardData(CF_UNICODETEXT))
        if (auto p = static_cast<const wchar_t*>(GlobalLock(data)))
        {
            std::wstring s = p;
            GlobalUnlock(data);
            std::erase(s, L'\r');
            Insert(n, s);
        }
    CloseClipboard();
}

// step one character left or right, keeping surrogate pairs (emoji) together
static size_t Prev(const std::wstring& t, size_t i)
{
    if (i == 0) return 0;
    i--;
    if (i > 0 && IS_LOW_SURROGATE(t[i])) i--;
    return i;
}
static size_t Next(const std::wstring& t, size_t i)
{
    if (i >= t.size()) return i;
    i++;
    if (i < t.size() && IS_LOW_SURROGATE(t[i])) i++;
    return i;
}

// the bottom bar: 0-3 text style, 4 list, 5 to-do (on the caret's line)
static void FormatClick(Note& n, int k)
{
    SetFocus(n.hwnd);
    if (k < 4) Format(n, static_cast<uint8_t>(1 << k));
    else
    {
        const std::wstring& marker = k == 4 ? Bullet : Todo;
        const size_t ls = LineStart(n.text, n.caret), len = MarkerLength(n.text, ls);
        const bool same = len && (k == 5) == IsTodo(n.text, ls);
        const size_t add = same ? 0 : marker.size();
        Snapshot(n, true);
        Erase(n, ls, len);
        if (add)
        {
            n.text.insert(ls, marker);
            n.style.insert(n.style.begin() + ls, add, 0);
        }
        auto shift = [&](size_t& p) { if (p >= ls) p = p < ls + len ? ls + add : p - len + add; };
        shift(n.caret);
        shift(n.anchor);
    }
    Paint(n);
    QueueSave(n.hwnd);
}

static std::wstring ImeString(HIMC imc, DWORD kind)
{
    LONG bytes = ImmGetCompositionStringW(imc, kind, nullptr, 0);
    if (bytes <= 0) return L"";
    std::wstring s(bytes / sizeof(wchar_t), L'\0');
    ImmGetCompositionStringW(imc, kind, s.data(), bytes);
    return s;
}

