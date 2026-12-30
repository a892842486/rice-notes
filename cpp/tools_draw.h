// chip animation: the growing cross, and the lift / fly of a swap (same feel as the C# version)
constexpr UINT_PTR ChipTimer = 3;
static float g_chipCross[4]{};          // how far each cross has grown, 0..1
static bool g_chipOnCross = false, g_chipDrag = false;
static D2D1_POINT_2F g_chipDown{}, g_chipMouse{}, g_chipGrab{}, g_chipDrop{};
static int g_chipHot = -1, g_chipFrom = -1, g_chipTo = -1;
static ULONGLONG g_chipLiftAt = 0, g_chipHotAt = 0, g_chipFlyAt = 0, g_chipTick = 0;
static D2D1_RECT_F ChipRect(int k) { return D2D1::RectF(10 + k * 61.f, 142, 68 + k * 61.f, 172); }
static float Part(ULONGLONG since, float ms) { return std::min(1.0f, (GetTickCount64() - since) / ms); }

// buttons in logical pixels. codes: 0 start/pause, 1 reset, 2 skip, 9 close, 10+ presets, 14 add, 20+ delete
static void AlarmButtons(std::vector<std::pair<D2D1_RECT_F, int>>& b); // alarm.h

static std::vector<std::pair<D2D1_RECT_F, int>> Buttons(int i)
{
    std::vector<std::pair<D2D1_RECT_F, int>> b;
    if (i == 0) return b;
    if (i != 3 && g_soundPick == i) // the sound list takes the whole face
    {
        b.push_back({ D2D1::RectF(10, 10, 34, 34), 100 });
        for (int k = 0; k <= SoundMute; k++) b.push_back({ SoundCell(k), 101 + k });
        return b;
    }
    if (i == 4)
    {
        AlarmButtons(b);
        if (b.size() > 2) b.push_back({ D2D1::RectF(10, 10, 34, 34), 100 }); // not while ringing
        return b;
    }
    if (i == 1 || i == 2) b.push_back({ D2D1::RectF(10, 10, 34, 34), 100 });
    if (i != 3 && !g_tool[i].running) // click the digits to type: countdown has minutes (3) and seconds (4)
    {
        float t = i == 1 ? 40.f : 24.f;
        b.push_back({ D2D1::RectF(40, t, i == 2 || i == 4 ? 130.f : 220.f, t + 56), 3 });
        if (i == 2 || i == 4) b.push_back({ D2D1::RectF(130, t, 220, t + 56), 4 });
    }
    float y = i == 1 ? 132.f : 96.f;
    b.push_back({ D2D1::RectF(60, y, 200, y + 34), 0 });
    if (i != 4) b.push_back({ D2D1::RectF(206, y, 240, y + 34), 1 }); // reset: always right of start
    if (i == 1) b.push_back({ D2D1::RectF(20, y, 54, y + 34), 2 }); // skip, mirrored on the left
    if (i == 2)
    {
        int n = PresetCount();
        if (g_presetHover >= 0 && g_presetHover < n && g_press < 0) // first, so it wins the hit test
        {
            D2D1_RECT_F c = ChipRect(g_presetHover); // the strip inside the chip's right edge
            b.push_back({ D2D1::RectF(c.right - 15, c.top, c.right, c.bottom), 20 + g_presetHover });
        }
        for (int k = 0; k < n; k++) b.push_back({ ChipRect(k), 10 + k });
        if (n < 4) b.push_back({ ChipRect(n), 14 });
    }
    return b;
}

static std::wstring PresetFile() // seconds
{
    std::wstring s = LookFile();
    return s.substr(0, s.rfind(L'\\')) + L"\\presets2.dat";
}

static void CText(const std::wstring& s, D2D1_RECT_F r, float size, uint32_t color, float alpha = 1)
{
    bool own = g_look.font >= 0 && g_look.font < static_cast<int>(g_families.size());
    IDWriteTextFormat* f = nullptr;
    if (FAILED(g_dwrite->CreateTextFormat(own ? g_families[g_look.font].c_str() : L"Microsoft JhengHei UI",
        own ? g_fonts : nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, size, L"zh-TW", &f))) return;
    f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    g_brush->SetColor(D2D1::ColorF(color, alpha));
    g_rt->DrawText(s.c_str(), static_cast<UINT32>(s.size()), f, r, g_brush);
    f->Release();
}

