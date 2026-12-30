// command palette (Ctrl+Alt+F), same idea as ..\Launcher.cs. included by main.cpp before the tray
#pragma once

struct Entry
{
    std::wstring title, kind, keys;
    std::function<void()> go;
    int dot = -1; // colour of the dot, -1 = none
};

static HWND g_palette = nullptr;
static std::wstring g_query, g_typing; // committed text / text still in the IME
static std::vector<Entry> g_found;
static int g_sel = 0, g_top = 0;
static float g_palScroll = 0, g_palVel = 0; // the list glides to row g_top
static LPARAM g_mouse = 0;
constexpr int PalW = 560, PalH = 430, RowY = 66, RowH = 38, Rows = 9;

static float g_palZoom = 1; // Ctrl+wheel, 0.8 to 1.6
static std::wstring PalZoomFile()
{
    std::wstring s = LookFile();
    return s.substr(0, s.rfind(L'\\')) + L"\\palsize.dat";
}

// size the window for the zoom (never bigger than the screen), centred on the given area
static void FitPalette(const RECT& area)
{
    UINT dpi = GetDpiForWindow(g_palette);
    float room = std::min((area.right - area.left) / float(MulDiv(PalW, dpi, 96)),
        (area.bottom - area.top) / float(MulDiv(PalH, dpi, 96)));
    float zoom = std::min(g_palZoom, room);
    int w = static_cast<int>(MulDiv(PalW, dpi, 96) * zoom), h = static_cast<int>(MulDiv(PalH, dpi, 96) * zoom);
    int d = MulDiv(24, dpi, 96);
    SetWindowPos(g_palette, nullptr, (area.left + area.right - w) / 2, (area.top + area.bottom - h) / 2, w, h,
        SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowRgn(g_palette, CreateRoundRectRgn(0, 0, w + 1, h + 1, d, d), TRUE);
}

// pixels per design unit: follows the window, so a screen-limited zoom stays right
static float PalUnit(HWND hwnd)
{
    RECT rc;
    GetClientRect(hwnd, &rc);
    return rc.right / float(PalW);
}

static std::wstring Lower(std::wstring s)
{
    for (auto& c : s) c = static_cast<wchar_t>(towlower(c));
    return s;
}

// every word of the query must appear somewhere
static bool Matches(const std::wstring& text)
{
    std::wstring hay = Lower(text), q = Lower(g_query);
    for (size_t a = q.find_first_not_of(L' '); a != std::wstring::npos; )
    {
        size_t b = std::min(q.find(L' ', a), q.size());
        if (hay.find(q.substr(a, b - a)) == std::wstring::npos) return false;
        a = q.find_first_not_of(L' ', b);
    }
    return true;
}

static void Reveal(Note& n)
{
    Solo(n.hwnd, true); // only this one comes forward
    ShowWindow(n.hwnd, SW_SHOW);
    SetForegroundWindow(n.hwnd);
    SetFocus(n.hwnd);
    Paint(n);
}

static std::vector<size_t> g_clipRows; // which clip each row of the drawer is

static void FilterClips()
{
    g_clipRows.clear();
    for (int pass = 0; pass < 2; pass++) // pinned first
        for (size_t i = 0; i < g_clips.size(); i++)
        {
            const Clip& c = g_clips[i];
            if (c.pinned != (pass == 0) || !Matches(c.text)) continue;
            std::wstring line = c.text.substr(c.text.find_first_not_of(L" \r\n\t\u3000"), 80);
            for (auto& ch : line)
                if (ch == L'\r' || ch == L'\n' || ch == L'\t') ch = L' ';
            g_found.push_back({ line, c.pinned ? L"釘住" : L"", L"", [s = c.text] { ClipPaste(s); },
                c.pinned ? static_cast<int>(T().accent[1]) : -1 });
            g_clipRows.push_back(i);
        }
}

static void Filter()
{
    g_found.clear();
    g_sel = g_top = 0;
    g_palScroll = g_palVel = 0;
    if (g_clipMode) { FilterClips(); return; }
    bool asked = g_query.find_first_not_of(L' ') != std::wstring::npos;
    auto add = [](Entry e) { if (Matches(e.title + L" " + e.kind + L" " + e.keys)) g_found.push_back(std::move(e)); };

    add({ L"新增便利貼", L"指令", L"new add", [] { NewNote(Note{}); } });
    add({ L"截圖釘在桌面", L"指令", L"Ctrl+Alt+S shot screenshot pin", [] { ShotSoon(false); } });
    add({ L"擷取畫面文字", L"指令", L"Ctrl+Alt+T ocr text", [] { ShotSoon(true); } });
    add({ L"剪貼簿", L"指令", L"Ctrl+Alt+C clipboard", [] { ClipSoon(); } });
    add({ g_clipPaused ? L"繼續記錄剪貼簿" : L"暫停記錄剪貼簿", L"指令", L"clipboard pause",
        [] { g_clipPaused = !g_clipPaused; SaveClips(); } });
    for (auto& p : g_notes)
    {
        Note* n = p.get();
        if (!Matches(n->text + L" 便利貼")) continue;
        size_t a = n->text.find_first_not_of(L" \n\t\u3000");
        std::wstring title = a == std::wstring::npos ? L"（空白）"
            : n->text.substr(a, std::min(n->text.find(L'\n', a), n->text.size()) - a);
        g_found.push_back({ title, IsWindowVisible(n->hwnd) ? L"便利貼" : L"已收起", L"",
            [n] { Reveal(*n); }, static_cast<int>(NoteAccent(*n)) });
    }
    add({ L"全部叫出", L"指令", L"show", [] { ShowTucked(); for (auto& n : g_notes) Reveal(*n); } });
    add({ L"全部收起", L"指令", L"hide", [] { TuckAll(); } });
    add({ L"設定", L"指令", L"settings", [] { OpenPanel(nullptr); } });
    for (int i = 0; i < 3; i++)
        add({ std::wstring(g_widget[i] ? L"關閉" : L"開啟") + WidgetNames[i], L"指令",
            i == 0 ? L"cpu ram gpu monitor" : i == 1 ? L"weather" : L"music", [i] { ToggleWidget(i); } });
    for (int i = 0; i < ToolN; i++)
        add({ std::wstring(g_tool[i].hwnd ? L"關閉" : L"開啟") + ToolNames[i], L"指令", i == 4 ? L"alarm" : L"clock timer",
            [i] { ToggleTool(i); } });
    static const wchar_t* sides[4] = { L"靠左排好", L"靠右排好", L"靠上排好", L"靠下排好" };
    for (int i = 0; i < 4; i++) add({ sides[i], L"指令", L"排列 tile", [i] { Tidy(i); } });
    add({ g_h12 ? L"時鐘改用 24 小時制" : L"時鐘改用 12 小時制", L"指令", L"clock 12 24", [] { ToggleHour12(); } });
    add({ L"還原排列前", L"指令", L"排列 undo", [] { UndoTidy(); } });
    add({ AutoStart() ? L"關閉開機啟動" : L"開啟開機啟動", L"指令", L"autostart", [] { ToggleAutoStart(); } });
    if (asked) // themes and the trash only show up when searched for
    {
        for (size_t i = 0; i < g_trash.size(); i++)
        {
            std::wstring line = g_trash[i].text.substr(0, std::min<size_t>(g_trash[i].text.find(L'\n'), 40));
            if (Matches(g_trash[i].text + L" 垃圾桶 trash"))
                g_found.push_back({ line, L"還原", L"", [i] { Restore(i); }, static_cast<int>(T().accent[g_trash[i].color]) });
        }
        if (!g_trash.empty())
            add({ L"清空垃圾桶", L"指令", L"trash", []
            {
                if (MessageBoxW(g_palette, L"清空後就找不回來了，確定嗎？", L"RiceNotes", MB_OKCANCEL | MB_DEFBUTTON2) != IDOK) return;
                g_trash.clear();
                SaveTrash();
            } });
        for (int i = 0; i < 9; i++)
            add({ Themes[i].name, L"主題", L"theme", [i]
            {
                g_look.theme = i;
                SaveLook();
                for (auto& n : g_notes)
                    if (IsWindowVisible(n->hwnd)) Paint(*n);
                PaintTools();
            }, static_cast<int>(Themes[i].accent[1]) });
        size_t first = 0; // names that begin with what was typed go to the top
        const std::wstring typed = Lower(g_query);
        for (const App& a : g_apps)
        {
            if (!Matches(a.name)) continue;
            Entry e{ a.name, L"程式", L"", [path = a.path] { RunApp(path); } };
            if (Lower(a.name).rfind(typed, 0) == 0) g_found.insert(g_found.begin() + first++, std::move(e));
            else g_found.push_back(std::move(e));
        }
        std::wstring sum;
        if (Calculate(g_query, sum))
            g_found.insert(g_found.begin(), { L"= " + sum, L"複製", L"", [sum] { QuickCopy(g_palette, sum); } });
        // last one: keep what was typed as a new note
        std::wstring q = g_query;
        g_found.push_back({ L"記下「" + q + L"」", L"新便利貼", L"", [q]
        {
            size_t before = g_notes.size();
            NewNote(Note{});
            if (g_notes.size() == before) return;
            Note& n = *g_notes.back();
            Insert(n, q);
            Paint(n);
            Save();
        } });
    }
}

static void PText(const std::wstring& s, D2D1_RECT_F r, float size, uint32_t color, float alpha = 1, bool right = false)
{
    bool own = g_look.font >= 0 && g_look.font < static_cast<int>(g_families.size());
    IDWriteTextFormat* f = nullptr;
    if (FAILED(g_dwrite->CreateTextFormat(own ? g_families[g_look.font].c_str() : L"Microsoft JhengHei UI",
        own ? g_fonts : nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, size, L"zh-TW", &f))) return;
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (right) f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
    g_brush->SetColor(D2D1::ColorF(color, alpha));
    g_rt->DrawText(s.c_str(), static_cast<UINT32>(s.size()), f, r, g_brush, D2D1_DRAW_TEXT_OPTIONS_CLIP);
    f->Release();
}

static void PaintPalette()
{
    uint32_t accent = T().accent[1];
    Present(g_palette, T().bg, Mix(T().bg, accent, 0.55f), [&](HDC dc, int w, int h, float scale)
    {
        RECT rc{ 0, 0, w, h };
        g_rt->BindDC(dc, &rc);
        g_rt->BeginDraw();
        scale = PalUnit(g_palette);
        g_rt->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale));
        std::wstring shown = g_query + g_typing;
        PText(L"❯", D2D1::RectF(20, 12, 44, 52), 18, accent);
        if (shown.empty()) PText(g_clipMode ? L"剪貼簿　Ctrl+D 釘住　Del 刪除" : L"找便利貼、指令、程式，或直接算…", D2D1::RectF(48, 12, PalW - 20, 52), 19, Ink(), 0.4f);
        else PText(shown, D2D1::RectF(48, 12, PalW - 20, 52), 19, Ink());
        float typed = 0; // where the typed text ends
        {
            bool own = g_look.font >= 0 && g_look.font < static_cast<int>(g_families.size());
            IDWriteTextFormat* f = nullptr;
            IDWriteTextLayout* l = nullptr;
            if (SUCCEEDED(g_dwrite->CreateTextFormat(own ? g_families[g_look.font].c_str() : L"Microsoft JhengHei UI",
                own ? g_fonts : nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL, 19, L"zh-TW", &f)))
            {
                g_dwrite->CreateTextLayout(shown.c_str(), static_cast<UINT32>(shown.size()), f, 2000, 40, &l);
                DWRITE_TEXT_METRICS m{};
                if (l) { l->GetMetrics(&m); typed = m.widthIncludingTrailingWhitespace; l->Release(); }
                f->Release();
            }
        }
        DrawCaret(g_palette, std::min(48 + typed + 1, PalW - 20.f), 18, 28, 1, accent);
        g_brush->SetColor(D2D1::ColorF(accent, 0.25f));
        g_rt->FillRectangle(D2D1::RectF(16, 58, PalW - 16, 59), g_brush);
        const float listEnd = static_cast<float>(RowY + Rows * RowH);
        g_rt->PushAxisAlignedClip(D2D1::RectF(0, static_cast<float>(RowY), PalW, listEnd), D2D1_ANTIALIAS_MODE_ALIASED);
        for (int i = 0; i < static_cast<int>(g_found.size()); i++)
        {
            float y = RowY + i * RowH - g_palScroll;
            if (y + RowH <= RowY || y >= listEnd) continue;
            const Entry& e = g_found[i];
            if (i == g_sel)
            {
                g_brush->SetColor(D2D1::ColorF(accent, 0.16f));
                g_rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(12, y, PalW - 12, y + RowH), 10, 10), g_brush);
            }
            if (e.dot >= 0)
            {
                g_brush->SetColor(D2D1::ColorF(e.dot));
                g_rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(30, y + RowH / 2), 4.5f, 4.5f), g_brush);
            }
            PText(e.title, D2D1::RectF(48, y, PalW - 110, y + RowH), 16, Ink());
            PText(e.kind, D2D1::RectF(PalW - 100, y, PalW - 24, y + RowH), 12, Ink(), 0.45f, true);
        }
        g_rt->PopAxisAlignedClip();
        if (static_cast<int>(g_found.size()) > Rows) // thin scroll bar, as in the settings panel
        {
            auto pill = [&](float l, float t, float r, float b, uint32_t color, float alpha)
            {
                g_brush->SetColor(D2D1::ColorF(color, alpha));
                g_rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(l, t, r, b), (r - l) / 2, (r - l) / 2), g_brush);
            };
            const float all = static_cast<float>(g_found.size() * RowH), view = static_cast<float>(Rows * RowH);
            const float len = view * view / all;
            const float at = RowY + std::clamp(g_palScroll / (all - view), 0.0f, 1.0f) * (view - len);
            pill(PalW - 10, RowY, PalW - 5, listEnd, Ink(), 0.05f);
            pill(PalW - 10, at, PalW - 5, at + len, accent, 0.65f);
            pill(PalW - 9, at + 3, PalW - 8, at + len - 3, 0xFFFFFF, 0.3f);
        }
        g_rt->SetTransform(D2D1::Matrix3x2F::Identity());
        g_rt->EndDraw();

        if (HIMC imc = ImmGetContext(g_palette)) // candidate list goes under the input line
        {
            CANDIDATEFORM cand{ 0, CFS_CANDIDATEPOS, { static_cast<LONG>(48 * scale), static_cast<LONG>(54 * scale) }, {} };
            ImmSetCandidateWindow(imc, &cand);
            ImmReleaseContext(g_palette, imc);
        }
    });
}

