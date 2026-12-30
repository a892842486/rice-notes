// icons shared by the toolbar and the settings cards; they use the brush's current colour
static void Stroke(float x, float y, float s, float x1, float y1, float x2, float y2)
{
    g_rt->DrawLine({ x + x1 * s, y + y1 * s }, { x + x2 * s, y + y2 * s }, g_brush, 1.3f * s);
}
static void ShapeIcon(float x, float y, float s)
{
    g_rt->DrawRectangle(D2D1::RectF(x - 6 * s, y - 5 * s, x + 6 * s, y + 5 * s), g_brush, 1.3f * s);
}
static void PinIcon(float x, float y, float s, bool on)
{
    D2D1_MATRIX_3X2_F base;
    g_rt->GetTransform(&base);
    g_rt->SetTransform(D2D1::Matrix3x2F::Rotation(45, { x, y }) * *D2D1::Matrix3x2F::ReinterpretBaseType(&base));
    const D2D1_RECT_F head = D2D1::RectF(x - 2.5f * s, y - 6 * s, x + 2.5f * s, y);
    if (on) g_rt->FillRectangle(head, g_brush);
    g_rt->DrawRectangle(head, g_brush, 1.3f * s);
    Stroke(x, y, s, -3.8f, -6, 3.8f, -6);
    Stroke(x, y, s, -5, 0, 5, 0);
    Stroke(x, y, s, 0, 0, 0, 6.5f);
    g_rt->SetTransform(base);
}
static void TrashIcon(float x, float y, float s)
{
    Stroke(x, y, s, -6, -4, 6, -4);
    Stroke(x, y, s, -2, -6, 2, -6);
    g_rt->DrawRectangle(D2D1::RectF(x - 4 * s, y - 2 * s, x + 4 * s, y + 6 * s), g_brush, 1.3f * s);
}
static void NoPicIcon(float x, float y, float s) // a picture, struck through
{
    g_rt->DrawRectangle(D2D1::RectF(x - 6 * s, y - 5 * s, x + 6 * s, y + 5 * s), g_brush, 1.3f * s);
    Stroke(x, y, s, -4, 3, -1, 0);
    Stroke(x, y, s, -1, 0, 2, 3);
    Stroke(x, y, s, -7, 7, 7, -7);
}
static void ShutEyeIcon(float x, float y, float s)
{
    Stroke(x, y, s, -6, -2, -3, 0.8f);
    Stroke(x, y, s, -3, 0.8f, 0, 1.6f);
    Stroke(x, y, s, 0, 1.6f, 3, 0.8f);
    Stroke(x, y, s, 3, 0.8f, 6, -2);
    Stroke(x, y, s, -3.5f, 0.6f, -5, 3.5f);
    Stroke(x, y, s, 0, 1.6f, 0, 4.8f);
    Stroke(x, y, s, 3.5f, 0.6f, 5, 3.5f);
}

static void OpenEyeIcon(float x, float y, float s) // the shut eye's partner: same strokes, lashes up
{
    const float lid[5][2] = { { -6, 0 }, { -3, -2.6f }, { 0, -3.4f }, { 3, -2.6f }, { 6, 0 } };
    for (int i = 0; i < 4; i++)
    {
        Stroke(x, y, s, lid[i][0], lid[i][1], lid[i + 1][0], lid[i + 1][1]);
        Stroke(x, y, s, lid[i][0], -lid[i][1], lid[i + 1][0], -lid[i + 1][1]);
    }
    g_rt->FillEllipse(D2D1::Ellipse({ x, y }, 1.7f * s, 1.7f * s), g_brush);
    Stroke(x, y, s, -3.5f, -2.4f, -5, -5.2f);
    Stroke(x, y, s, 0, -3.4f, 0, -6.4f);
    Stroke(x, y, s, 3.5f, -2.4f, 5, -5.2f);
}

// hover toolbar, top right: new, pin, more, hide; "more" drops colour, size, trash below
// codes: -2 away, 0 new, 1 colour, 2 size, 3 pin, 4 trash, 5 hide, 6 more, 7 remove picture
static const int BarTop[4] = { 0, 3, 6, 5 }, BarMenu[3] = { 7, 1, 4 }; // 7 only with a picture
static HWND g_plusWnd = nullptr; // the window whose + menu is open
// its codes: 50 note, 51 stopwatch, 52 countdown, 53 clock, 54 pomodoro, 55 alarm

static int g_plusOn = 0; // bit k set: the tool behind code 50 + k is open
// left to right: note, clock, stopwatch, countdown, alarm, pomodoro
static const int PlusSlot[7] = { 0, 2, 3, 1, 6, 4, 5 }; // where code 50 + k sits
static const int PlusAt[7] = { 0, 3, 1, 2, 5, 6, 4 };   // which k sits in each place
static int g_plusRun = 0; // bit k set: it is counting (or the alarm is armed): its icon moves