#include "clocks.h"
#include "alarm.h"

// one preset, optionally scaled and tilted about its centre; solid = lay the background under it
static void DrawChip(int k, D2D1_RECT_F r, float scale, float angle, float alpha, bool solid, float hot, uint32_t accent)
{
    D2D1_MATRIX_3X2_F base;
    g_rt->GetTransform(&base);
    D2D1_POINT_2F c = D2D1::Point2F((r.left + r.right) / 2, (r.top + r.bottom) / 2);
    g_rt->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale, c) * D2D1::Matrix3x2F::Rotation(angle, c)
        * *D2D1::Matrix3x2F::ReinterpretBaseType(&base));
    D2D1_ROUNDED_RECT box = D2D1::RoundedRect(r, 9, 9);
    if (solid)
    {
        g_brush->SetColor(D2D1::ColorF(T().bg, alpha));
        g_rt->FillRoundedRectangle(box, g_brush);
    }
    bool picked = g_cfg.count == Presets[k];
    g_brush->SetColor(D2D1::ColorF(accent, ((picked ? 0.35f : 0.14f) + 0.1f * hot) * alpha));
    g_rt->FillRoundedRectangle(box, g_brush);
    if (hot > 0)
    {
        g_brush->SetColor(D2D1::ColorF(accent, hot));
        g_rt->DrawRoundedRectangle(box, g_brush, 1.3f);
    }
    CText(PresetText(Presets[k]), r, Presets[k] < 6000 ? 14.0f : 12.0f, Ink(), alpha);
    g_rt->SetTransform(base);
}

static void DrawCross(int k, ID2D1StrokeStyle* round)
{
    float grow = g_chipCross[k];
    if (grow <= 0) return;
    float ease = 1 - std::pow(1 - grow, 3.0f);
    D2D1_RECT_F r = ChipRect(k);
    D2D1_RECT_F in = D2D1::RectF(r.left + 1, r.top + 1, r.right - 1, r.bottom - 1); // inside the frame
    float left = in.right - 14 * ease, x = (left + in.right) / 2, y = (in.top + in.bottom) / 2;
    g_rt->PushAxisAlignedClip(D2D1::RectF(left, in.top, in.right, in.bottom), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    g_brush->SetColor(D2D1::ColorF(Ink(), g_chipOnCross && g_presetHover == k ? 0.26f : 0.12f));
    g_rt->FillRoundedRectangle(D2D1::RoundedRect(in, 8, 8), g_brush);
    g_brush->SetColor(D2D1::ColorF(Ink(), 0.82f));
    g_rt->DrawLine(D2D1::Point2F(x - 3, y - 3), D2D1::Point2F(x + 3, y + 3), g_brush, 1.3f, round);
    g_rt->DrawLine(D2D1::Point2F(x + 3, y - 3), D2D1::Point2F(x - 3, y + 3), g_brush, 1.3f, round);
    g_rt->PopAxisAlignedClip();
}

static void DrawChips(uint32_t accent)
{
    int n = PresetCount();
    bool flying = g_chipFrom >= 0 && GetTickCount64() - g_chipFlyAt < 420;
    bool held = g_press >= 0 && g_chipDrag;
    ID2D1Factory* factory = nullptr;
    ID2D1StrokeStyle* round = nullptr;
    g_rt->GetFactory(&factory);
    factory->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND), nullptr, 0, &round);
    for (int k = 0; k < n; k++)
    {
        if (flying && (k == g_chipFrom || k == g_chipTo)) continue;
        if (held && k == g_press) { DrawChip(k, ChipRect(k), 1, 0, 0.2f, false, 0, accent); continue; }
        float hot = held && k == g_chipHot ? 1 - std::pow(1 - Part(g_chipHotAt, 140), 3.0f) : 0;
        DrawChip(k, ChipRect(k), 1 + 0.08f * hot, 0, 1, false, hot, accent);
        if (!held) DrawCross(k, round);
    }
    if (flying) // the one from the hand drops from above, the other ducks underneath
    {
        float p = Part(g_chipFlyAt, 420);
        float e = p < 0.5f ? 4 * p * p * p : 1 - std::pow(2 - 2 * p, 3.0f) / 2;
        float swing = std::sin((p < 0.5f ? p * 2 : 2 - p * 2) * 1.5707963f);
        D2D1_RECT_F a = ChipRect(g_chipTo), b = ChipRect(g_chipFrom);
        float dx = (a.left - b.left) * (1 - e); // other: from the target's old place to the hand's old slot
        DrawChip(g_chipFrom, D2D1::RectF(b.left + dx, b.top, b.right + dx, b.bottom),
            1 - 0.14f * swing, 4 * swing, 1, true, 0, accent);
        float ox = (g_chipDrop.x - a.left) * (1 - e), oy = (g_chipDrop.y - a.top) * (1 - e);
        DrawChip(g_chipTo, D2D1::RectF(a.left + ox, a.top + oy, a.right + ox, a.bottom + oy),
            1.04f + 0.08f * swing, -2 - 2 * swing, 1, true, 0, accent);
    }
    if (held) // lifted: a little bigger, tilted, with a soft shadow
    {
        float p = Part(g_chipLiftAt, 180) - 1, lift = 1 + p * p * (1.4f * p + 0.4f); // back ease
        float x = g_chipMouse.x - g_chipGrab.x, y = g_chipMouse.y - g_chipGrab.y;
        D2D1_RECT_F r = D2D1::RectF(x, y, x + 58, y + 30);
        for (int s = 1; s <= 6; s++)
        {
            float grow = s * 1.6f * lift, down = 7 * lift;
            g_brush->SetColor(D2D1::ColorF(0, 0.07f));
            g_rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(r.left - grow + 4, r.top - grow + down + 4,
                r.right + grow - 4, r.bottom + grow + down - 4), 9 + grow, 9 + grow), g_brush);
        }
        DrawChip(g_press, r, 1 + 0.06f * lift, -2 * lift, 1, true, 0, accent);
    }
    if (round) round->Release();
    factory->Release();
}

