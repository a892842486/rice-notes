// inside BeginDraw; coordinates in physical pixels
static void DrawBar(const Note& n, int w, float scale)
{
    float left = w - 112 * scale, cy = 14 * scale, s = scale;
    const int count = n.pic.px.empty() ? 2 : 3; // entries in the ... menu
    const float corner = 14 * GetDpiForWindow(n.hwnd) / 96.0f; // the window's own round corner
    g_brush->SetColor(D2D1::ColorF(Mix(T().bg, T().fg, 0.06f), 0.96f));
    const float right = static_cast<float>(w);
    FillCorners(D2D1::RectF(left, 0, right, 28 * s), 0, corner, 0, 9 * s);
    if (n.more) MenuCard(right - count * 28 * s, right - 1 * s, s);
    g_brush->SetColor(D2D1::ColorF(T().fg, 0.14f));
    for (int i = 0; i < 4; i++)
        if (n.hot == BarTop[i]) FillCorners(D2D1::RectF(left + i * 28 * s, 0, left + (i + 1) * 28 * s, 28 * s),
            0, i == 3 ? corner : 0, 0, i == 0 ? 9 * s : 0);
    for (int i = 3 - count; n.more && i < 3; i++)
        if (n.hot == BarMenu[i]) MenuCell(right - (3 - i) * 28 * s, s, T().fg, 0.14f);
    g_brush->SetColor(D2D1::ColorF(Ink()));
    float x = left + 14 * s; // plus
    Stroke(x, cy, s, -5, 0, 5, 0);
    Stroke(x, cy, s, 0, -5, 0, 5);
    PinIcon(x + 28 * s, cy, s, n.pin);
    for (int i = -1; i <= 1; i++) g_rt->FillEllipse(D2D1::Ellipse({ x + (56 + i * 5) * s, cy }, 1.5f * s, 1.5f * s), g_brush);
    Stroke(x + 84 * s, cy, s, -5, 0, 5, 0); // minus: put away, not delete
    if (g_plusWnd == n.hwnd) DrawPlusMenu(left, s, n.hot);
    if (!n.more) return;
    const float my = 42 * s;
    TrashIcon(right - 14 * s, my, s);
    if (count == 3) NoPicIcon(right - 70 * s, my, s);
    g_brush->SetColor(D2D1::ColorF(NoteAccent(n)));
    g_rt->FillEllipse(D2D1::Ellipse({ right - 42 * s, my }, 6 * s, 6 * s), g_brush);
    g_brush->SetColor(D2D1::ColorF(Ink()));
}

// soft rounded highlight for selected text: one per line (bold and other runs arrive as separate boxes)
static void FillSelection(const std::vector<DWRITE_HIT_TEST_METRICS>& boxes, UINT32 count, float radius)
{
    for (UINT32 i = 0; i < count;)
    {
        float l = boxes[i].left, r = l + boxes[i].width;
        const float t = boxes[i].top, h = boxes[i].height;
        for (i++; i < count && std::abs(boxes[i].top - t) < h / 2; i++)
        {
            l = std::min(l, boxes[i].left);
            r = std::max(r, boxes[i].left + boxes[i].width);
        }
        if (r - l >= 1) g_rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(l, t + 1, r, t + h - 1), radius, radius), g_brush);
    }
}

// a soft rounded caret in the accent colour, gently fading in and out. Used by every text box;
// the window repaints itself on WM_APP + 10
static bool g_caretDim = false;
constexpr UINT_PTR CaretTimer = 11;
static void CALLBACK CaretBlink(HWND hwnd, UINT, UINT_PTR id, DWORD)
{
    if (GetFocus() != hwnd) { KillTimer(hwnd, id); g_caretDim = false; return; }
    g_caretDim = !g_caretDim;
    SendMessageW(hwnd, WM_APP + 10, 0, 0);
}
static void DrawCaret(HWND hwnd, float x, float y, float line, float s, uint32_t color)
{
    SetTimer(hwnd, CaretTimer, 560, CaretBlink);
    const float inset = line * 0.14f;
    g_brush->SetColor(D2D1::ColorF(color, g_caretDim ? 0.25f : 1.0f));
    g_rt->FillRoundedRectangle(D2D1::RoundedRect(
        D2D1::RectF(x - 0.2f * s, y + inset, x + 1.9f * s, y + line - inset), s, s), g_brush);
    g_brush->SetColor(D2D1::ColorF(Ink()));
}
static bool CaretWake(UINT msg) // any typing or clicking shows it solid again
{
    return msg == WM_CHAR || msg == WM_KEYDOWN || msg == WM_LBUTTONDOWN || msg == WM_NCLBUTTONDOWN
        || msg == WM_IME_COMPOSITION || msg == WM_SETFOCUS;
}

