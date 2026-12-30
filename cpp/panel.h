// settings panel (right-click a note or tool), laid out like ..\ControlPanel.cs. included by main.cpp after Paint / Blur
#pragma once
#include <map>

static HWND g_panel = nullptr;
static bool g_fromTool = false;  // opened from a time tool: the colour dots are the tools'
static int g_hover = -1;         // item under the mouse
static bool g_sure = false;      // restore defaults was pressed once
static bool g_sureBin = false;   // empty-the-trash was pressed once
static int g_sureItem = -1;      // trash item whose strip was pressed once
static void ResetBehave();       // in main.cpp
static void NewNote(const Note& from);
static void BarClick(Note& n, int button);
static void PaintTools();        // in tools.h
static void SizeAll(int k);      // in tools.h
static std::vector<HWND> ToolWindows(); // in tools.h
static void Tidy(int side);      // in arrange.h
static void FillAll();
static void UndoLayout();
// in trash.h
static int TrashCount();
static std::wstring TrashInfo(size_t i, uint8_t& color);
static void Restore(size_t i);
static void TrashNote(Note& n);
static void ClearTrash();
static void DeleteTrashed(size_t i);
static void DrawClockFace(int style, uint32_t accent); // in tools.h
static void SetClock(int style);
static int ClockStyle();
static int ClockHeight(int style);
// in tools.h
static void ToggleTool(int i);
static bool ToolOn(int i);
static bool ToolHour12();
static void ToggleHour12();
static std::wstring AlarmText();    // in alarm.h
static bool SysOn(int k); // in main.cpp
static bool IsInstalled();          // in install.h
static std::wstring ShortcutFile();
// an installed copy exists (the Start menu shortcut points at it)
static bool HasInstall() { return IsInstalled() || GetFileAttributesW(ShortcutFile().c_str()) != INVALID_FILE_ATTRIBUTES; }
static void SysToggle(int k);
static void OpenPalette();
static std::wstring ImeString(HIMC imc, DWORD kind); // in edit.h; naming a folder needs it here

// the four tools share one accent colour
static int g_toolColor = 1;
static uint32_t ToolSecond() { return T().accent[(g_toolColor + 1) % 4]; }
static std::wstring ToolColorFile()
{
    std::wstring s = LookFile();
    return s.substr(0, s.rfind(L'\\')) + L"\\toolcolor.dat";
}

// the panel's own text size, accent and pin
struct PanelCfg { int size = 1, color = 2, pin = 0; };
static PanelCfg g_pc;
static int g_tab = 0;             // 0 looks, 1 notes
static float g_scroll = 0, g_viewH = 620;
static float g_scrollTo = 0, g_scrollV = 0; // springy wheel
static bool g_gliding = false;
constexpr UINT_PTR ScrollTimer = 4;
static int g_record = -1;         // shortcut waiting for its new keys
static int g_slide = -1;          // slider being dragged
static bool g_keepPanel = false;  // a dialog or a note takes the focus for a moment
constexpr float PanelW = 780, PanelH = 620, PanelL = 78, PanelR = 766;

// note cards
static Note* g_write = nullptr;   // the card being typed in
static float g_cardScroll = 0;
static int g_naming = 0;          // folder whose name is being typed
static std::wstring g_nameComp;   // still being composed by the input method
static bool g_nameFresh = false;  // the first key replaces the old name
static bool g_sureFolder = false; // remove-folder was pressed once
static bool g_follow = false, g_selecting = false, g_dragging = false;
static int g_near = -1;           // card whose tool row is showing
static int g_held = -1;           // card held down
static int g_pan = -1;            // card whose picture is being Ctrl+dragged
static D2D1_POINT_2F g_down{}, g_mouseAt{};

// the eye: 0 show all, 1 hide all, 2 put back
static int g_view = 0;
static std::vector<HWND> g_viewShown;
static std::vector<HWND> g_viewLeft; // what the eye left on screen

// hovering a card grows a trash strip; dropping one onto another makes both fly
static int g_over = -1, g_flyFrom = -1, g_flyTo = -1;
static ULONGLONG g_overAt = 0, g_flyAt = 0;
static D2D1_POINT_2F g_flyDrop{};
constexpr UINT_PTR CardTimer = 5;

// carrying a card over a folder shrinks it; letting go swallows it and the folder bounces
static int g_aim = 0, g_into = -1, g_intoCode = 0; // folder chip aimed at, card going in, its chip
static ULONGLONG g_aimAt = 0, g_intoAt = 0;
static D2D1_POINT_2F g_intoFrom{}, g_intoSize{};
static float g_intoZoom = 1;
constexpr ULONGLONG IntoMs = 360;
static float AimEase()
{
    const float u = std::min(1.0f, (GetTickCount64() - g_aimAt) / 170.0f);
    return 1 - (1 - u) * (1 - u) * (1 - u);
}
static float LiftZoom() // size of the carried card
{
    const float from = g_aim ? 1.04f : 0.26f, to = g_aim ? 0.26f : 1.04f;
    return from + (to - from) * AimEase();
}

// the selection outline slides, with a soft overshoot, from the old choice to the new one
struct Tween { D2D1_RECT_F from, to; ULONGLONG at; };
static std::map<int, Tween> g_tw; // by group
static bool g_twBusy = false;
static int g_twTab = 0;
constexpr UINT_PTR GlideTimer = 6;
static D2D1_RECT_F Slid(int key, D2D1_RECT_F goal, float scroll)
{
    goal.top += scroll;
    goal.bottom += scroll;
    const ULONGLONG now = GetTickCount64();
    Tween& t = g_tw.try_emplace(key, Tween{ goal, goal, 0 }).first->second;
    auto where = [&]
    {
        const float u = std::min(1.0f, (now - t.at) / 340.0f) - 1, e = 1 + u * u * (2.6f * u + 1.6f);
        auto mix = [&](float a, float b) { return a + (b - a) * e; };
        return D2D1::RectF(mix(t.from.left, t.to.left), mix(t.from.top, t.to.top),
            mix(t.from.right, t.to.right), mix(t.from.bottom, t.to.bottom));
    };
    if (std::abs(goal.left - t.to.left) + std::abs(goal.top - t.to.top)
        + std::abs(goal.right - t.to.right) + std::abs(goal.bottom - t.to.bottom) > 0.5f) t = { where(), goal, now };
    if (now - t.at < 340) g_twBusy = true;
    D2D1_RECT_F r = where();
    r.top -= scroll;
    r.bottom -= scroll;
    return r;
}

#include "panel_layout.h"
#include "panel_paint.h"
#include "panel_input.h"
#include "panel_proc.h"