static void Choose(int i)
{
    g_sel = (i + static_cast<int>(g_found.size())) % std::max(1, static_cast<int>(g_found.size()));
    if (g_sel < g_top) g_top = g_sel;
    if (g_sel >= g_top + Rows) g_top = g_sel - Rows + 1;
    SetTimer(g_palette, 12, 15, nullptr); // glide there
    PaintPalette();
}

static void RunSelected()
{
    if (g_sel < 0 || g_sel >= static_cast<int>(g_found.size())) return;
    HWND self = g_palette;
    auto go = g_found[g_sel].go;
    go();
    FocusAway(self); // closing must not let Windows pick a note (that lifts all of them)
    DestroyWindow(self);
}

static int RowAt(HWND hwnd, LPARAM lp)
{
    float y = static_cast<short>(HIWORD(lp)) / PalUnit(hwnd);
    if (y < RowY || y >= RowY + Rows * RowH) return -1;
    int i = static_cast<int>((y - RowY + g_palScroll) / RowH);
    return i >= g_top && i < static_cast<int>(g_found.size()) && i < g_top + Rows ? i : -1;
}

static LRESULT CALLBACK PaletteProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (hwnd != g_palette) return DefWindowProcW(hwnd, msg, wp, lp);
    if (CaretWake(msg)) g_caretDim = false;
    switch (msg)
    {
    case WM_APP + 10: // the caret fades
        PaintPalette();
        return 0;
    case WM_TIMER:
    {
        if (wp != 12) break;
        const float goal = static_cast<float>(g_top * RowH);
        g_palVel = (g_palVel + (goal - g_palScroll) * 0.09f) * 0.68f;
        g_palScroll += g_palVel;
        if (std::abs(goal - g_palScroll) < 0.3f && std::abs(g_palVel) < 0.3f)
        {
            g_palScroll = goal;
            g_palVel = 0;
            KillTimer(hwnd, 12);
        }
        PaintPalette();
        return 0;
    }
    case WM_MOUSEMOVE:
    {
        int i = RowAt(hwnd, lp);
        if (lp != g_mouse && i >= 0 && i != g_sel) Choose(i);
        g_mouse = lp;
        return 0;
    }
    case WM_LBUTTONUP:
        if (RowAt(hwnd, lp) >= 0) { g_sel = RowAt(hwnd, lp); RunSelected(); }
        return 0;
    case WM_MOUSEWHEEL:
        if (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL)
        {
            g_palZoom = std::clamp(g_palZoom + (GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 0.1f : -0.1f), 0.8f, 1.6f);
            std::ofstream(PalZoomFile().c_str(), std::ios::binary).write(reinterpret_cast<const char*>(&g_palZoom), sizeof(g_palZoom));
            RECT r;
            GetWindowRect(hwnd, &r);
            FitPalette(WorkArea(r));
            PaintPalette();
        }
        else
        {
            const int want = g_sel + (GET_WHEEL_DELTA_WPARAM(wp) > 0 ? -1 : 1);
            const int last = std::max(0, static_cast<int>(g_found.size()) - 1);
            if (want < 0) g_palVel -= 6; // bounce at either end
            if (want > last) g_palVel += 6;
            Choose(std::clamp(want, 0, last));
        }
        return 0;
    case WM_KEYDOWN:
    {
        bool ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0;
        const bool onClip = g_clipMode && g_sel >= 0 && g_sel < static_cast<int>(g_clipRows.size()) && !g_found.empty();
        if (onClip && ((ctrl && wp == 'D') || wp == VK_DELETE))
        {
            const size_t i = g_clipRows[g_sel];
            if (wp == VK_DELETE) g_clips.erase(g_clips.begin() + i);
            else g_clips[i].pinned = !g_clips[i].pinned;
            SaveClips();
            Filter();
            PaintPalette();
        }
        else if (onClip && ctrl && wp == VK_RETURN) // Ctrl+Enter: keep it as a note
        {
            const std::wstring whole = g_clips[g_clipRows[g_sel]].text;
            std::wstring text;
            for (wchar_t c : whole)
                if (c != L'\r') text += c;
            FocusAway(hwnd);
            DestroyWindow(hwnd);
            const size_t before = g_notes.size();
            NewNote(Note{});
            if (g_notes.size() == before) return 0;
            Note& n = *g_notes.back();
            Insert(n, text);
            Paint(n);
            Save();
        }
        else if (wp == VK_ESCAPE) { FocusAway(hwnd); DestroyWindow(hwnd); }
        else if (wp == VK_RETURN) RunSelected();
        else if (wp == VK_DOWN || (wp == VK_TAB && !shift) || (ctrl && (wp == 'J' || wp == 'N'))) Choose(g_sel + 1);
        else if (wp == VK_UP || (wp == VK_TAB && shift) || (ctrl && (wp == 'K' || wp == 'P'))) Choose(g_sel - 1);
        return 0;
    }
    case WM_CHAR:
        if (wp == VK_BACK && !g_query.empty()) g_query.erase(Prev(g_query, g_query.size()));
        else if (wp >= 32 && wp != 127) g_query += static_cast<wchar_t>(wp);
        else return 0;
        Filter();
        PaintPalette();
        return 0;
    case WM_IME_SETCONTEXT:
        lp &= ~ISC_SHOWUICOMPOSITIONWINDOW;
        break;
    case WM_IME_STARTCOMPOSITION: return 0;
    case WM_IME_COMPOSITION:
        if (HIMC imc = ImmGetContext(hwnd))
        {
            bool done = (lp & GCS_RESULTSTR) != 0;
            if (done) g_query += ImeString(imc, GCS_RESULTSTR);
            g_typing = ImeString(imc, GCS_COMPSTR);
            ImmReleaseContext(hwnd, imc);
            if (done) Filter();
            PaintPalette();
        }
        return 0;
    case WM_IME_ENDCOMPOSITION:
        g_typing.clear();
        PaintPalette();
        break;
    case WM_ACTIVATE: // click elsewhere to close
        if (LOWORD(wp) == WA_INACTIVE) PostMessageW(hwnd, WM_CLOSE, 0, 0);
        return 0;
    case WM_NCDESTROY:
        g_palette = nullptr;
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void TogglePalette()
{
    if (g_palette) { FocusAway(g_palette); DestroyWindow(g_palette); return; }
    static bool registered = false;
    if (!registered)
    {
        WNDCLASSW wc{};
        wc.lpfnWndProc = PaletteProc;
        wc.hInstance = g_instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"RicePalette";
        registered = RegisterClassW(&wc) != 0;
    }
    g_clipMode = g_clipWanted;
    g_clipWanted = false;
    UINT dpi = GetDpiForSystem();
    int w = MulDiv(PalW, dpi, 96), h = MulDiv(PalH, dpi, 96);
    POINT at;
    GetCursorPos(&at);
    RECT area = WorkArea(RECT{ at.x, at.y, at.x, at.y });
    g_query.clear();
    g_typing.clear();
    LoadApps();
    Filter();
    float zoom = 1;
    if (std::ifstream(PalZoomFile().c_str(), std::ios::binary).read(reinterpret_cast<char*>(&zoom), sizeof(zoom)))
        g_palZoom = std::clamp(zoom, 0.8f, 1.6f);
    g_palette = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"RicePalette", L"RiceNotes",
        WS_POPUP, (area.left + area.right - w) / 2, (area.top + area.bottom - h) / 2, w, h,
        nullptr, nullptr, g_instance, nullptr);
    if (!g_palette) return;
    FitPalette(area);
    PaintPalette();
    Blur(g_palette, 3);
    ShowWindow(g_palette, SW_SHOW);
    SetForegroundWindow(g_palette);
    SetFocus(g_palette);
}

static void OpenClips() // the same window, listing the clipboard
{
    if (g_palette)
    {
        const bool already = g_clipMode;
        TogglePalette(); // closes it
        if (already) return;
    }
    g_clipWanted = true;
    TogglePalette();
}