// the style in force at the caret, or shared by the whole selection
static int StyleNow(const Note& n)
{
    const size_t from = std::min(n.anchor, n.caret), to = std::max(n.anchor, n.caret);
    if (from != to)
    {
        int all = 15;
        for (size_t i = from; i < to && i < n.style.size(); i++) all &= n.style[i];
        return all;
    }
    if (n.pen >= 0) return n.pen;
    return n.caret > 0 && n.caret <= n.style.size() && n.text[n.caret - 1] != L'\n' ? n.style[n.caret - 1] : 0;
}

// the bottom twin of the toolbar: bold, italic, underline, strike, list, to-do
static void DrawFormatBar(const Note& n, int w, int h, float scale)
{
    const float s = scale, left = (w - 168 * s) / 2, top = h - 34 * s, cy = top + 14 * s;
    g_brush->SetColor(D2D1::ColorF(Mix(T().bg, T().fg, 0.06f), 0.96f));
    FillCorners(D2D1::RectF(left, top, left + 168 * s, top + 28 * s), 9 * s, 9 * s, 9 * s, 9 * s);
    const int style = StyleNow(n);
    const size_t ls = LineStart(n.text, n.caret);
    const bool todo = IsTodo(n.text, ls), list = !todo && MarkerLength(n.text, ls) > 0;
    for (int i = 0; i < 6; i++)
    {
        const bool on = i < 4 ? (style & (1 << i)) != 0 : i == 4 ? list : todo;
        if (!on && n.hot != 40 + i) continue;
        g_brush->SetColor(D2D1::ColorF(T().fg, n.hot == 40 + i ? 0.14f : 0.09f));
        const float l = left + i * 28 * s;
        FillCorners(D2D1::RectF(l, top, l + 28 * s, top + 28 * s),
            i == 0 ? 9 * s : 0, i == 5 ? 9 * s : 0, i == 5 ? 9 * s : 0, i == 0 ? 9 * s : 0);
    }
    g_brush->SetColor(D2D1::ColorF(Ink()));
    float x = left + 14 * s;
    auto line = [&](float x1, float y1, float x2, float y2) { Stroke(x, cy, s, x1, y1, x2, y2); };
    // B
    line(-3, -6, -3, 6); line(-3, -6, 1.5f, -6); line(1.5f, -6, 3, -4.5f); line(3, -4.5f, 3, -1.5f);
    line(3, -1.5f, 1.5f, 0); line(-3, 0, 2, 0); line(2, 0, 4, 1.8f); line(4, 1.8f, 4, 4.2f);
    line(4, 4.2f, 2, 6); line(2, 6, -3, 6);
    x += 28 * s; // I
    line(-1, -6, 4, -6); line(-4, 6, 1, 6); line(1.5f, -6, -1.5f, 6);
    x += 28 * s; // U
    line(-4, -6, -4, 0); line(-4, 0, -2, 3); line(-2, 3, 2, 3); line(2, 3, 4, 0); line(4, 0, 4, -6);
    line(-5, 6.5f, 5, 6.5f);
    x += 28 * s; // S struck through
    line(4, -4, 2, -6); line(2, -6, -2, -6); line(-2, -6, -4, -3.5f); line(-4, -3.5f, 4, 3.5f);
    line(4, 3.5f, 2, 6); line(2, 6, -2, 6); line(-2, 6, -4, 4); line(-6, 0, 6, 0);
    x += 28 * s; // list
    for (float dy : { -3.5f, 3.5f })
    {
        g_rt->FillEllipse(D2D1::Ellipse({ x - 4.5f * s, cy + dy * s }, 1.4f * s, 1.4f * s), g_brush);
        line(-1, dy, 6, dy);
    }
    x += 28 * s; // to-do
    g_rt->DrawRectangle(D2D1::RectF(x - 5 * s, cy - 5 * s, x + 5 * s, cy + 5 * s), g_brush, 1.3f * s);
    line(-2.5f, 0, -0.5f, 2); line(-0.5f, 2, 3, -2.5f);
}