// turn what is drawn next about (x, y); put the returned transform back afterwards
static D2D1_MATRIX_3X2_F Tilt(float degrees, float x, float y)
{
    D2D1_MATRIX_3X2_F base;
    g_rt->GetTransform(&base);
    g_rt->SetTransform(D2D1::Matrix3x2F::Rotation(degrees, { x, y }) * *D2D1::Matrix3x2F::ReinterpretBaseType(&base));
    return base;
}

static void FillCorners(D2D1_RECT_F r, float tl, float tr, float br, float bl); // below
// one floating, rounded menu row; cells are 28 wide from its left edge
static void MenuCard(float left, float right, float s)
{
    g_brush->SetColor(D2D1::ColorF(Mix(T().bg, T().fg, 0.06f), 0.96f));
    g_rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(left, 30 * s, right, 56 * s), 10 * s, 10 * s), g_brush);
}
static void MenuCell(float left, float s, uint32_t color, float alpha)
{
    g_brush->SetColor(D2D1::ColorF(color, alpha));
    g_rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(left + 2 * s, 32 * s, left + 26 * s, 54 * s),
        7 * s, 7 * s), g_brush);
}
static void DrawPlusMenu(float barLeft, float s, int hot)
{
    const float left = barLeft + (112 - 196) * s; // seven icons, flush with the right edge
    MenuCard(left, left + 195 * s, s);
    for (int k = 1; k < 7; k++) // open ones are quietly tinted
        if (g_plusOn >> k & 1) MenuCell(left + PlusSlot[k] * 28 * s, s, T().accent[1], 0.18f);
    if (hot >= 50 && hot <= 56) MenuCell(left + PlusSlot[hot - 50] * 28 * s, s, T().fg, 0.14f);
    g_brush->SetColor(D2D1::ColorF(Ink()));
    const float y = 42 * s;
    ShapeIcon(left + 14 * s, y, s); // note
    const ULONGLONG now = GetTickCount64();
    auto busy = [](int k) { return (g_plusRun >> k & 1) != 0; };
    const float rest[4] = { 6, 12, 8, 10 }; // music: four bars, hopping in turn while sound plays
    for (int b = 0; b < 4; b++)
    {
        const float tall = busy(6) ? 4 + 8 * std::abs(std::sin(now / 210.0f + b * 1.3f)) : rest[b];
        Stroke(left + 154 * s, y, s, -4.5f + 3 * b, 6, -4.5f + 3 * b, 6 - tall);
    }
    float x = left + 70 * s;        // stopwatch: the hand goes round
    g_rt->DrawEllipse(D2D1::Ellipse({ x, y + s }, 5.5f * s, 5.5f * s), g_brush, 1.3f * s);
    Stroke(x, y, s, -2, -7, 2, -7);
    Stroke(x, y, s, 0, -7, 0, -4.5f);
    const float turn = busy(1) ? (now % 1200) / 1200.0f * 6.2832f : 0.7f;
    Stroke(x, y, s, 0, 1, 3.5f * std::sin(turn), 1 - 3.5f * std::cos(turn));
    x = left + 98 * s;              // countdown: the hourglass drains, then turns over
    const float phase = static_cast<float>(now % 2000);
    D2D1_MATRIX_3X2_F upright = Tilt(busy(2) && phase > 1500 ? (phase - 1500) * 0.36f : 0, x, y);
    Stroke(x, y, s, -4.5f, -6, 4.5f, -6);
    Stroke(x, y, s, -4.5f, 6, 4.5f, 6);
    Stroke(x, y, s, -3.5f, -6, 3.5f, 6);
    Stroke(x, y, s, 3.5f, -6, -3.5f, 6);
    if (busy(2) && phase <= 1500)
        g_rt->FillEllipse(D2D1::Ellipse({ x, y + (phase / 1500 * 4.5f) * s }, 1.2f * s, 1.2f * s), g_brush);
    g_rt->SetTransform(upright);
    x = left + 42 * s;              // clock: a plain face
    g_rt->DrawEllipse(D2D1::Ellipse({ x, y }, 6.5f * s, 6.5f * s), g_brush, 1.3f * s);
    Stroke(x, y, s, 0, 0, 0, -4);
    Stroke(x, y, s, 0, 0, 3, 0);
    x = left + 182 * s;             // pomodoro: a red tomato with a green star of leaves
    upright = Tilt(busy(4) ? 11 * std::sin(now / 180.0f) : 0, x, y + 3 * s); // it rocks while timing
    g_brush->SetColor(D2D1::ColorF(0xD9594A));
    g_rt->FillEllipse(D2D1::Ellipse({ x - 1.8f * s, y + 1.2f * s }, 5 * s, 5.4f * s), g_brush);
    g_rt->FillEllipse(D2D1::Ellipse({ x + 1.8f * s, y + 1.2f * s }, 5 * s, 5.4f * s), g_brush);
    g_brush->SetColor(D2D1::ColorF(0xFFFFFF, 0.55f));
    g_rt->FillEllipse(D2D1::Ellipse({ x - 3.4f * s, y }, 1.2f * s, 1.8f * s), g_brush);
    g_brush->SetColor(D2D1::ColorF(0x5F9450));
    const float leaf[5][2] = { { -4.8f, -3.4f }, { -2.6f, -0.8f }, { 0, -0.2f }, { 2.6f, -0.8f }, { 4.8f, -3.4f } };
    for (auto& tip : leaf)
        g_rt->DrawLine({ x, y - 3.8f * s }, { x + tip[0] * s, y + tip[1] * s }, g_brush, 1.8f * s);
    g_rt->DrawLine({ x, y - 3.8f * s }, { x + 1.2f * s, y - 7 * s }, g_brush, 1.6f * s);
    g_brush->SetColor(D2D1::ColorF(Ink()));
    g_rt->SetTransform(upright);
    x = left + 126 * s;             // alarm: a bell, ringing gently while armed
    upright = Tilt(busy(5) ? 16 * std::sin(now / 120.0f) * (now % 1600 < 900 ? 1.0f : 0.0f) : 0, x, y - 6 * s);
    Stroke(x, y, s, -6, 3.5f, 6, 3.5f);
    Stroke(x, y, s, -4.5f, 3.5f, -4, -2);
    Stroke(x, y, s, -4, -2, -2, -4.8f);
    Stroke(x, y, s, -2, -4.8f, 2, -4.8f);
    Stroke(x, y, s, 2, -4.8f, 4, -2);
    Stroke(x, y, s, 4, -2, 4.5f, 3.5f);
    Stroke(x, y, s, 0, -4.8f, 0, -6.8f);
    Stroke(x, y, s, -1.5f, 6, 1.5f, 6);
    g_rt->SetTransform(upright);
}
static int BarHit(HWND hwnd, POINT client)
{
    RECT rc;
    GetClientRect(hwnd, &rc);
    float s = 96.0f / GetDpiForWindow(hwnd), k = BarZoom(rc.right * s);
    s /= k;
    float x = client.x * s, y = client.y * s, w = rc.right * s, h = rc.bottom * s;
    if (y < 0 || x >= w) return -2;
    auto note = reinterpret_cast<const Note*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (note && note->low && y >= h - 34 && y < h - 6 && x >= (w - 168) / 2 && x < (w + 168) / 2) // 40..45
        return 40 + std::min(static_cast<int>((x - (w - 168) / 2) / 28), 5);
    if (y >= 28 && y < 56 && g_plusWnd == hwnd && x >= w - 196)
        return 50 + PlusAt[std::min(static_cast<int>((x - (w - 196)) / 28), 6)];
    if (y < 28) return x < w - 112 ? -2 : BarTop[std::min(static_cast<int>((x - (w - 112)) / 28), 3)];
    if (!note || !note->more || y >= 56) return -2;
    const int count = note->pic.px.empty() ? 2 : 3;
    if (x < w - 28 * count) return -2;
    return BarMenu[3 - count + std::min(static_cast<int>((x - (w - 28 * count)) / 28), count - 1)];
}

