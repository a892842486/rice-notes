// alarm clock: one time, chosen weekdays (none = once), snooze. included by tools.h
#pragma once
#include <ctime>

static void PaintTool(int i);
static void OpenTool(int i);
static void SaveTools();
static void CText(const std::wstring& s, D2D1_RECT_F r, float size, uint32_t color, float alpha);

struct Alarm { int hour, minute, days, on; }; // days: bit 0 = Sunday
static Alarm g_alarm{ 7, 0, 0, 0 };
static std::time_t g_alarmNext = 0, g_snooze = 0;
static ULONGLONG g_ringFrom = 0, g_ringBeep = 0; // g_ringFrom 0 = quiet

static std::wstring AlarmFile()
{
    std::wstring s = LookFile();
    return s.substr(0, s.rfind(L'\\')) + L"\\alarm.dat";
}

static std::wstring AlarmText()
{
    wchar_t b[8];
    swprintf_s(b, L"%02d:%02d", g_alarm.hour, g_alarm.minute);
    return b;
}

static std::time_t NextAlarm()
{
    const std::time_t now = std::time(nullptr);
    std::tm base{};
    localtime_s(&base, &now);
    for (int d = 0; d < 8; d++)
    {
        std::tm t = base;
        t.tm_mday += d;
        t.tm_hour = g_alarm.hour;
        t.tm_min = g_alarm.minute;
        t.tm_sec = 0;
        t.tm_isdst = -1;
        const std::time_t at = std::mktime(&t); // also carries the day over and fills tm_wday
        if (at > now && (!g_alarm.days || (g_alarm.days >> t.tm_wday & 1))) return at;
    }
    return 0;
}

static void SaveAlarm()
{
    std::ofstream(AlarmFile().c_str(), std::ios::binary).write(reinterpret_cast<const char*>(&g_alarm), sizeof(g_alarm));
}

static void SetAlarm() // after any change: save and count again
{
    SaveAlarm();
    g_snooze = 0;
    g_alarmNext = g_alarm.on ? NextAlarm() : 0;
}

static void LoadAlarm()
{
    std::ifstream f(AlarmFile().c_str(), std::ios::binary);
    Alarm a;
    if (f.read(reinterpret_cast<char*>(&a), sizeof(a)))
        g_alarm = { std::clamp(a.hour, 0, 23), std::clamp(a.minute, 0, 59), a.days & 127, a.on ? 1 : 0 };
    g_alarmNext = g_alarm.on ? NextAlarm() : 0;
}