// text + caret, also tells the IME where to put its candidate list
static void DrawNoteText(Note& n, HDC dc, int w, int h, float scale)
{
    std::wstring shown = n.text;
    shown.insert(n.caret, n.comp);
    float pad = 18 * scale;
    auto st = n.style;
    st.insert(st.begin() + n.caret, n.comp.size(), 0);
    IDWriteTextLayout* layout = MakeLayout(shown, st, w, h, scale);
    if (!layout) return;
    for (size_t ls = 0; ls < shown.size(); ) // strike through finished to-dos
    {
        size_t end = std::min(shown.find(L'\n', ls), shown.size());
        if (shown.compare(ls, 2, Done) == 0)
            layout->SetStrikethrough(TRUE, { static_cast<UINT32>(ls + 2), static_cast<UINT32>(end - ls - 2) });
        ls = end + 1;
    }
    if (!n.comp.empty())
        layout->SetUnderline(TRUE, { static_cast<UINT32>(n.caret), static_cast<UINT32>(n.comp.size()) });

    float cx = 0, cy = 0;
    DWRITE_HIT_TEST_METRICS m{};
    layout->HitTestTextPosition(static_cast<UINT32>(n.caret + n.compCaret), FALSE, &cx, &cy, &m);
    const float top = TopPad * scale, bottom = BottomPad * scale;
    float view = h - top - bottom;
    if (n.follow) n.gliding = false; // typing wins over a glide
    if (n.follow && cy < n.scroll) n.scroll = cy;
    if (n.follow && cy + m.height > n.scroll + view) n.scroll = cy + m.height - view;
    n.follow = false;
    DWRITE_TEXT_METRICS all{};
    layout->GetMetrics(&all);
    n.most = std::max(0.0f, all.height - view);
    n.scrollTo = std::clamp(n.scrollTo, 0.0f, n.most);
    if (!n.gliding)
    {
        n.scroll = std::clamp(n.scroll, 0.0f, n.most);
        n.scrollTo = n.scroll;
        n.scrollV = 0;
    }
    cx += pad;
    cy += top - n.scroll;
    bool focused = GetFocus() == n.hwnd;

    RECT rc{ 0, 0, w, h };
    g_rt->BindDC(dc, &rc);
    g_rt->BeginDraw();
    g_brush->SetColor(D2D1::ColorF(Ink()));
    g_rt->PushAxisAlignedClip(D2D1::RectF(pad, top, w - pad + 2 * scale, h - bottom),
        D2D1_ANTIALIAS_MODE_ALIASED);
    if (focused && n.anchor != n.caret && n.comp.empty()) // selection highlight
    {
        UINT32 from = static_cast<UINT32>(std::min(n.anchor, n.caret));
        UINT32 len = static_cast<UINT32>(std::max(n.anchor, n.caret)) - from, count = 0;
        layout->HitTestTextRange(from, len, pad, top - n.scroll, nullptr, 0, &count);
        std::vector<DWRITE_HIT_TEST_METRICS> boxes(count);
        if (count && SUCCEEDED(layout->HitTestTextRange(from, len, pad, top - n.scroll, boxes.data(), count, &count)))
        {
            g_brush->SetOpacity(0.25f);
            FillSelection(boxes, count, 5 * scale);
            g_brush->SetOpacity(1.0f);
        }
    }
    g_rt->DrawTextLayout(D2D1::Point2F(pad, top - n.scroll), layout, g_brush);
    if (focused) DrawCaret(n.hwnd, cx, cy, m.height, scale, NoteAccent(n));
    g_rt->PopAxisAlignedClip();
    if (n.most > 0 && (n.gliding || n.bar)) // thin scroll bar, as in the settings panel
    {
        auto pill = [&](float l, float t, float r, float b, uint32_t color, float alpha)
        {
            g_brush->SetColor(D2D1::ColorF(color, alpha));
            g_rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(l, t, r, b), (r - l) / 2, (r - l) / 2), g_brush);
        };
        const float from = top + 4 * scale, track = h - bottom - 4 * scale - from;
        const float len = std::max(16 * scale, track * view / (view + n.most));
        const float at = from + std::clamp(n.scroll / n.most, 0.0f, 1.0f) * (track - len);
        pill(w - 9 * scale, from, w - 4 * scale, from + track, Ink(), 0.05f);
        pill(w - 9 * scale, at, w - 4 * scale, at + len, NoteAccent(n), 0.65f);
        pill(w - 8 * scale, at + 3 * scale, w - 7 * scale, at + len - 3 * scale, 0xFFFFFF, 0.3f);
    }
    if (n.bar || g_peek) DrawBar(n, w, scale * BarZoom(w / scale));
    if (n.bar && n.low) DrawFormatBar(n, w, h, scale * BarZoom(w / scale));
    g_rt->EndDraw();
    layout->Release();

    if (!focused) return;
    if (HIMC imc = ImmGetContext(n.hwnd))
    {
        POINT at{ static_cast<LONG>(cx), static_cast<LONG>(cy) };
        COMPOSITIONFORM comp{ CFS_POINT, at, {} };
        ImmSetCompositionWindow(imc, &comp);
        RECT line{ at.x, at.y, at.x + 2, static_cast<LONG>(cy + m.height) };
        CANDIDATEFORM cand{ 0, CFS_EXCLUDE, { at.x, line.bottom }, line };
        ImmSetCandidateWindow(imc, &cand);
        ImmReleaseContext(n.hwnd, imc);
    }
}

