// more clock faces (styles 4-10, after ..\Clock.cs). included by tools.h before PaintTool
#pragma once

static std::wstring Zh(int n)
{
    const std::wstring d = L"零一二三四五六七八九";
    if (n < 10) return d.substr(n, 1);
    return (n >= 20 ? d.substr(n / 10, 1) : L"") + L"十" + (n % 10 ? d.substr(n % 10, 1) : L"");
}

static void Dot(float x, float y, float r, uint32_t color, float alpha = 1)
{
    g_brush->SetColor(D2D1::ColorF(color, alpha));
    g_rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), r, r), g_brush);
}

static void Mono(const std::wstring& s, float y, uint32_t color, float alpha = 1)
{
    IDWriteTextFormat* f = nullptr;
    if (FAILED(g_dwrite->CreateTextFormat(L"Consolas", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, 14, L"en-us", &f))) return;
    g_brush->SetColor(D2D1::ColorF(color, alpha));
    g_rt->DrawText(s.c_str(), static_cast<UINT32>(s.size()), f, D2D1::RectF(24, y, ToolW - 8.f, y + 22), g_brush);
    f->Release();
}

// round fat digits: Taiwan Pearl drawn a few times around itself; (cx, cy) is the centre of the pair
static void Chunk(int value, float cx, float cy, float size, uint32_t color)
{
    const wchar_t* family = L"Microsoft JhengHei UI";
    IDWriteFontCollection* set = nullptr;
    for (size_t i = 0; i < g_labels.size(); i++)
        if (g_labels[i] == L"台灣圓體") { family = g_families[i].c_str(); set = g_fonts; }
    IDWriteTextFormat* f = nullptr;
    if (FAILED(g_dwrite->CreateTextFormat(family, set, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", &f))) return;
    f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    g_brush->SetColor(D2D1::ColorF(color));
    const wchar_t d[2] = { static_cast<wchar_t>(L'0' + value / 10), static_cast<wchar_t>(L'0' + value % 10) };
    for (int k = 0; k < 2; k++)
    {
        float x = cx + (k ? 0.33f : -0.33f) * size;
        for (int a = 0; a < 8; a++)
        {
            float ox = std::cos(a * 0.785398f) * size * 0.03f, oy = std::sin(a * 0.785398f) * size * 0.03f;
            g_rt->DrawText(&d[k], 1, f, D2D1::RectF(x - size + ox, cy - size + oy, x + size + ox, cy + size + oy), g_brush);
        }
    }
    f->Release();
}

static void DrawClockMore(int style, const SYSTEMTIME& now, uint32_t accent)
{
    const std::wstring days = L"日一二三四五六";
    std::wstring date = std::to_wstring(now.wMonth) + L"月" + std::to_wstring(now.wDay) + L"日";
    wchar_t time[8];
    swprintf_s(time, L"%02d:%02d", ClockHour(now), now.wMinute);
    auto text = [](const std::wstring& s, float top, float bottom, float size, uint32_t color, float alpha = 1)
    { CText(s, D2D1::RectF(0, top, ToolW, bottom), size, color, alpha); };

    if (style == 4) // bar
    {
        CText(time, D2D1::RectF(20, 34, 120, 90), 32, accent);
        CText(date + L" 週" + days[now.wDayOfWeek], D2D1::RectF(120, 34, 244, 90), 15, Ink());
    }
    else if (style == 5) // calendar
    {
        text(std::to_wstring(now.wMonth) + L"月", 24, 48, 17, accent);
        text(std::to_wstring(now.wDay), 46, 134, 72, Ink());
        text(std::wstring(L"星期") + days[now.wDayOfWeek] + L"　" + time, 140, 170, 15, Ink(), 0.7f);
    }
    else if (style == 6) // week: today circled
    {
        text(time, 26, 76, 34, accent);
        int today = (now.wDayOfWeek + 6) % 7;
        for (int k = 0; k < 7; k++)
        {
            float x = 34 + k * 32.f;
            if (k == today) Dot(x, 98, 13, accent, 0.35f);
            CText(days.substr((k + 1) % 7, 1), D2D1::RectF(x - 16, 84, x + 16, 112), 14, Ink(), k == today ? 1.0f : 0.6f);
        }
    }
    else if (style == 7) // in words
    {
        int h = now.wHour, m = now.wMinute, h12 = h % 12 ? h % 12 : 12;
        text(h < 5 ? L"凌晨" : h < 11 ? L"早上" : h < 13 ? L"中午" : h < 18 ? L"下午" : L"晚上", 28, 50, 15, accent);
        text((h12 == 2 ? std::wstring(L"兩") : Zh(h12)) + L"點" + (m == 0 ? L"整" : (m < 10 ? L"零" : L"") + Zh(m) + L"分"),
            52, 102, 28, Ink());
        text(Zh(now.wMonth) + L"月" + Zh(now.wDay) + L"日", 108, 134, 14, Ink(), 0.6f);
    }
    else if (style == 8) // terminal
    {
        const wchar_t* week[7] = { L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat" };
        const wchar_t* month[12] = { L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun", L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec" };
        std::wstring out = std::wstring(week[now.wDayOfWeek]) + L" " + month[now.wMonth - 1] + L" " + std::to_wstring(now.wDay)
            + L" " + time + (g_h12 ? (now.wHour < 12 ? L" AM " : L" PM ") : L" ") + std::to_wstring(now.wYear);
        Mono(L"~ $ date", 40, accent);
        Mono(out, 66, Ink());
        Mono(L"~ $ ▏", 92, accent);
    }
    else if (style == 9) // moon
    {
        SYSTEMTIME utc;
        GetSystemTime(&utc);
        FILETIME ft;
        SystemTimeToFileTime(&utc, &ft);
        ULONGLONG ticks = (static_cast<ULONGLONG>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
        double since = (ticks / 1e7 - 11644473600.0 - 947182440.0) / 86400.0; // new moon 2000-01-06 18:14 UTC
        double p = std::fmod(since / 29.530589, 1.0);
        float r = 52, cy = 88;
        Dot(130, cy, r, Ink(), 0.12f);
        g_brush->SetColor(D2D1::ColorF(accent));
        for (float dy = -r; dy < r; dy += 1)
        {
            float w = std::sqrt(std::max(0.0f, r * r - (dy + 0.5f) * (dy + 0.5f)));
            float edge = static_cast<float>(std::cos(p * 6.2831853)) * w;
            float from = p < 0.5 ? edge : -w, to = p < 0.5 ? w : -edge;
            g_rt->FillRectangle(D2D1::RectF(130 + from, cy + dy, 130 + to, cy + dy + 1), g_brush);
        }
        const wchar_t* names[8] = { L"新月", L"眉月", L"上弦", L"盈凸", L"滿月", L"虧凸", L"下弦", L"殘月" };
        text(time, 146, 172, 20, Ink());
        text(date + L"　" + names[static_cast<int>(p * 8 + 0.5) % 8], 172, 196, 13, Ink(), 0.6f);
    }
    else if (style == 11) // vertical, read right to left
    {
        int h12 = now.wHour % 12 ? now.wHour % 12 : 12, m = now.wMinute;
        auto column = [](const std::wstring& s, float x, float size, uint32_t color)
        {
            for (size_t k = 0; k < s.size(); k++)
            {
                float y = 34 + k * (size + 4);
                CText(s.substr(k, 1), D2D1::RectF(x - 20, y, x + 20, y + size + 4), size, color);
            }
        };
        column(std::wstring(L"星期") + days[now.wDayOfWeek], 88, 13, Ink());
        column((h12 == 2 ? std::wstring(L"兩") : Zh(h12)) + L"點" + (m == 0 ? L"整" : (m < 10 ? L"零" : L"") + Zh(m) + L"分"),
            128, 24, accent);
        column(Zh(now.wMonth) + L"月" + Zh(now.wDay) + L"日", 172, 16, Ink());
    }
    else if (style >= 12) // chunky digits: side by side, two colours, overlapped
    {
        const wchar_t* week[7] = { L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat" };
        wchar_t en[24];
        swprintf_s(en, L"%ls, %02d/%02d", week[now.wDayOfWeek], now.wMonth, now.wDay);
        uint32_t second = ToolSecond();
        if (style == 12)
        {
            Chunk(ClockHour(now), 68, 64, 64, accent);
            Dot(130, 54, 4.5f, second);
            Dot(130, 74, 4.5f, second);
            Chunk(now.wMinute, 192, 64, 64, accent);
            text(en, 108, 134, 15, Ink());
        }
        else if (style == 13)
        {
            Chunk(ClockHour(now), 130, 76, 100, accent);
            Chunk(now.wMinute, 130, 160, 100, second);
            text(en, 208, 234, 15, Ink());
        }
        else
        {
            Chunk(ClockHour(now), 115, 76, 100, accent);
            ID2D1Layer* layer = nullptr;
            if (SUCCEEDED(g_rt->CreateLayer(&layer)))
            {
                g_rt->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                    D2D1::IdentityMatrix(), 0.8f), layer);
                Chunk(now.wMinute, 145, 128, 100, second);
                g_rt->PopLayer();
                layer->Release();
            }
            text(en, 178, 204, 15, Ink());
        }
    }
    else // dot matrix, 3x5 per digit
    {
        const int glyph[10] = { 0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF };
        const int digit[4] = { ClockHour(now) / 10, ClockHour(now) % 10, now.wMinute / 10, now.wMinute % 10 };
        const float left[4] = { 57, 91, 147, 181 };
        for (int k = 0; k < 4; k++)
            for (int b = 0; b < 15; b++)
                Dot(left[k] + (b % 3) * 11.f, 42 + (b / 3) * 11.f, 4, accent, glyph[digit[k]] >> (14 - b) & 1 ? 1.0f : 0.12f);
        Dot(130, 53, 3, Ink());
        Dot(130, 75, 3, Ink());
        text(date + L" 星期" + days[now.wDayOfWeek], 104, 132, 14, Ink(), 0.7f);
    }
}
