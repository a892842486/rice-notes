// one line of text, centred vertically; family null = the chosen font
static void PanelText(const std::wstring& s, D2D1_RECT_F r, float size, uint32_t color, float alpha = 1,
    DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_CENTER, const wchar_t* family = nullptr, IDWriteFontCollection* fonts = nullptr)
{
    if (!family)
    {
        bool own = g_look.font >= 0 && g_look.font < static_cast<int>(g_families.size());
        family = own ? g_families[g_look.font].c_str() : L"Microsoft JhengHei UI";
        fonts = own ? g_fonts : nullptr;
    }
    IDWriteTextFormat* f = nullptr;
    if (FAILED(g_dwrite->CreateTextFormat(family, fonts, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, size, L"zh-TW", &f))) return;
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    f->SetTextAlignment(align);
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    g_brush->SetColor(D2D1::ColorF(color, alpha));
    g_rt->DrawText(s.c_str(), static_cast<UINT32>(s.size()), f, r, g_brush, D2D1_DRAW_TEXT_OPTIONS_CLIP);
    f->Release();
}

static void Icon(const wchar_t* glyph, D2D1_RECT_F r, float size, uint32_t color, float alpha = 1)
{
    PanelText(glyph, r, size, color, alpha, DWRITE_TEXT_ALIGNMENT_CENTER, L"Segoe MDL2 Assets");
}

static std::wstring FirstLine(const std::wstring& text, bool picture)
{
    size_t a = text.find_first_not_of(L" \n\t\u3000");
    if (a == std::wstring::npos) return picture ? L"（圖片）" : L"（空白）";
    return text.substr(a, std::min(text.find(L'\n', a), text.size()) - a);
}

// the text of one card, including what the input method is still composing
static IDWriteTextLayout* CardLayout(const Note& n, float width)
{
    const float size = PanelSize() - 1;
    bool own = g_look.font >= 0 && g_look.font < static_cast<int>(g_families.size());
    IDWriteTextFormat* f = nullptr;
    if (FAILED(g_dwrite->CreateTextFormat(own ? g_families[g_look.font].c_str() : L"Microsoft JhengHei UI",
        own ? g_fonts : nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, size, L"zh-TW", &f))) return nullptr;
    f->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, size * 1.5f, size * 1.15f);
    std::wstring shown = n.text;
    shown.insert(n.caret, n.comp);
    IDWriteTextLayout* layout = nullptr;
    g_dwrite->CreateTextLayout(shown.c_str(), static_cast<UINT32>(shown.size()), f, width, 100000, &layout);
    f->Release();
    if (!layout) return nullptr;
    auto st = n.style;
    st.insert(st.begin() + n.caret, n.comp.size(), 0);
    for (UINT32 i = 0; i < st.size(); i++)
    {
        DWRITE_TEXT_RANGE one{ i, 1 };
        if (st[i] & 1) layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, one);
        if (st[i] & 2) layout->SetFontStyle(DWRITE_FONT_STYLE_ITALIC, one);
        if (st[i] & 4) layout->SetUnderline(TRUE, one);
        if (st[i] & 8) layout->SetStrikethrough(TRUE, one);
    }
    if (!n.comp.empty()) layout->SetUnderline(TRUE, { static_cast<UINT32>(n.caret), static_cast<UINT32>(n.comp.size()) });
    return layout;
}

// text position in a card under a point given relative to its text area
static size_t CardPoint(const Note& n, float width, float x, float y)
{
    IDWriteTextLayout* layout = CardLayout(n, width);
    if (!layout) return n.caret;
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS m{};
    layout->HitTestPoint(x, y, &trailing, &inside, &m);
    layout->Release();
    size_t i = std::min<size_t>(m.textPosition + (trailing ? m.length : 0), n.text.size());
    if (trailing && i > 0 && n.text[i - 1] == L'\n') i--;
    return i;
}

static D2D1_RECT_F TextArea(D2D1_RECT_F card) { return D2D1::RectF(card.left + 14, card.top + 11, card.right - 14, card.bottom - 11); }

// the note's own picture, very faint behind its card
static void CardPicture(const Note& n, D2D1_RECT_F r, float alpha)
{
    if (n.pic.px.empty()) return;
    ID2D1Bitmap* bitmap = nullptr;
    if (FAILED(g_rt->CreateBitmap(D2D1::SizeU(n.pic.w, n.pic.h), n.pic.px.data(), n.pic.w * 4,
        D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE)), &bitmap))) return;
    float bw = r.right - r.left, bh = r.bottom - r.top, s = std::max(bw / n.pic.w, bh / n.pic.h) * n.pic.zoom;
    float w = bw / s, h = bh / s; // same position and zoom as on the note itself
    float l = std::clamp((n.pic.w - w) / 2 - n.pic.dx * bw / s, 0.0f, std::max(0.0f, n.pic.w - w));
    float t = std::clamp((n.pic.h - h) / 2 - n.pic.dy * bh / s, 0.0f, std::max(0.0f, n.pic.h - h));
    g_rt->DrawBitmap(bitmap, r, alpha * (1 - n.pic.dim) / 0.55f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,
        D2D1::RectF(l, t, l + w, t + h));
    bitmap->Release();
}

struct CaretAt { bool on = false; float x = 0, y = 0, h = 0; };