static BYTE g_alpha = 255; // whole-window fade, used by the size animation
static const HWND* g_fadeOnly = nullptr; // set: only this window fades, the others stay solid

// a small "brightness 60%" label that shows while adjusting and leaves after a second
static HWND g_hud = nullptr;
static std::wstring g_hudText;
static std::function<void()> g_hudRepaint;
constexpr UINT_PTR HudTimer = 9;

static void CALLBACK HudDone(HWND hwnd, UINT, UINT_PTR id, DWORD)
{
    KillTimer(hwnd, id);
    if (g_hud != hwnd) return;
    g_hud = nullptr;
    if (g_hudRepaint) g_hudRepaint();
}

// Alt+wheel: brightness; with Ctrl too: blur. The caller repaints afterwards
static void AltWheel(HWND shown, Picture& pic, int delta, bool blur, std::function<void()> repaint)
{
    if (blur)
    {
        pic.blur = std::clamp(pic.blur + (delta > 0 ? 1.0f : -1.0f), 0.0f, 10.0f);
        Soften(pic);
        g_hudText = L"模糊 " + std::to_wstring(std::lround(pic.blur * 10)) + L"%";
    }
    else
    {
        Brighten(pic, delta);
        g_hudText = L"亮度 " + std::to_wstring(std::lround((1 - pic.dim) * 100)) + L"%";
    }
    if (g_hud && g_hud != shown && IsWindow(g_hud)) // take the label off the other window
    {
        KillTimer(g_hud, HudTimer);
        g_hud = nullptr;
        if (g_hudRepaint) g_hudRepaint();
    }
    g_hud = shown;
    g_hudRepaint = std::move(repaint);
    SetTimer(shown, HudTimer, 1000, HudDone);
}

static void DrawHud(HDC dc, int w, int h, float scale)
{
    IDWriteTextLayout* text = nullptr;
    const float bw = 96 * scale, bh = 26 * scale, x = (w - bw) / 2, y = h - bh - 10 * scale;
    g_dwrite->CreateTextLayout(g_hudText.c_str(), static_cast<UINT32>(g_hudText.size()), g_format, bw, bh, &text);
    if (!text) return;
    const DWRITE_TEXT_RANGE all{ 0, static_cast<UINT32>(g_hudText.size()) };
    text->SetFontSize(13 * scale, all);
    text->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    text->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    RECT rc{ 0, 0, w, h };
    g_rt->BindDC(dc, &rc);
    g_rt->BeginDraw();
    g_brush->SetColor(D2D1::ColorF(T().bg, 0.92f));
    g_rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x, y, x + bw, y + bh), bh / 2, bh / 2), g_brush);
    g_brush->SetColor(D2D1::ColorF(Ink()));
    g_rt->DrawTextLayout(D2D1::Point2F(x, y), text, g_brush);
    g_rt->EndDraw();
    text->Release();
}

