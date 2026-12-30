// ---------- lists and to-dos (same rules as the C# version) ----------

static const std::wstring Bullet = L"\u2022\u2002 ";
static const std::wstring Todo = L"\u2610 ";   // unchecked box
static const std::wstring Done = L"\u2611 ";   // checked box

static size_t LineStart(const std::wstring& t, size_t i)
{
    if (i == 0) return 0;
    size_t p = t.rfind(L'\n', i - 1);
    return p == std::wstring::npos ? 0 : p + 1;
}

static bool IsTodo(const std::wstring& t, size_t ls)
{
    return t.compare(ls, 2, Todo) == 0 || t.compare(ls, 2, Done) == 0;
}

static size_t MarkerLength(const std::wstring& t, size_t ls)
{
    if (t.compare(ls, Bullet.size(), Bullet) == 0) return Bullet.size();
    return IsTodo(t, ls) ? Todo.size() : 0;
}

static IDWriteTextLayout* MakeLayout(const std::wstring& s, const std::vector<uint8_t>& st, int w, int h, float scale)
{
    float pad = 18 * scale;
    IDWriteTextLayout* layout = nullptr;
    g_dwrite->CreateTextLayout(s.c_str(), static_cast<UINT32>(s.size()),
        g_format, w - pad * 2, h - pad * 2, &layout);
    for (UINT32 i = 0; layout && i < st.size(); i++)
    {
        DWRITE_TEXT_RANGE one{ i, 1 };
        if (st[i] & 1) layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, one);
        if (st[i] & 2) layout->SetFontStyle(DWRITE_FONT_STYLE_ITALIC, one);
        if (st[i] & 4) layout->SetUnderline(TRUE, one);
        if (st[i] & 8) layout->SetStrikethrough(TRUE, one);
    }
    return layout;
}

// line start of the check box under this point, or npos
static size_t CheckAt(const Note& n, POINT screen)
{
    RECT rc;
    GetClientRect(n.hwnd, &rc);
    ScreenToClient(n.hwnd, &screen);
    float scale = GetDpiForWindow(n.hwnd) / 96.0f, pad = 18 * scale;
    if (screen.y < TopPad * scale || screen.y > rc.bottom - BottomPad * scale) return std::wstring::npos;
    IDWriteTextLayout* layout = MakeLayout(n.text, n.style, rc.right, rc.bottom, scale);
    if (!layout) return std::wstring::npos;
    size_t found = std::wstring::npos;
    for (size_t ls = 0; ls < n.text.size() && found == std::wstring::npos; )
    {
        if (IsTodo(n.text, ls))
        {
            float x = 0, y = 0;
            DWRITE_HIT_TEST_METRICS m{};
            layout->HitTestTextPosition(static_cast<UINT32>(ls), FALSE, &x, &y, &m);
            x += pad;
            y += TopPad * scale - n.scroll;
            if (screen.x >= x - 12 * scale && screen.x <= x + 36 * scale
                && screen.y >= y - 4 * scale && screen.y <= y + m.height + 4 * scale) found = ls;
        }
        size_t end = n.text.find(L'\n', ls);
        if (end == std::wstring::npos) break;
        ls = end + 1;
    }
    layout->Release();
    return found;
}

// ---------- mouse and selection ----------

// text position under a client point; over = the point is on the text itself
static size_t HitPoint(const Note& n, float x, float y, bool* over = nullptr)
{
    RECT rc;
    GetClientRect(n.hwnd, &rc);
    float scale = GetDpiForWindow(n.hwnd) / 96.0f, pad = 18 * scale;
    if (over) *over = false;
    IDWriteTextLayout* layout = MakeLayout(n.text, n.style, rc.right, rc.bottom, scale);
    y += n.scroll + (18 - TopPad) * scale;
    if (!layout) return n.caret;
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS m{};
    layout->HitTestPoint(x - pad, y - pad, &trailing, &inside, &m);
    layout->Release();
    // a little wider than the text itself (two extra half-width characters each side)
    if (over) *over = !n.text.empty() && y - pad >= m.top && y - pad < m.top + m.height
        && x - pad >= -20 * scale && x - pad <= m.left + m.width + 40 * scale;
    size_t i = std::min<size_t>(m.textPosition + (trailing ? m.length : 0), n.text.size());
    if (trailing && i > 0 && n.text[i - 1] == L'\n') i--; // stay on the clicked line
    return i;
}

// up / down / Home / End: aim from where the caret is now
static size_t LineMove(const Note& n, WPARAM key)
{
    RECT rc;
    GetClientRect(n.hwnd, &rc);
    float scale = GetDpiForWindow(n.hwnd) / 96.0f, pad = 18 * scale;
    IDWriteTextLayout* layout = MakeLayout(n.text, n.style, rc.right, rc.bottom, scale);
    if (!layout) return n.caret;
    float x = 0, y = 0;
    DWRITE_HIT_TEST_METRICS m{};
    layout->HitTestTextPosition(static_cast<UINT32>(n.caret), FALSE, &x, &y, &m);
    layout->Release();
    if (key == VK_UP) y -= m.height / 2;
    else if (key == VK_DOWN) y += m.height * 1.5f;
    else y += m.height / 2;
    if (key == VK_HOME) x = 0;
    if (key == VK_END) x = static_cast<float>(rc.right);
    return HitPoint(n, x + pad, y + TopPad * scale - n.scroll);
}