static void DrawCard(Note& n, D2D1_RECT_F r, uint32_t ink, uint32_t accent, CaretAt& caret)
{
    const bool writing = &n == g_write, shown = IsWindowVisible(n.hwnd) != 0;
    CardPicture(n, r, shown ? 0.19f : 0.09f);
    g_brush->SetColor(D2D1::ColorF(NoteAccent(n), writing ? 0.8f : 0.28f));
    g_rt->DrawRoundedRectangle(D2D1::RoundedRect(r, 14, 14), g_brush, 1);
    D2D1_RECT_F in = TextArea(r);
    IDWriteTextLayout* layout = CardLayout(n, in.right - in.left);
    if (!layout) return;
    float scroll = 0, cx = 0, cy = 0;
    DWRITE_HIT_TEST_METRICS m{};
    if (writing)
    {
        layout->HitTestTextPosition(static_cast<UINT32>(n.caret + n.compCaret), FALSE, &cx, &cy, &m);
        const float view = in.bottom - in.top;
        if (g_follow && cy < g_cardScroll) g_cardScroll = cy;
        if (g_follow && cy + m.height > g_cardScroll + view) g_cardScroll = cy + m.height - view;
        g_follow = false;
        scroll = g_cardScroll;
    }
    g_rt->PushAxisAlignedClip(in, D2D1_ANTIALIAS_MODE_ALIASED);
    if (writing && n.anchor != n.caret && n.comp.empty())
    {
        UINT32 from = static_cast<UINT32>(std::min(n.anchor, n.caret));
        UINT32 len = static_cast<UINT32>(std::max(n.anchor, n.caret)) - from, count = 0;
        layout->HitTestTextRange(from, len, in.left, in.top - scroll, nullptr, 0, &count);
        std::vector<DWRITE_HIT_TEST_METRICS> boxes(count);
        if (count && SUCCEEDED(layout->HitTestTextRange(from, len, in.left, in.top - scroll, boxes.data(), count, &count)))
        {
            g_brush->SetColor(D2D1::ColorF(ink, 0.25f));
            FillSelection(boxes, count, 5.0f);
        }
    }
    g_brush->SetColor(D2D1::ColorF(ink, shown ? 1.0f : 0.4f));
    g_rt->DrawTextLayout(D2D1::Point2F(in.left, in.top - scroll), layout, g_brush);
    if (writing)
    {
        caret = { true, in.left + cx, in.top + cy - scroll, m.height };
        DrawCaret(g_panel, caret.x, caret.y, caret.h, 1, NoteAccent(n));
    }
    g_rt->PopAxisAlignedClip();
    layout->Release();
}

// slider k: 0 opacity, 1 dim, 2 soft focus, 3 note text size, 4 toolbar size, 5 gap (code 89)
static int* SlideValue(int k)
{
    if (k == 5) return &g_gap;
    if (k == 6) return &g_barTint;
    if (k == 7) return &g_barPos;
    if (k == 8) return &g_barZoom;
    if (k == 9) return &g_barPosX;
    return k == 0 ? &g_bg.opacity[g_mode] : k == 1 ? &g_bg.dim[g_mode] : k == 2 ? &g_bg.blur : k == 3 ? &g_textSize : &g_barSize;
}
static int SlideMin(int k) { return k == 3 ? 12 : k == 4 ? 28 : k == 8 ? 5 : 0; }
static int SlideMax(int k) { return k == 8 ? 300 : k == 0 || k >= 6 ? 100 : k == 1 ? 90 : k == 2 || k == 5 ? 30 : k == 3 ? 40 : 56; }
static void SlideTrack(D2D1_RECT_F r, float& from, float& to)
{
    from = r.left + PanelSize() * 6;
    to = r.right - PanelSize() * 2.6f;
}