// runs only while something is still moving
static bool StepChips()
{
    ULONGLONG now = GetTickCount64();
    float step = std::min<ULONGLONG>(now - g_chipTick, 40) / 160.0f;
    g_chipTick = now;
    bool busy = now - g_chipFlyAt < 450 || (g_press >= 0 && (now - g_chipLiftAt < 210 || now - g_chipHotAt < 170));
    for (int k = 0; k < 4; k++)
    {
        float goal = g_press < 0 && g_presetHover == k ? 1.0f : 0.0f, was = g_chipCross[k];
        g_chipCross[k] = goal > was ? std::min(goal, was + step) : std::max(goal, was - step);
        if (g_chipCross[k] != was) busy = true;
    }
    return busy;
}
static void AnimateChips(HWND hwnd)
{
    g_chipTick = GetTickCount64() - 15;
    SetTimer(hwnd, ChipTimer, 15, nullptr);
}
static D2D1_POINT_2F DesignPoint(HWND hwnd, int i, LPARAM lp)
{
    Fit fit = FitOf(hwnd, i);
    float k = 96.0f / GetDpiForWindow(hwnd);
    return D2D1::Point2F((static_cast<short>(LOWORD(lp)) * k - fit.x) / fit.z,
        (static_cast<short>(HIWORD(lp)) * k - fit.y) / fit.z);
}