// a box with its own radius at each corner: top left, top right, bottom right, bottom left
static void FillCorners(D2D1_RECT_F r, float tl, float tr, float br, float bl)
{
    ID2D1Factory* factory = nullptr;
    ID2D1PathGeometry* path = nullptr;
    ID2D1GeometrySink* sink = nullptr;
    g_rt->GetFactory(&factory);
    if (SUCCEEDED(factory->CreatePathGeometry(&path)) && SUCCEEDED(path->Open(&sink)))
    {
        auto arc = [&](float x, float y, float radius)
        {
            if (radius > 0) sink->AddArc(D2D1::ArcSegment({ x, y }, { radius, radius }, 0,
                D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL));
            else sink->AddLine({ x, y });
        };
        sink->BeginFigure({ r.left + tl, r.top }, D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLine({ r.right - tr, r.top });
        arc(r.right, r.top + tr, tr);
        sink->AddLine({ r.right, r.bottom - br });
        arc(r.right - br, r.bottom, br);
        sink->AddLine({ r.left + bl, r.bottom });
        arc(r.left, r.bottom - bl, bl);
        sink->AddLine({ r.left, r.top + tl });
        arc(r.left + tl, r.top, tl);
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        sink->Close();
        g_rt->FillGeometry(path, g_brush);
    }
    if (sink) sink->Release();
    if (path) path->Release();
    factory->Release();
}