static void PaintPanel()
{
    if (!g_panel) return;
    const float size = PanelSize();
    const uint32_t accent = T().accent[g_pc.color], base = Mix(T().bg, accent, 0.07f);
    const uint32_t back = Mix(0, base, 0.73f), ink = Ink();
    const float floor = g_mode == 0 ? 0.55f : 0.8f;
    const float glass = floor + (0.98f - floor) * g_bg.opacity[g_mode] / 100.0f;
    PanelLayout p = BuildPanel();
    CaretAt caret;
    float panelScale = 1;
    Present(g_panel, back, Mix(T().bg, accent, 0.5f), [&](HDC dc, int w, int h, float scale)
    {
        panelScale = scale;
        RECT rc{ 0, 0, w, h };
        g_rt->BindDC(dc, &rc);
        g_rt->BeginDraw();
        g_rt->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale));
        auto fillRound = [&](D2D1_RECT_F r, float radius, uint32_t c, float a)
        {
            g_brush->SetColor(D2D1::ColorF(c, a));
            g_rt->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), g_brush);
        };
        auto frame = [&](D2D1_RECT_F r, float radius, uint32_t c, float a, float width = 1.3f)
        {
            g_brush->SetColor(D2D1::ColorF(c, a));
            g_rt->DrawRoundedRectangle(D2D1::RoundedRect(r, radius, radius), g_brush, width);
        };
        const D2D1_RECT_F view = D2D1::RectF(63, 2, PanelW - 2, g_viewH - 2);

        g_brush->SetColor(D2D1::ColorF(0xFFFFFF, 0.086f));
        g_rt->DrawLine({ 62.5f, 10 }, { 62.5f, g_viewH - 10 }, g_brush, 1);
        g_rt->PushAxisAlignedClip(view, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        for (auto& c : p.cards) frame(c, 14, 0xFFFFFF, 0.086f, 1);
        for (auto& [r, t] : p.texts) PanelText(t, r, size, ink, 0.55f, DWRITE_TEXT_ALIGNMENT_LEADING);
        // capsules get one quiet outline around all four cells
        // selection outlines are gathered here and drawn after the controls, so they can slide
        struct Mark { int key; D2D1_RECT_F r; float radius; };
        std::vector<Mark> marks;
        g_twBusy = false;
        if (g_tab != g_twTab) // another page: only the side tab's outline carries over
        {
            std::erase_if(g_tw, [](auto& t) { return t.first != 9; });
            g_twTab = g_tab;
        }

        for (auto& [r, code] : p.items)
            if (code == 20 || code == 64)
                frame(D2D1::RectF(r.left - 3, r.top - 3, r.left + (r.right - r.left) * 4 + 3, r.bottom + 3), 13, 0xFFFFFF, 0.14f, 1);

        auto button = [&](D2D1_RECT_F r, bool on, bool over, int group = 3)
        {
            fillRound(r, 10, 0xFFFFFF, over ? 0.08f : 0.118f);
            if (on) marks.push_back({ group, r, 10 });
        };
        auto labelled = [&](D2D1_RECT_F r, const wchar_t* glyph, const wchar_t* text)
        {
            float wide = size + 8 + size * static_cast<float>(wcslen(text)), l = (r.left + r.right - wide) / 2;
            Icon(glyph, D2D1::RectF(l, r.top, l + size, r.bottom), size - 2, ink);
            PanelText(text, D2D1::RectF(l + size + 8, r.top, r.right, r.bottom), size, ink, 1, DWRITE_TEXT_ALIGNMENT_LEADING);
        };
        D2D1_RECT_F held{}; // the card being carried
        const bool flying = g_flyFrom >= 0 && GetTickCount64() - g_flyAt < 420
            && g_flyFrom < static_cast<int>(g_notes.size()) && g_flyTo < static_cast<int>(g_notes.size());
        D2D1_RECT_F slot[2]{}; // where the two swapped cards belong

        for (auto& [r, code] : p.items)
        {
            const bool over = g_hover == code;
            const D2D1_POINT_2F mid{ (r.left + r.right) / 2, (r.top + r.bottom) / 2 };
            auto dot = [&](uint32_t c, float radius, bool on)
            {
                g_brush->SetColor(D2D1::ColorF(c));
                g_rt->FillEllipse(D2D1::Ellipse(mid, radius, radius), g_brush);
                if (on) marks.push_back({ code >= 74 ? 7 : 1,
                    D2D1::RectF(mid.x - radius - 4, mid.y - radius - 4, mid.x + radius + 4, mid.y + radius + 4), radius + 4 });
            };
            auto cell = [&](const wchar_t* text, float points, uint32_t color, bool on)
            {
                if (on || over) fillRound(r, 10, accent, on ? 0.1f : 0.08f);
                if (on) marks.push_back({ code / 10, r, 10 });
                PanelText(text, r, points, color);
            };
            const bool side = (code >= 90 && code <= 94) || code == 61;
            if (side) g_rt->PopAxisAlignedClip(); // outside the content clip

            if (code >= 8000) // folders
            {
                const bool target = g_dragging && code < 8100 && g_mouseAt.x >= r.left && g_mouseAt.x < r.right
                    && g_mouseAt.y >= r.top && g_mouseAt.y < r.bottom; // a card can be dropped here
                const int i = code - 8001;
                const bool folder = i >= 0 && i < static_cast<int>(g_folders.size());
                const bool on = code == 8000 ? !g_folderSel : folder && g_folders[i].id == g_folderSel;
                const ULONGLONG since = GetTickCount64() - g_intoAt;
                const float pop = g_intoCode == code && since >= IntoMs && since < IntoMs + 340 ? (since - IntoMs) / 340.0f : -1;
                float grow = target ? 1 + 0.14f * AimEase() : 1;
                if (pop >= 0) grow = 1 + 0.22f * std::sin(3.14159f * pop) * (1 - 0.4f * pop);
                g_rt->SetTransform(D2D1::Matrix3x2F::Scale(grow, grow, mid) * D2D1::Matrix3x2F::Scale(scale, scale));
                button(r, on, over, 11);
                if (target) { fillRound(r, 10, accent, 0.3f); frame(r, 10, accent, 1, 1.5f); }
                if (pop >= 0) // swallowed: a glow and one ripple
                {
                    fillRound(r, 10, accent, 0.4f * (1 - pop));
                    const float wide = 14 * pop;
                    frame(D2D1::RectF(r.left - wide, r.top - wide, r.right + wide, r.bottom + wide), 10 + wide, accent, 1 - pop, 1.5f);
                }
                if (code == 8000) PanelText(g_folders.empty() ? L"全部" : L"未分類", r, size, ink);
                else if (code >= 8300 && code <= 8303) // the four folder colours
                {
                    g_brush->SetColor(D2D1::ColorF(FolderColors[code - 8300]));
                    g_rt->FillEllipse(D2D1::Ellipse(mid, 9, 9), g_brush);
                    for (const NoteFolder& d : g_folders)
                        if (d.id == g_folderSel && d.color == code - 8299)
                            g_rt->DrawEllipse(D2D1::Ellipse(mid, 13, 13), g_brush, 1.5f);
                }
                else if (code == 8305) PanelText(L"原本", r, size - 2, ink);
                else if (code == 8304) // show / hide this folder's notes
                {
                    g_brush->SetColor(D2D1::ColorF(ink));
                    if (std::any_of(g_notes.begin(), g_notes.end(), [](auto& n)
                        { return n->folder == g_folderSel && IsWindowVisible(n->hwnd) != 0; }))
                        OpenEyeIcon(mid.x, mid.y, 1.2f);
                    else ShutEyeIcon(mid.x, mid.y, 1.2f);
                }
                else if (code == 8100) Icon(L"\uE710", r, 14, ink);
                else if (code == 8200)
                {
                    if (g_sureFolder) PanelText(L"確定移除？", r, size - 2, ink);
                    else Icon(L"\uE74D", r, 14, ink, 0.6f);
                }
                else if (folder)
                {
                    const bool naming = g_folders[i].id == g_naming;
                    if (g_folders[i].color)
                    {
                        const uint32_t tag = FolderColors[g_folders[i].color - 1];
                        frame(r, 10, tag, 0.9f, 1.4f);
                    }
                    PanelText(naming ? (g_nameFresh && g_nameComp.empty() ? g_folders[i].name : g_folders[i].name + g_nameComp) + L"|"
                        : g_folders[i].name, r, size, naming ? accent : ink);
                }
                g_rt->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale));
            }
            else if (code >= 6000) // a clock face preview, scaled from its own design space
            {
                const int s = code - 6000;
                fillRound(r, 12, 0xFFFFFF, over ? 0.09f : 0.04f);
                if (s == ClockStyle()) marks.push_back({ 8, r, 12 });
                const float z = std::min((r.right - r.left - 8) / 260.0f, (r.bottom - r.top - 8) / ClockHeight(s));
                g_rt->SetTransform(D2D1::Matrix3x2F::Scale(z, z)
                    * D2D1::Matrix3x2F::Translation(mid.x - 130 * z, mid.y - ClockHeight(s) * z / 2)
                    * D2D1::Matrix3x2F::Scale(scale, scale));
                DrawClockFace(s, T().accent[g_toolColor]);
                g_rt->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale));
            }
            else if (code == 61)
            {
                const bool on = g_tab == 3;
                if (over) fillRound(r, 15, accent, 0.1f);
                if (on) marks.push_back({ 9, r, 15 });
                Icon(L"\uE713", r, 20, on ? accent : ink, on || over ? 1.0f : 0.6f);
            }
            else if ((code >= 55 && code <= 59) || (code >= 45 && code <= 47)) // shortcut: click the key, then press the new one
            {
                const int k = code >= 55 ? code - 55 : code - 40;
                const wchar_t* names[8] = { L"新增便利貼", L"全部顯示／收起", L"切換下一張", L"指令面板", L"填滿排列",
                    L"截圖釘在桌面", L"擷取畫面文字", L"剪貼簿" };
                const bool waiting = g_record == k;
                PanelText(names[k], r, size, ink, g_palOn ? 1.0f : 0.4f, DWRITE_TEXT_ALIGNMENT_LEADING);
                const D2D1_RECT_F key = D2D1::RectF(r.right - 210, r.top, r.right, r.bottom);
                button(key, waiting, over);
                PanelText(waiting ? L"按下新組合…" : KeyText(k), key, size - 1, ink);
            }
            else if (code == 71) // the zone layout: click for the next one
            {
                const D2D1_RECT_F pick = D2D1::RectF(r.right - 210, r.top + 2, r.right, r.bottom - 2);
                button(pick, false, over);
                PanelText(L"分區版面（拖曳按 Shift）", r, size, ink, 1, DWRITE_TEXT_ALIGNMENT_LEADING);
                PanelText(ZoneNames[g_zoneLayout], pick, size - 1, ink);
            }
            else if ((code >= 85 && code <= 87) || code == 62 || code == 63 || code == 18 || code == 19) // label left, switch right
            {
                const wchar_t* name = code == 62 ? L"顯示在工作列" : code == 18 ? L"右鍵批次改名" : code == 19 ? L"視窗分區貼齊" : code == 63 ? L"" // the card's title names it
                    : code == 85 ? L"開機啟動" : code == 86 ? L"靠近吸附" : L"推擠換位";
                const bool on = code == 62 ? g_taskbar : code == 18 ? RenameMenuOn() : code == 19 ? g_zonesOn : code == 63 ? g_palOn : SysOn(code - 85);
                PanelText(name, r, size, ink, 1, DWRITE_TEXT_ALIGNMENT_LEADING);
                fillRound(D2D1::RectF(r.right - 52, mid.y - 14, r.right, mid.y + 14), 14, on ? accent : 0xFFFFFF,
                    on ? 0.55f : over ? 0.28f : 0.2f);
                const float kx = on ? r.right - 14 : r.right - 38;
                const D2D1_RECT_F knob = Slid(100 + code, D2D1::RectF(kx - 11, mid.y - 11, kx + 11, mid.y + 11), g_scroll);
                g_brush->SetColor(D2D1::ColorF(ink));
                g_rt->FillEllipse(D2D1::Ellipse({ (knob.left + knob.right) / 2, mid.y }, 11, 11), g_brush);
            }
            else if (code == 72 || code == 73) // hints, not buttons
                labelled(r, L"\uE91B", code == 72 ? L"Alt＋滾輪：單張亮度" : L"Ctrl＋Alt＋滾輪：單張模糊");
            else if (code == 68 || code == 69)
            {
                button(r, false, over);
                labelled(r, code == 68 ? L"\uE896" : L"\uE74D",
                    code == 69 ? L"解除安裝" : HasInstall() ? L"更新安裝版" : L"安裝到這台電腦");
            }
            else if (code == 88 || code == 60)
            {
                button(r, false, over);
                labelled(r, code == 88 ? L"\uE721" : L"\uE8B7", code == 88 ? L"開啟指令面板" : L"備份資料夾");
            }
            else if (code >= 4000) // the trash strip inside the card's right edge
            {
                const bool sure = code >= 5000 && g_sureItem == code - 5000; // a second click deletes for good
                fillRound(r, 10, sure ? 0xB4545F : ink, sure ? 0.9f : over ? 0.26f : 0.12f);
                g_rt->PushAxisAlignedClip(r, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
                g_brush->SetColor(D2D1::ColorF(ink));
                TrashIcon(r.right - 15, mid.y, 1);
                g_rt->PopAxisAlignedClip();
            }
            else if (code >= 3010)
            {
                if (over) fillRound(r, 8, 0xFFFFFF, 0.1f);
                if (code == 3010) // the eye shows how things are now: open = on screen
                {
                    g_brush->SetColor(D2D1::ColorF(ink));
                    if (std::any_of(g_notes.begin(), g_notes.end(), [](auto& n)
                        { return n->folder == g_folderSel && IsWindowVisible(n->hwnd) != 0; }))
                        OpenEyeIcon(mid.x, mid.y, 1.2f);
                    else ShutEyeIcon(mid.x, mid.y, 1.2f);
                }
                else if (code <= 3015) // the five shapes, drawn
                {
                    const int k = code - 3011;
                    float bw = NoteSizes[k][0] / 30.0f, bh = NoteSizes[k][1] / 30.0f;
                    frame(D2D1::RectF(mid.x - bw / 2, mid.y - bh / 2, mid.x + bw / 2, mid.y + bh / 2), 2, ink, 1, 1.4f);
                }
                else
                {
                    const wchar_t* glyphs[6] = { L"\uE72B", L"\uE72A", L"\uE74A", L"\uE74B", L"\uE8A9", L"\uE7A7" };
                    Icon(glyphs[code - 3020], r, 14, ink);
                }
            }
            else if (code == 3001)
            {
                if (over || g_sureBin) fillRound(r, 10, g_sureBin ? 0x6E474E : 0xFFFFFF, g_sureBin ? 0.6f : 0.08f);
                labelled(r, L"\uE74D", g_sureBin ? L"確定清空？" : L"清空");
            }
            else if (code == 3000)
            {
                frame(r, 14, 0xFFFFFF, over ? 0.3f : 0.14f, 1);
                g_brush->SetColor(D2D1::ColorF(ink, over ? 1.0f : 0.7f));
                g_rt->DrawLine({ mid.x - 12, mid.y }, { mid.x + 12, mid.y }, g_brush, 1);
                g_rt->DrawLine({ mid.x, mid.y - 12 }, { mid.x, mid.y + 12 }, g_brush, 1);
            }
            else if (code >= 2000)
            {
                const int i = (code - 2000) / 10, a = (code - 2000) % 10;
                const Note& n = *g_notes[i];
                if (a == 0) // one dot in the note's colour
                {
                    if (over) fillRound(r, 8, 0xFFFFFF, 0.1f);
                    g_brush->SetColor(D2D1::ColorF(NoteAccent(n)));
                    g_rt->FillEllipse(D2D1::Ellipse(mid, 6, 6), g_brush);
                }
                else
                {
                    if (over) fillRound(r, 8, 0xFFFFFF, 0.1f);
                    g_brush->SetColor(D2D1::ColorF(ink));
                    if (a == 4) ShapeIcon(mid.x, mid.y, 1);
                    else if (a == 5 && IsWindowVisible(n.hwnd)) OpenEyeIcon(mid.x, mid.y, 1);
                    else if (a == 5) ShutEyeIcon(mid.x, mid.y, 1);
                    else if (a == 6) PinIcon(mid.x, mid.y, 1, n.pin);
                    else if (a == 7 && !n.picName.empty()) NoPicIcon(mid.x, mid.y, 1); // click: take it off
                    else if (a == 7) Icon(L"\uE91B", r, 13, ink);
                    else TrashIcon(mid.x, mid.y, 1);
                }
            }
            else if (code >= 1000)
            {
                uint8_t color = 0;
                std::wstring title = TrashInfo(code - 1000, color);
                if (over) fillRound(r, 10, 0xFFFFFF, 0.086f);
                PanelText(title, D2D1::RectF(r.left + 12, r.top, r.right - 12, r.bottom), size - 1, ink, over ? 1.0f : 0.45f);
            }
            else if (code >= 100)
            {
                const int i = code - 100;
                if (g_dragging && i == g_held) { held = r; frame(r, 14, 0xFFFFFF, 0.08f, 1); }
                else if (i == g_into && GetTickCount64() - g_intoAt < IntoMs) frame(r, 14, 0xFFFFFF, 0.08f, 1); // on its way in
                else if (flying && (i == g_flyFrom || i == g_flyTo)) slot[i == g_flyTo] = r;
                else
                {
                    DrawCard(*g_notes[i], r, ink, accent, caret);
                    if (g_dragging && g_mouseAt.x >= r.left && g_mouseAt.x < r.right && g_mouseAt.y >= r.top && g_mouseAt.y < r.bottom)
                    {
                        fillRound(r, 14, accent, 0.14f);
                        frame(r, 14, accent, 1, 1.5f);
                    }
                    if (g_near == i && !g_dragging) // ground for the tool row
                        fillRound(D2D1::RectF(r.left + 6, r.bottom - 36, r.right - 6, r.bottom - 4), 10, Mix(back, T().fg, 0.085f), 0.97f);
                }
            }
            else if (code >= 95 || code == 89)
            {
                const int k = code == 89 ? 5 : code - 95;
                const wchar_t* names[6] = { L"不透明度", L"壓暗", L"柔焦", L"便利貼字級", L"工具列大小", L"間距" };
                float from, to;
                SlideTrack(r, from, to);
                PanelText(names[k], D2D1::RectF(r.left, r.top, from, r.bottom), size, ink, 1, DWRITE_TEXT_ALIGNMENT_LEADING);
                fillRound(D2D1::RectF(from, mid.y - 3, to, mid.y + 3), 3, ink, 0.3f);
                float at = from + (to - from) * (*SlideValue(k) - SlideMin(k)) / (SlideMax(k) - SlideMin(k));
                g_brush->SetColor(D2D1::ColorF(accent));
                g_rt->FillEllipse(D2D1::Ellipse({ at, mid.y }, 9, 9), g_brush);
                PanelText(std::to_wstring(*SlideValue(k)), D2D1::RectF(to, r.top, r.right, r.bottom), size, accent, 1,
                    DWRITE_TEXT_ALIGNMENT_TRAILING);
            }
            else if (code == 92) // the same pushpin as on the notes
            {
                const bool on = g_pc.pin != 2;
                if (on || over) fillRound(r, 15, accent, on ? 0.2f : 0.1f);
                g_brush->SetColor(D2D1::ColorF(on ? accent : ink, on || over ? 1.0f : 0.6f));
                PinIcon(mid.x, mid.y, 1.6f, on);
            }
            else if (code == 93)
            {
                if (over) fillRound(r, 15, accent, 0.1f);
                Icon(L"\uE711", r, 19, ink, over ? 1.0f : 0.6f);
            }
            else if (code >= 90)
            {
                bool on = g_tab == (code == 94 ? 2 : code - 90);
                if (over) fillRound(r, 15, accent, 0.1f);
                if (on) marks.push_back({ 9, r, 15 });
                Icon(code == 90 ? L"\uE790" : code == 91 ? L"\uE70B" : L"\uE823", r, 20, on ? accent : ink, on || over ? 1.0f : 0.6f);
            }
            else if (code == 28 || code == 29 || code == 16 || code == 17) // taskbar: strength, picture place and size
            {
                const int k = code == 16 ? 8 : code == 17 ? 9 : code - 22;
                float from, to;
                SlideTrack(r, from, to);
                PanelText(code == 28 ? L"深淺" : code == 16 ? L"圖片縮放" : code == 17 ? L"水平位置" : L"上下位置", D2D1::RectF(r.left, r.top, from, r.bottom), size, ink, 1, DWRITE_TEXT_ALIGNMENT_LEADING);
                fillRound(D2D1::RectF(from, mid.y - 3, to, mid.y + 3), 3, ink, 0.3f);
                const float at = from + (to - from) * (*SlideValue(k) - SlideMin(k)) / (SlideMax(k) - SlideMin(k));
                g_brush->SetColor(D2D1::ColorF(accent));
                g_rt->FillEllipse(D2D1::Ellipse({ at, mid.y }, 9, 9), g_brush);
                PanelText(std::to_wstring(*SlideValue(k)), D2D1::RectF(to, r.top, r.right, r.bottom), size, accent, 1,
                    DWRITE_TEXT_ALIGNMENT_TRAILING);
            }
            else if (code == 14 || code == 15) // taskbar picture
            {
                button(r, false, over);
                labelled(r, code == 14 ? L"\uE8E5" : L"\uE74D", code == 14 ? L"工作列貼圖" : L"移除貼圖");
            }
            else if (code >= 24 && code <= 27) // taskbar look
            {
                const wchar_t* names[4] = { L"原樣", L"透明", L"模糊", L"壓克力" };
                cell(names[code - 24], size - 3, ink, g_barLook == code - 24);
            }
            else if (code == 78) // one switch: the lit half is the current format
            {
                const bool h12 = ToolHour12();
                const float half = (r.left + r.right) / 2;
                const D2D1_RECT_F a = D2D1::RectF(r.left, r.top, half, r.bottom), b = D2D1::RectF(half, r.top, r.right, r.bottom);
                fillRound(r, 12, 0xFFFFFF, over ? 0.09f : 0.06f);
                fillRound(Slid(84, h12 ? a : b, g_scroll), 12, accent, 0.28f);
                PanelText(L"12 小時", a, size - 2, ink, h12 ? 1.0f : 0.5f);
                PanelText(L"24 小時", b, size - 2, ink, h12 ? 0.5f : 1.0f);
            }
            else if (code >= 80) // a tile: a large quiet figure and its name, lit when open
            {
                const int k = code - 80;
                const bool on = ToolOn(k);
                SYSTEMTIME now;
                GetLocalTime(&now);
                wchar_t face[8];
                swprintf_s(face, L"%02d:%02d", now.wHour, now.wMinute);
                const std::wstring alarm = AlarmText();
                const wchar_t* faces[5] = { face, L"25:00", L"05:00", L"00:00", alarm.c_str() };
                const wchar_t* names[5] = { L"時鐘", L"番茄鐘", L"倒數", L"碼錶", L"鬧鐘" };
                fillRound(r, 14, on ? accent : 0xFFFFFF, on ? 0.12f : over ? 0.08f : 0.04f);
                if (on || over) frame(r, 14, accent, on ? 0.9f : 0.35f, 1);
                PanelText(faces[k], D2D1::RectF(r.left, r.top + 16, r.right, r.top + 70), size + 14, on ? accent : ink, on ? 1.0f : 0.4f);
                PanelText(names[k], D2D1::RectF(r.left, r.top + 74, r.right, r.top + 106), size - 1, ink, on ? 1.0f : 0.6f);
            }
            else if (code >= 74) dot(T().accent[code - 74], 8, g_pc.color == code - 74);
            else if (code == 70)
            {
                if (g_sure) fillRound(r, 10, accent, 0.25f);
                labelled(r, L"\uE72C", g_sure ? L"再按一次" : L"恢復預設");
                if (!g_sure && !over) fillRound(r, 10, back, 0.35f); // keep it quiet
            }
            else if (code >= 64)
            {
                const wchar_t* names[4] = { L"小", L"中", L"大", L"特大" };
                cell(names[code - 64], size - 3, ink, g_pc.size == code - 64); // one size: the words tell them apart
            }
            else if (code == 53 || code == 54)
            {
                button(r, false, over);
                labelled(r, code == 53 ? L"\uE8E5" : L"\uE7F4", code == 53 ? L"選圖片" : L"用桌布");
            }
            else if (code >= 50)
            {
                const wchar_t* glyphs[3] = { L"\uEA3B", L"\uE81E", L"\uE91B" };
                const wchar_t* names[3] = { L"不模糊", L"模糊", L"圖片背景" };
                const int mode[3] = { 1, 0, 2 };
                button(r, g_mode == mode[code - 50], over, 5);
                labelled(r, glyphs[code - 50], names[code - 50]);
            }
            else if (code == 49) { button(r, false, over); labelled(r, L"\uE8D2", L"加字型"); }
            else if (code >= 30)
            {
                int font = code - 31;
                button(r, g_look.font == font || (font < 0 && g_look.font < 0), over);
                if (font < 0) PanelText(L"系統預設", r, size, ink, 1, DWRITE_TEXT_ALIGNMENT_CENTER, L"Microsoft JhengHei UI");
                else PanelText(g_labels[font], r, size, ink, 1, DWRITE_TEXT_ALIGNMENT_CENTER, g_families[font].c_str(), g_fonts);
            }
            else if (code >= 20)
            {
                const wchar_t* names[4] = { L"明亮", L"柔和", L"低調", L"霧灰" };
                const float keep[4] = { 1.0f, 0.84f, 0.70f, 0.52f };
                cell(names[code - 20], size - 3, Mix(T().bg, T().fg, keep[code - 20]), g_look.tone == code - 20);
            }
            else if (code >= 10)
            {
                const int c = code - 10;
                bool on = (g_folderSel || g_toolColor == c) // the cards in view; unfiled ones go with the tools
                    && std::any_of(g_notes.begin(), g_notes.end(), [](auto& n) { return n->folder == g_folderSel; })
                    && std::all_of(g_notes.begin(), g_notes.end(), [&](auto& n)
                        { return n->folder != g_folderSel || n->color == c; });
                dot(T().accent[c], 8, on);
            }
            else
            {
                fillRound(r, 10, Mix(0, Themes[code].bg, 0.8f), 0.65f);
                frame(r, 10, 0xFFFFFF, 0.05f);
                if (g_look.theme == code) marks.push_back({ 0, r, 10 });
                if (over || g_look.theme == code) PanelText(Themes[code].name, r, size, Themes[code].accent[1]);
            }
            if (side) g_rt->PushAxisAlignedClip(view, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        }
        for (auto& m : marks)
        {
            const bool fixed = m.key == 9; // the side bar: outside the content clip, never scrolls
            const D2D1_RECT_F at = Slid(m.key, m.r, fixed ? 0 : g_scroll);
            if (fixed) g_rt->PopAxisAlignedClip();
            fillRound(at, m.radius, accent, m.key == 1 || m.key == 7 ? 0.0f : 0.12f);
            frame(at, m.radius, accent, 1, 1.5f);
            if (fixed) g_rt->PushAxisAlignedClip(view, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        }
        if (flying) // as the countdown presets: one drops in from the hand, the other ducks across
        {
            const float t = std::min(1.0f, (GetTickCount64() - g_flyAt) / 420.0f);
            const float e = t < 0.5f ? 4 * t * t * t : 1 - std::pow(2 - 2 * t, 3.0f) / 2;
            const float swing = std::sin((t < 0.5f ? t * 2 : 2 - t * 2) * 1.5707963f);
            const D2D1_MATRIX_3X2_F plain = D2D1::Matrix3x2F::Scale(scale, scale);
            auto fly = [&](int i, D2D1_POINT_2F from, D2D1_RECT_F to, float zoom, float angle)
            {
                const float l = from.x + (to.left - from.x) * e, top = from.y + (to.top - from.y) * e;
                const D2D1_RECT_F r = D2D1::RectF(l, top, l + to.right - to.left, top + to.bottom - to.top);
                const D2D1_POINT_2F c{ (r.left + r.right) / 2, (r.top + r.bottom) / 2 };
                g_rt->SetTransform(D2D1::Matrix3x2F::Scale(zoom, zoom, c) * D2D1::Matrix3x2F::Rotation(angle, c)
                    * D2D1::Matrix3x2F::Scale(scale, scale));
                fillRound(r, 14, back, 1);
                DrawCard(*g_notes[i], r, ink, accent, caret);
                g_rt->SetTransform(plain);
            };
            fly(g_flyFrom, { slot[1].left, slot[1].top }, slot[0], 1 - 0.1f * swing, 3 * swing);
            fly(g_flyTo, g_flyDrop, slot[1], 1.04f - 0.04f * e + 0.05f * swing, 2 * (1 - e) - swing);
        }
        if (g_dragging && g_held >= 0 && g_held < static_cast<int>(g_notes.size())) // lifted, with a soft shadow
        {
            float cw = held.right - held.left, ch = held.bottom - held.top;
            D2D1_RECT_F r = D2D1::RectF(g_mouseAt.x - cw / 2, g_mouseAt.y - ch / 2, g_mouseAt.x + cw / 2, g_mouseAt.y + ch / 2);
            const D2D1_POINT_2F c{ g_mouseAt.x, g_mouseAt.y };
            const float zoom = LiftZoom();
            const D2D1_MATRIX_3X2_F plain = D2D1::Matrix3x2F::Scale(scale, scale);
            g_rt->SetTransform(D2D1::Matrix3x2F::Scale(zoom, zoom, c) * D2D1::Matrix3x2F::Rotation(2, c)
                * D2D1::Matrix3x2F::Scale(scale, scale)); // the shadow shrinks with it
            for (int s = 1; s <= 5; s++)
                fillRound(D2D1::RectF(r.left - s * 2, r.top - s * 2 + 8, r.right + s * 2, r.bottom + s * 2 + 8), 14 + s * 2.f, 0, 0.07f);
            fillRound(r, 14, back, 1);
            DrawCard(*g_notes[g_held], r, ink, accent, caret);
            g_rt->SetTransform(plain);
        }
        if (g_into >= 0 && g_into < static_cast<int>(g_notes.size()) && GetTickCount64() - g_intoAt < IntoMs) // into the folder
            for (auto& [chip, code] : p.items)
            {
                if (code != g_intoCode) continue;
                const float t = std::min(1.0f, (GetTickCount64() - g_intoAt) / static_cast<float>(IntoMs));
                const float e = t * t * (3 - 2 * t);
                const D2D1_POINT_2F c{ g_intoFrom.x + ((chip.left + chip.right) / 2 - g_intoFrom.x) * e,
                    g_intoFrom.y + ((chip.top + chip.bottom) / 2 - g_intoFrom.y) * e - 26 * std::sin(3.14159f * t) };
                const float zoom = g_intoZoom * (1 - 0.92f * e);
                const D2D1_RECT_F r = D2D1::RectF(c.x - g_intoSize.x / 2, c.y - g_intoSize.y / 2,
                    c.x + g_intoSize.x / 2, c.y + g_intoSize.y / 2);
                g_rt->SetTransform(D2D1::Matrix3x2F::Scale(zoom, zoom, c) * D2D1::Matrix3x2F::Rotation(2 - 14 * e, c)
                    * D2D1::Matrix3x2F::Scale(scale, scale));
                fillRound(r, 14, back, 1);
                DrawCard(*g_notes[g_into], r, ink, accent, caret);
                g_rt->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale));
                break;
            }
        g_rt->PopAxisAlignedClip();
        if (p.height > g_viewH) // thin scroll bar
        {
            float len = g_viewH * g_viewH / p.height;
            float at = std::clamp(g_scroll / p.height * g_viewH, 0.0f, g_viewH - len);
            fillRound(D2D1::RectF(PanelW - 10, 14, PanelW - 5, g_viewH - 14), 2.5f, ink, 0.05f);
            const float top = 14 + at / g_viewH * (g_viewH - 28), tall = len / g_viewH * (g_viewH - 28);
            fillRound(D2D1::RectF(PanelW - 10, top, PanelW - 5, top + tall), 2.5f, accent, 0.65f);
            fillRound(D2D1::RectF(PanelW - 9, top + 3, PanelW - 8, top + tall - 3), 0.5f, 0xFFFFFF, 0.3f);
        }
        g_rt->SetTransform(D2D1::Matrix3x2F::Identity());
        g_rt->EndDraw();
    }, nullptr, 1 - (1 - glass) * 0.73f);
    if (g_twBusy) SetTimer(g_panel, GlideTimer, 15, nullptr);

    if (!caret.on) return;
    if (HIMC imc = ImmGetContext(g_panel)) // candidate list under the caret
    {
        POINT at{ static_cast<LONG>(caret.x * panelScale), static_cast<LONG>(caret.y * panelScale) };
        RECT line{ at.x, at.y, at.x + 2, static_cast<LONG>((caret.y + caret.h) * panelScale) };
        COMPOSITIONFORM comp{ CFS_POINT, at, {} };
        ImmSetCompositionWindow(imc, &comp);
        CANDIDATEFORM cand{ 0, CFS_EXCLUDE, { at.x, line.bottom }, line };
        ImmSetCandidateWindow(imc, &cand);
        ImmReleaseContext(g_panel, imc);
    }
}