// one clock face in the 260-wide design space; also used for the previews in the settings
static void DrawClockFace(int style, uint32_t accent)
{
    SYSTEMTIME now;
    GetLocalTime(&now);
    wchar_t time[8], date[32];
    const wchar_t* days = L"日一二三四五六";
    swprintf_s(time, L"%02d:%02d", ClockHour(now), now.wMinute);
    swprintf_s(date, L"%d月%d日　星期%c", now.wMonth, now.wDay, days[now.wDayOfWeek]);
    auto line = [&](float angle, float length, float thick, uint32_t color)
    {
        g_brush->SetColor(D2D1::ColorF(color));
        g_rt->DrawLine(D2D1::Point2F(130, 88), D2D1::Point2F(130 + length * std::sin(angle), 88 - length * std::cos(angle)),
            g_brush, thick);
    };
    if (style >= 4) DrawClockMore(style, now, accent);
    else if (style == 1) // hour over minute, two colours
    {
        wchar_t hh[4], mm[4];
        swprintf_s(hh, L"%02d", ClockHour(now));
        swprintf_s(mm, L"%02d", now.wMinute);
        CText(hh, D2D1::RectF(0, 6, ToolW, 90), 72, accent);
        CText(mm, D2D1::RectF(0, 84, ToolW, 168), 72, ToolSecond());
        CText(date, D2D1::RectF(0, 168, ToolW, 192), 14, Ink());
    }
    else if (style == 2) // hands
    {
        for (int k = 0; k < 12; k++)
        {
            float a = k * 0.5235988f, size = k % 3 ? 1.5f : 2.5f;
            g_brush->SetColor(D2D1::ColorF(Ink()));
            g_rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(130 + 68 * std::sin(a), 88 - 68 * std::cos(a)), size, size), g_brush);
        }
        line((now.wHour % 12 + now.wMinute / 60.0f) * 0.5235988f, 36, 4, accent);
        line(now.wMinute * 0.1047198f, 56, 2.5f, ToolSecond());
        CText(date, D2D1::RectF(0, 166, ToolW, 192), 14, Ink());
    }
    else
    {
        CText(time, D2D1::RectF(0, 8, ToolW, 80), 56, accent);
        if (style == 3) // how far the day has gone
        {
            float part = (now.wHour * 60 + now.wMinute) / 1440.0f;
            g_brush->SetColor(D2D1::ColorF(accent, 0.2f));
            g_rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(40, 84, 220, 90), 3, 3), g_brush);
            g_brush->SetColor(D2D1::ColorF(accent));
            g_rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(40, 84, 40 + 180 * part, 90), 3, 3), g_brush);
            swprintf_s(date, L"今天過了 %d%%", static_cast<int>(part * 100));
            CText(date, D2D1::RectF(0, 94, ToolW, 118), 13, Ink());
        }
        else CText(date, D2D1::RectF(0, 80, ToolW, 104), 15, Ink());
    }
}
static int ClockStyle() { return g_clockStyle; }
static int ClockHeight(int style) { return ClockH[style]; }