static void StopRing() // and let the window drop back
{
    if (!g_ringFrom) return;
    g_ringFrom = 0;
    StopSound();
    HWND h = g_tool[4].hwnd;
    if (h && !g_toolPin[4]) SetWindowPos(h, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static void Ring()
{
    g_ringFrom = GetTickCount64();
    g_ringBeep = 0;
    if (g_minTool == 4) g_minTool = -1;
    if (g_soundPick == 4) g_soundPick = -1; // the stop button must show
    if (!g_tool[4].hwnd)
    {
        g_cfg.on[4] = 1;
        OpenTool(4);
        SaveTools();
    }
    HWND h = g_tool[4].hwnd;
    if (!h) return;
    Solo(h, true);
    ShowWindow(h, SW_SHOWNA);
    SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    PaintTool(4);
}

// called every 150 ms, whether the alarm window is open or not
static void AlarmTick()
{
    const std::time_t now = std::time(nullptr);
    bool due = false;
    if (g_snooze && now >= g_snooze) { g_snooze = 0; due = true; }
    if (g_alarmNext && now >= g_alarmNext)
    {
        due = due || now - g_alarmNext < 600; // slept past it by over ten minutes: let it go
        if (!g_alarm.days) g_alarm.on = 0;
        SaveAlarm();
        g_alarmNext = g_alarm.on ? NextAlarm() : 0;
        PaintTool(4);
    }
    if (due) Ring();
    if (!g_ringFrom) return;
    const ULONGLONG tick = GetTickCount64();
    if (tick - g_ringFrom > 60000) { StopRing(); PaintTool(4); }
    else if (tick - g_ringBeep >= SoundGap(4))
    {
        PlayTool(4);
        g_ringBeep = tick;
    }
}

// codes: 3 hours, 4 minutes, 0 on / off / stop, 5 snooze, 40-46 weekdays
static void AlarmButtons(std::vector<std::pair<D2D1_RECT_F, int>>& b)
{
    if (g_ringFrom)
    {
        b.push_back({ D2D1::RectF(60, 144, 126, 178), 0 });
        b.push_back({ D2D1::RectF(134, 144, 200, 178), 5 });
        return;
    }
    b.push_back({ D2D1::RectF(40, 16, 130, 72), 3 });
    b.push_back({ D2D1::RectF(130, 16, 220, 72), 4 });
    for (int k = 0; k < 7; k++) b.push_back({ D2D1::RectF(32 + k * 28.f, 108, 60 + k * 28.f, 136), 40 + k });
    b.push_back({ D2D1::RectF(60, 144, 200, 178), 0 });
}

static void AlarmClick(int code)
{
    if (code == 0)
    {
        if (g_ringFrom) StopRing();
        else if (g_snooze) g_snooze = 0;
        else { g_alarm.on = !g_alarm.on; SetAlarm(); }
    }
    else if (code == 5) { StopRing(); g_snooze = std::time(nullptr) + 300; }
    else if (code >= 40 && code < 47) { g_alarm.days ^= 1 << (code - 40); SetAlarm(); }
}

static void DrawAlarm(uint32_t accent)
{
    const bool typing = g_minTool == 4;
    const float lit = g_alarm.on || typing || g_ringFrom || g_snooze ? 1.0f : 0.4f;
    auto field = [&](int f, float l, float r)
    {
        wchar_t b[8];
        swprintf_s(b, L"%02d", typing ? g_edit[f] : f ? g_alarm.minute : g_alarm.hour);
        const bool here = typing && g_field == f;
        CText(b, D2D1::RectF(l, 12, r, 80), 46, here || g_ringFrom ? accent : Ink(), lit);
        if (!here) return;
        g_brush->SetColor(D2D1::ColorF(accent, 0.6f));
        g_rt->DrawLine(D2D1::Point2F(l + 14, 76), D2D1::Point2F(r - 14, 76), g_brush, 1.5f);
    };
    field(0, 36, 124);
    CText(L":", D2D1::RectF(120, 12, 140, 76), 46, Ink(), lit);
    field(1, 136, 224);

    std::wstring status = L"未開啟";
    const std::time_t target = g_snooze ? g_snooze : g_alarmNext;
    if (g_ringFrom) status = L"時間到囉";
    else if (target)
    {
        const long long m = std::max<long long>(0, (target - std::time(nullptr) + 59) / 60);
        status = g_snooze ? L"貪睡中，還有 " : L"還有 ";
        if (m >= 1440) status += std::to_wstring(m / 1440) + L" 天 ";
        if (m >= 60) status += std::to_wstring(m / 60 % 24) + L" 小時 ";
        status += std::to_wstring(m % 60) + L" 分";
    }
    CText(status, D2D1::RectF(0, 82, ToolW, 102), 13, Ink(), 0.7f);

    std::vector<std::pair<D2D1_RECT_F, int>> buttons;
    AlarmButtons(buttons);
    for (auto& [r, code] : buttons)
    {
        if (code == 3 || code == 4) continue;
        if (code >= 40)
        {
            const bool on = (g_alarm.days >> (code - 40) & 1) != 0;
            g_brush->SetColor(D2D1::ColorF(on ? accent : Ink(), on ? 0.35f : 0.06f));
            g_rt->FillEllipse(D2D1::Ellipse({ (r.left + r.right) / 2, (r.top + r.bottom) / 2 }, 11, 11), g_brush);
            CText(std::wstring(1, L"日一二三四五六"[code - 40]), r, 12, Ink(), on ? 1.0f : 0.5f);
            continue;
        }
        g_brush->SetColor(D2D1::ColorF(accent, 0.14f));
        g_rt->FillRoundedRectangle(D2D1::RoundedRect(r, 9, 9), g_brush);
        CText(code == 5 ? L"貪睡" : g_ringFrom ? L"停止" : g_snooze ? L"取消貪睡" : g_alarm.on ? L"關閉" : L"開啟", r, 15, Ink(), 1);
    }
}