// draw tint + soft border with smooth round corners, then the content
template <class F> static void Present(HWND hwnd, uint32_t bg, uint32_t border_color, F content, const Picture* own = nullptr,
    float solid = -1) // >= 0: a plain cover of bg at this alpha (the settings panel)
{
    RECT win;
    GetWindowRect(hwnd, &win);
    int w = win.right - win.left, h = win.bottom - win.top;
    UINT dpi = GetDpiForWindow(hwnd);

    BITMAPINFO bi{};
    bi.bmiHeader = { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB };
    void* bits = nullptr;
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (bmp)
    {
        HGDIOBJ old = SelectObject(mem, bmp);
        float scale = dpi / 96.0f, radius = (solid >= 0 ? 18 : 14) * scale, border = 1.5f * scale;
        const float fillA = solid >= 0 ? solid : Depth(); // darkness of the cover
        const float shade = solid >= 0 ? 1.0f : Shade(), tint = g_bg.opacity[g_mode] / 100.0f;
        const bool picture = solid < 0 && (own || (g_mode == 2 && !g_picture.px.empty()));
        MONITORINFO mon{ sizeof(mon) };
        GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mon);
        const float fill[3] = { float(bg & 255) * shade, float(bg >> 8 & 255) * shade, float(bg >> 16 & 255) * shade };
        const float edge[3] = { float(border_color & 255), float(border_color >> 8 & 255), float(border_color >> 16 & 255) };
        DWORD* px = static_cast<DWORD*>(bits);
        // the plain middle is one colour: fill it straight, so animations stay smooth
        const int m = static_cast<int>(radius) + 2, rim = static_cast<int>(border) + 2;
        auto plain = [&](int i) { return static_cast<DWORD>(fill[i] * fillA + 0.5f); };
        const DWORD core = static_cast<DWORD>(fillA * 255 + 0.5f) << 24 | plain(2) << 16 | plain(1) << 8 | plain(0);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
            {
                if (!picture && x == m && y >= rim && y < h - rim && w > m * 2)
                {
                    std::fill(px + y * w + m, px + y * w + w - m, core);
                    x = w - m - 1;
                    continue;
                }
                float qx = std::fabs(x + 0.5f - w / 2.0f) - (w / 2.0f - radius);
                float qy = std::fabs(y + 0.5f - h / 2.0f) - (h / 2.0f - radius);
                float d = std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f))
                        + std::min(std::max(qx, qy), 0.0f) - radius;
                float cover = std::clamp(0.5f - d, 0.0f, 1.0f);
                float inner = std::clamp(0.5f - (d + border), 0.0f, 1.0f);
                float in = inner * fillA, out = cover - inner;
                float c[3] = { fill[0], fill[1], fill[2] };
                if (picture) // opaque: the picture, dimmed toward the theme colour
                {
                    DWORD p = PictureAt(own ? *own : g_picture, win.left + x, win.top + y, own ? win : mon.rcMonitor);
                    const float toward = own ? own->dim : tint, keep = own ? 1.0f : 1 - g_bg.dim[g_mode] / 100.0f;
                    for (int k = 0; k < 3; k++)
                    {
                        float from = float(p >> (k * 8) & 255);
                        c[k] = (from + (float(bg >> (k * 8) & 255) - from) * toward) * keep;
                    }
                    in = inner;
                }
                auto mix = [&](int i) { return static_cast<DWORD>(c[i] * in + edge[i] * out + 0.5f); };
                DWORD a = static_cast<DWORD>((in + out) * 255 + 0.5f);
                px[y * w + x] = a << 24 | mix(2) << 16 | mix(1) << 8 | mix(0); // premultiplied
            }
        GdiFlush();
        content(mem, w, h, scale);
        if (hwnd == g_hud) DrawHud(mem, w, h, scale);

        SIZE size{ w, h };
        POINT zero{ 0, 0 };
        const BYTE alpha = g_fadeOnly && *g_fadeOnly != hwnd ? 255 : g_alpha;
        BLENDFUNCTION blend{ AC_SRC_OVER, 0, alpha, AC_SRC_ALPHA };
        UpdateLayeredWindow(hwnd, screen, nullptr, &size, mem, &zero, 0, &blend, ULW_ALPHA);
        SelectObject(mem, old);
        DeleteObject(bmp);
    }
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
}

static void Paint(Note& n)
{
    Present(n.hwnd, T().bg, Mix(T().bg, NoteAccent(n), 0.55f),
        [&](HDC dc, int w, int h, float scale) { DrawNoteText(n, dc, w, h, scale); },
        n.pic.px.empty() ? nullptr : &n.pic);
}

