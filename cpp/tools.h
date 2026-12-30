// clock, pomodoro, countdown, stopwatch. included by main.cpp before palette.h
#pragma once

constexpr int ToolN = 5; // 4 = alarm
static const wchar_t* ToolNames[ToolN] = { L"時鐘", L"番茄鐘", L"倒數", L"碼表", L"鬧鐘" };
static int ToolH[ToolN] = { 116, 184, 188, 144, 188 };
static const int ClockH[15] = { 116, 200, 200, 128, 116, 188, 128, 144, 144, 200, 144, 240, 144, 240, 212 }; // 4-14 are in clocks.h
static int g_clockStyle = 0;
static bool g_h12 = false;
static int ClockHour(const SYSTEMTIME& t) { return g_h12 ? (t.wHour % 12 ? t.wHour % 12 : 12) : t.wHour; }
constexpr int ToolW = 260;

struct Tool
{
    HWND hwnd = nullptr;
    bool running = false;
    ULONGLONG start = 0, acc = 0, rung = 0;
    int rings = 0;
    bool over = false;
    long long shown = -1; // what the timer last drew
};
static Tool g_tool[ToolN];
static bool g_startAway[ToolN]{}; // at start-up: this one was put away, open it unseen
static bool ToolOn(int i) { return g_tool[i].hwnd != nullptr; }
static bool ToolHour12() { return g_h12; }
static int g_size[ToolN][2]{}; // logical width, height; 0 = natural size
static int g_corner = -1;  // corner being dragged: bit 0 right, bit 1 bottom
static RECT g_from{};      // window and mouse when that drag began
static POINT g_at{};

// the content keeps its design shape: scaled to fit and centred in the window
struct Fit { float z, x, y; };
static Fit FitOf(HWND hwnd, int i)
{
    RECT rc;
    GetClientRect(hwnd, &rc);
    float k = 96.0f / GetDpiForWindow(hwnd), w = rc.right * k, h = rc.bottom * k;
    float z = std::min(w / ToolW, h / ToolH[i]);
    return { z, (w - ToolW * z) / 2, (h - ToolH[i] * z) / 2 };
}
struct ToolCfg { int on[ToolN]; int x[ToolN], y[ToolN]; int count; };
static ToolCfg g_cfg{ { 0, 0, 0, 0, 0 }, { 80, 360, 640, 920, 1200 }, { 80, 80, 80, 80, 80 }, 300 };
struct OldCfg { int on[4]; int x[4], y[4]; int count; }; // tools.dat keeps its four-tool shape
struct AlarmWin { int on, x, y; }; // the alarm window, kept apart: tools.dat holds only four
static std::wstring AlarmWinFile() { return SizeSetting(L"alarmwin.dat"); }
static int g_phase = 0, g_done = 0; // pomodoro: 0 focus, 1 short break, 2 long break

static void AddWidgets(std::vector<HWND>& list); // widgets.h: hidden and kept on the desktop with the tools
static std::vector<HWND> ToolWindows()
{
    std::vector<HWND> list;
    for (auto& t : g_tool)
        if (t.hwnd) list.push_back(t.hwnd);
    AddWidgets(list);
    return list;
}

static void SaveTools();

// in widgets.h: the widgets behave like the tools
static void RememberWidgets();
static void SetWidgetBox(HWND hwnd, const RECT& r);
static void HopWidgets(int k, std::vector<Hop>& hops);
static void KeepWidgets();

// after a push or swap, keep where the tools ended up
static void RememberTools()
{
    for (auto& item : g_items)
        for (int i = 0; i < ToolN; i++)
            if (g_tool[i].hwnd == item.hwnd)
            {
                g_cfg.x[i] = item.goal.x;
                g_cfg.y[i] = item.goal.y;
            }
    SaveTools();
    RememberWidgets();
}

static std::wstring ToolFile()
{
    std::wstring s = LookFile();
    return s.substr(0, s.rfind(L'\\')) + L"\\tools.dat";
}
static void SaveTools()
{
    OldCfg old{};
    for (int i = 0; i < 4; i++) { old.on[i] = g_cfg.on[i]; old.x[i] = g_cfg.x[i]; old.y[i] = g_cfg.y[i]; }
    old.count = g_cfg.count;
    std::ofstream(ToolFile().c_str(), std::ios::binary).write(reinterpret_cast<const char*>(&old), sizeof(old));
    const AlarmWin w{ g_cfg.on[4], g_cfg.x[4], g_cfg.y[4] };
    std::ofstream(AlarmWinFile().c_str(), std::ios::binary).write(reinterpret_cast<const char*>(&w), sizeof(w));
}

static ULONGLONG Elapsed(const Tool& t) { return t.acc + (t.running ? GetTickCount64() - t.start : 0); }
static int g_pomo[3] = { 25, 5, 15 }; // minutes; wheel changes the current phase
static std::wstring PomoFile()
{
    std::wstring s = LookFile();
    return s.substr(0, s.rfind(L'\\')) + L"\\pomo.dat";
}
static long long TotalMs(int i)
{
    return i == 1 ? g_pomo[g_phase] * 60000LL : g_cfg.count * 1000LL;
}

static std::wstring TimeText(long long sec)
{
    wchar_t b[32];
    if (sec >= 3600) swprintf_s(b, L"%02lld:%02lld:%02lld", sec / 3600, sec / 60 % 60, sec % 60);
    else swprintf_s(b, L"%02lld:%02lld", sec / 60, sec % 60);
    return b;
}

static int Presets[4] = { 180, 300, 600, 1500 }; // seconds, 0 = empty slot; Shift+click stores the current time
static int g_presetHover = -1; // countdown preset under the mouse
static int g_toolPan = -1;     // tool whose picture is being Ctrl+dragged
static POINT g_toolPanAt{};
static int g_barTool = -1;     // tool showing its corner button
static int g_barHot = 0;       // the corner button under the mouse: 30 new, 31 pin, 32 more, 9 hide, 33 colour, 8 remove picture
static int g_toolMore = -1;    // tool whose "..." row is open
static bool g_toolPin[ToolN]{};
static std::wstring ToolPinFile() { return SizeSetting(L"toolpin.dat"); }
static int g_press = -1; // countdown preset being held or dragged
static int g_minTool = -1;   // tool whose time is being typed
static int g_edit[2]{};      // minutes, seconds
static int g_field = 0;      // which of the two the keys go to
static bool g_fresh = true;  // the next digit replaces the field
static bool g_changed = false;
static std::wstring PresetText(int sec)
{
    if (sec < 60) return std::to_wstring(sec) + L"秒";
    if (sec % 60 == 0) return std::to_wstring(sec / 60) + L"分";
    wchar_t b[16];
    swprintf_s(b, L"%d:%02d", sec / 60, sec % 60);
    return b;
}
static int PresetCount()
{
    int n = 0;
    while (n < 4 && Presets[n] > 0) n++;
    return n;
}
static int PresetAt(int code) { return code >= 10 && code < 14 ? code - 10 : code >= 20 && code < 24 ? code - 20 : -1; }

#include "sound.h"
#include "tools_draw.h"
#include "tools_actions.h"
#include "tools_proc.h"