static void PaintTool(int i)
{
    Tool& t = g_tool[i];
    if (!t.hwnd) return;
    uint32_t accent = T().accent[g_toolColor];
    Present(t.hwnd, T().bg, Mix(T().bg, accent, 0.55f), [&](HDC dc, int w, int h, float scale)
    {
        RECT rc{ 0, 0, w, h };
        g_rt->BindDC(dc, &rc);
        g_rt->BeginDraw();
        Fit fit = FitOf(t.hwnd, i);
        g_rt->SetTransform(D2D1::Matrix3x2F::Scale(fit.z * scale, fit.z * scale)
            * D2D1::Matrix3x2F::Translation(fit.x * scale, fit.y * scale));
        const bool picking = i != 0 && g_soundPick == i;
        if (picking)
        {
            CText(L"提示音", D2D1::RectF(0, 12, ToolW, 34), 14, Ink(), 0.7f);
            for (int k = 0; k <= SoundMute; k++)
            {
                const D2D1_RECT_F cell = SoundCell(k);
                const bool on = g_soundOf[SoundSlot(i)] == k;
                g_brush->SetColor(D2D1::ColorF(accent, on ? 0.38f : 0.1f));
                g_rt->FillRoundedRectangle(D2D1::RoundedRect(cell, 9, 9), g_brush);
                CText(k == SoundMute ? L"靜音" : Sounds[k].name, cell, 14, Ink(), on ? 1.0f : 0.65f);
            }
        }
        else if (i == 0) DrawClockFace(g_clockStyle, accent);
        else if (i == 4) DrawAlarm(accent);
        else
        {
            long long ms = static_cast<long long>(Elapsed(t)), left = TotalMs(i) - ms;
            std::wstring big = i == 3 ? TimeText(ms / 1000)
                : left > 0 ? TimeText((left + 999) / 1000) : L"+" + TimeText(-left / 1000);
            float top = i == 1 ? 32.f : 16.f;
            if (i == 1) CText(g_phase == 0 ? L"專注" : g_phase == 1 ? L"短休" : L"長休", D2D1::RectF(0, 10, ToolW, 34), 14, Ink(), 0.7f);
            if (g_minTool == i) // typing: the active field is coloured and underlined
            {
                auto field = [&](int f, float l, float rt)
                {
                    wchar_t b[16];
                    swprintf_s(b, L"%02d", g_edit[f]);
                    CText(b, D2D1::RectF(l, top, rt, top + 72), 46, g_field == f ? accent : Ink());
                    if (g_field != f) return;
                    g_brush->SetColor(D2D1::ColorF(accent, 0.6f));
                    g_rt->DrawLine(D2D1::Point2F(l + 14, top + 66), D2D1::Point2F(rt - 14, top + 66), g_brush, 1.5f);
                };
                if (i == 2)
                {
                    field(0, 36, 124);
                    CText(L":", D2D1::RectF(120, top, 140, top + 68), 46, Ink());
                    field(1, 136, 224);
                }
                else field(0, 80, 180);
            }
            else CText(big, D2D1::RectF(0, top, ToolW, top + 72), 46, t.over ? accent : Ink());
            if (i == 1)
            {
                int lit = g_phase == 2 ? 4 : g_done % 4;
                for (int k = 0; k < 4; k++)
                {
                    g_brush->SetColor(D2D1::ColorF(accent, k < lit ? 1.0f : 0.25f));
                    g_rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(106 + k * 16.f, 115), 4, 4), g_brush);
                }
            }
        }
        for (auto& [r, code] : Buttons(i))
        {
            if (i == 4 || picking) break; // drawn already
            if (code >= 100) continue; // the speaker, below
            if (code == 8) // size
            {
                g_brush->SetColor(D2D1::ColorF(Ink(), 0.45f));
                g_rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(44, 13, 56, 23), 2, 2), g_brush, 1.3f);
                continue;
            }
            if (code == 9) { CText(L"×", r, 16, Ink(), 0.45f); continue; }
            if (code == 3 || code == 4) continue; // the digits themselves
            if (PresetAt(code) >= 0) continue; // presets are drawn by DrawChips
            if (code == 14) // dashed frame: keep the current time
            {
                ID2D1Factory* factory = nullptr;
                ID2D1StrokeStyle* dash = nullptr;
                g_rt->GetFactory(&factory);
                factory->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT,
                    D2D1_CAP_STYLE_FLAT, D2D1_LINE_JOIN_MITER, 10.0f, D2D1_DASH_STYLE_DASH, 0.0f), nullptr, 0, &dash);
                g_brush->SetColor(D2D1::ColorF(Ink(), 0.3f));
                g_rt->DrawRoundedRectangle(D2D1::RoundedRect(r, 9, 9), g_brush, 1, dash);
                if (dash) dash->Release();
                factory->Release();
                CText(L"+", r, 16, Ink(), 0.45f);
                continue;
            }
            if (code == 1 || code == 2) // icons only: a circling arrow, and skip
            {
                const float cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2;
                g_brush->SetColor(D2D1::ColorF(Ink(), 0.65f));
                auto line = [&](float x1, float y1, float x2, float y2)
                {
                    g_rt->DrawLine({ cx + x1, cy + y1 }, { cx + x2, cy + y2 }, g_brush, 1.6f);
                };
                if (code == 1)
                {
                    for (int k = 0; k < 24; k++)
                    {
                        const float a = (220 + k * 12.5f) * 0.0174533f, c = a + 12.5f * 0.0174533f;
                        line(8 * std::cos(a), 8 * std::sin(a), 8 * std::cos(c), 8 * std::sin(c));
                    }
                    line(-6.1f, -5.1f, -6.1f, -9.6f);
                    line(-6.1f, -5.1f, -1.6f, -5.1f);
                }
                else
                {
                    line(-5, -6, 3, 0);
                    line(3, 0, -5, 6);
                    line(-5, 6, -5, -6);
                    line(6, -6, 6, 6);
                }
                continue;
            }
            g_brush->SetColor(D2D1::ColorF(accent, 0.14f));
            g_rt->FillRoundedRectangle(D2D1::RoundedRect(r, 9, 9), g_brush);
            std::wstring label = (i == 2 && t.over) ? L"停止" : t.running ? L"暫停" : t.acc ? L"繼續" : L"開始";
            CText(label, r, 15, Ink());
        }
        for (auto& [r, code] : Buttons(i)) // speaker: open the list; a tick closes it
            if (code == 100)
                Icon(picking ? L"\uE73E" : g_soundOf[SoundSlot(i)] == SoundMute ? L"\uE74F" : L"\uE767",
                    r, 14, picking ? accent : Ink(), picking ? 1.0f : 0.45f);
        if (i == 2 && !picking) DrawChips(accent);
        if (i == 2 && !picking && g_presetHover >= 0 && g_press < 0)
            CText(L"調好時間，Shift＋右鍵可替換", D2D1::RectF(0, 172, ToolW, 188), 11, Ink(), 0.6f);
        if (g_barTool == i) // the same corner toolbar as the notes: new, pin, colour, hide
        {
            const float lw = w / scale, z = BarZoom(lw), right = lw / z, left = right - 112;
            const float corner = 14 * GetDpiForWindow(t.hwnd) / 96.0f / (scale * z);
            g_rt->SetTransform(D2D1::Matrix3x2F::Scale(scale * z, scale * z));
            const bool more = g_toolMore == i && !g_toolPic[i].px.empty(); // only to take a picture off
            g_brush->SetColor(D2D1::ColorF(Mix(T().bg, T().fg, 0.06f), 0.96f));
            FillCorners(D2D1::RectF(left, 0, right, 28), 0, corner, 0, 9);
            if (more) FillCorners(D2D1::RectF(right - 56, 28, right - 28, 56), 0, 0, 9, 9);
            g_brush->SetColor(D2D1::ColorF(T().fg, 0.14f));
            const int top[4] = { 30, 31, 32, 9 };
            for (int k = 0; k < 4; k++)
                if (g_barHot == top[k]) FillCorners(D2D1::RectF(left + k * 28.f, 0, left + k * 28.f + 28, 28),
                    0, k == 3 ? corner : 0, 0, k == 0 ? 9.0f : 0);
            if (more && g_barHot == 8) FillCorners(D2D1::RectF(right - 56, 28, right - 28, 56), 0, 0, 9, 9);
            g_brush->SetColor(D2D1::ColorF(Ink()));
            const float x = left + 14;
            Stroke(x, 14, 1, -5, 0, 5, 0);
            Stroke(x, 14, 1, 0, -5, 0, 5);
            PinIcon(x + 28, 14, 1, g_toolPin[i]);
            Stroke(x + 84, 14, 1, -5, 0, 5, 0); // minus: put away
            if (g_plusWnd == t.hwnd) DrawPlusMenu(left, 1, g_barHot);
            if (more) NoPicIcon(right - 42, 42, 1);
            g_brush->SetColor(D2D1::ColorF(accent));
            g_rt->FillEllipse(D2D1::Ellipse({ x + 56, 14 }, 6, 6), g_brush);
        }
        g_rt->SetTransform(D2D1::Matrix3x2F::Identity());
        g_rt->EndDraw();
    }, g_toolPic[i].px.empty() ? nullptr : &g_toolPic[i]);
}

// a picture dropped on a tool becomes its own background
static void SetToolPicture(int i, const std::wstring& from)
{
    if (!AdoptPicture(from, g_toolPicName[i], g_toolPic[i])) return;
    PaintTool(i);
    SaveToolPics();
}

static void DropToolPicture(int i)
{
    g_toolPicName[i].clear();
    g_toolPic[i] = Picture{};
    SaveToolPics();
    PaintTool(i);
}

static void PaintTools()
{
    for (int i = 0; i < ToolN; i++) PaintTool(i);
}

static void ResetTool(Tool& t)
{
    if (t.over) StopSound();
    t.running = t.over = false;
    t.acc = 0;
    t.rings = 0;
}

