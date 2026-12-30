// RiceNotes C++ - step 2a: multiple notes + saving
#define NOMINMAX
#include <windows.h>
#include <imm.h>
#include <shellapi.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")
#include <d2d1.h>
#include <dwrite.h>
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <vector>

struct AccentPolicy { int State; int Flags; DWORD GradientColor; int AnimationId; };
struct CompositionData { int Attribute; void* Data; SIZE_T Size; };
using SetCompositionFn = BOOL(WINAPI*)(HWND, CompositionData*);

struct Picture { std::vector<DWORD> px; int w = 0, h = 0; float dx = 0, dy = 0, zoom = 1, dim = 0.45f; float blur = 0; std::vector<DWORD> sharp; }; // dx, dy: share of the box; dim: toward the theme; sharp: unblurred copy

struct Note
{
    HWND hwnd = nullptr;
    bool panning = false;   // Ctrl+dragging the picture
    POINT panAt{};
    std::wstring picName;   // file in pics\, empty = no picture
    Picture pic;
    int x = 200, y = 200;
    std::wstring text;      // committed text
    std::wstring comp;      // text still being composed by the IME
    size_t caret = 0;       // position in text
    size_t anchor = 0;      // other end of the selection (== caret: none)
    size_t compCaret = 0;   // position in comp
    std::vector<uint8_t> style; // per character: 1 bold, 2 italic, 4 underline, 8 strike
    int pen = -1;           // style for the next typed text, -1 = same as before the caret
    float scroll = 0;
    float scrollTo = 0, scrollV = 0, most = 0; // springy wheel, and how far it can go
    bool gliding = false;
    bool follow = false;    // scroll to the caret on next paint
    std::vector<std::pair<std::wstring, std::vector<uint8_t>>> undo;
    ULONGLONG lastEdit = 0;
    uint8_t color = 1;      // accent colour of the theme
    int folder = 0;         // id of its folder, 0 = none
    uint8_t size = 0;       // index into NoteSizes
    int cw = 0, ch = 0;     // hand-dragged size (at 96 dpi), 0 = use size
    bool pin = false;       // always on top
    bool bar = false;       // hover toolbar showing
    int hot = -1;           // toolbar button under the mouse
    bool more = false;      // the ... menu is open
    POINT home{};           // where it was before the double-click zoom
    bool hush = false;      // typing: keep the toolbar away until the mouse moves
    POINT hushAt{};
    bool big = false;       // zoomed by double-click (not saved)
    bool low = false;       // mouse near the bottom: the text style bar shows
    uint8_t away = 0;       // at start-up: 0 shown, 1 hidden, 2 hidden by "hide all"
};
constexpr float TopPad = 13, BottomPad = 8; // text margins above and below (sides are 18)
static const int NoteSizes[5][2] = { { 300, 260 }, { 240, 360 }, { 440, 160 }, { 440, 260 }, { 440, 420 } };
constexpr UINT_PTR BarTimer = 3;
static int NoteW(const Note& n) { return n.cw ? n.cw : NoteSizes[n.size][0]; }
static int NoteH(const Note& n) { return n.ch ? n.ch : NoteSizes[n.size][1]; }
static bool g_broken = false; // the saved notes could not be read in full

static std::vector<std::unique_ptr<Note>> g_notes;
static HINSTANCE g_instance = nullptr;
static ID2D1DCRenderTarget* g_rt = nullptr;
static ID2D1SolidColorBrush* g_brush = nullptr;
static IDWriteFactory* g_dwrite = nullptr;
static IDWriteTextFormat* g_format = nullptr;
constexpr UINT_PTR SaveTimer = 1;
constexpr uint32_t Magic = 0x334E4352;    // "RCN3": text + styles + colour
constexpr uint32_t StyleMagic = 0x324E4352; // "RCN2"
constexpr uint32_t OldMagic = 0x314E4352; // "RCN1"

#include "look.h"
#include "bg.h"

#include "storage.h"
// ---------- drawing ----------

// state 3 = blur behind, state 0 = off (while moving)
static void Blur(HWND hwnd, int state)
{
    static auto fn = reinterpret_cast<SetCompositionFn>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowCompositionAttribute"));
    if (!fn) return;
    if (g_mode != 0) state = 0; // only acrylic blurs what is behind
    AccentPolicy accent{ state, 0, 0x01000000, 0 };
    CompositionData data{ 19, &accent, sizeof(accent) };
    fn(hwnd, &data);
}

static bool InitText(float scale)
{
    ID2D1Factory* d2d = nullptr;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d2d))) return false;
    auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, // saves memory
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
    if (FAILED(d2d->CreateDCRenderTarget(&props, &g_rt))) return false;
    g_rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    g_rt->CreateSolidColorBrush(D2D1::ColorF(0xE6E9F5), &g_brush);
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(&g_dwrite)))) return false;
    // always smooth the edges: some fonts otherwise come out jagged at this size
    IDWriteRenderingParams* smooth = nullptr;
    if (SUCCEEDED(g_dwrite->CreateCustomRenderingParams(1.8f, 0.5f, 0.0f, DWRITE_PIXEL_GEOMETRY_FLAT,
        DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC, &smooth)))
    {
        g_rt->SetTextRenderingParams(smooth);
        smooth->Release();
    }
    LoadFonts();
    LoadLook();
    LoadBg();
    ApplyFont(scale);
    return g_format != nullptr;
}

#include "text.h"
#include "toolbar.h"
#include "draw.h"
#include "push.h"

#include "picture.h"
#include "hotkeys.h"
#include "taskbar.h"
#include "rename.h"
#include "zones.h"
#include "panel.h"

#include "snap.h"
#include "notewin.h"
#include "tip.h"
#include "resize.h"
#include "trash.h"

#include "edit.h"
#include "noteproc.h"
#include "tools.h"
#include "arrange.h"
#include "install.h"
static void TuckAll();    // below
static void ShowTucked(); // below
#include "shot.h"
#include "quick.h"
#include "clip.h"
#include "widgets.h"
#include "palette.h"

// the system page of the settings: 0 start with Windows, 1 snap, 2 push and swap
static bool SysOn(int k) { return k == 0 ? !!AutoStart() : k == 1 ? g_snap : g_swap; }
static void SysToggle(int k)
{
    if (k == 0) { ToggleAutoStart(); return; }
    (k == 1 ? g_snap : g_swap) = !(k == 1 ? g_snap : g_swap);
    SaveBehave();
}
static void OpenPalette() { TogglePalette(); }


#include "tray.h"
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    if (wcsstr(GetCommandLineW(), L"--rename")) return RunRename(instance); // its own short-lived process
    const bool removing = wcsstr(GetCommandLineW(), L"--uninstall") != nullptr;
    g_mutex = CreateMutexW(nullptr, TRUE, L"RiceNotesCpp.Single"); // two copies would overwrite each other
    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        if (removing) // the running copy saves, asks and quits
            if (HWND tray = FindWindowW(L"RiceTray", nullptr)) PostMessageW(tray, WM_APP + 1, 0, 0);
        return 0;
    }
    if (removing) { UninstallApp(nullptr); return 0; }
    if (IsInstalled()) RegisterUninstall();
    if (IsInstalled() && RenameMenuOn()) SetRenameMenu(true); // point it at this copy

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    g_instance = instance;

    WNDCLASSW wc{};
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.lpszClassName = L"RiceNote";
    RegisterClassW(&wc);

    if (!InitText(GetDpiForSystem() / 96.0f)) return 1;
    // remember the last other program in front, so closing the settings can hand the focus back
    SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, OutsideSeen, 0, 0,
        WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    bool first = GetFileAttributesW(DataFile().c_str()) == INVALID_FILE_ATTRIBUTES;
    Load();
    std::wstring kept;
    if (g_broken && (kept = KeepBroken()).empty())
    {
        // can't even copy it: leave everything untouched rather than save over it
        MessageBoxW(nullptr, L"讀不到便利貼檔案，可能正被其他程式使用。\n檔案沒有被更動，請稍後再打開一次。", L"RiceNotes", MB_OK | MB_ICONWARNING);
        return 0;
    }
    LoadBehave();
    LoadTrash();
    LoadToolPics(); // before the clean-up, so their files count as used
    CleanPictures();
    if (first) Welcome();
    if (g_notes.empty()) g_notes.push_back(std::make_unique<Note>());
    std::string away;
    {
        std::ifstream f(AwayFile().c_str(), std::ios::binary);
        for (char c; f.get(c); ) away += c;
    }
    for (size_t i = 0; i < g_notes.size(); i++)
    {
        Note& n = *g_notes[i];
        n.away = i + ToolN < away.size() ? away[i + ToolN] : 0; // the tools come first
        Open(n);
        if (n.away == 2 && n.hwnd) g_tucked.push_back(n.hwnd);
    }
    for (int i = 0; i < ToolN; i++) g_startAway[i] = i < static_cast<int>(away.size()) && away[i];
    StartTools();
    StartWidgets();
    StartZones();
    InitShot();
    InitClips();
    for (int i = 0; i < ToolN; i++)
    {
        if (g_startAway[i] && away[i] == 2 && g_tool[i].hwnd) g_tucked.push_back(g_tool[i].hwnd);
        g_startAway[i] = false;
    }
    if (first) Save();

    WNDCLASSW tray{};
    tray.lpfnWndProc = TrayProc;
    tray.hInstance = instance;
    tray.lpszClassName = L"RiceTray";
    RegisterClassW(&tray);
    CreateWindowExW(0, L"RiceTray", L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr);

    if (g_broken)
    {
        std::wstring text = L"有些便利貼沒能讀出來。\n原本的檔案已另外留一份：\n" + kept
            + L"\n\nbackup 資料夾裡有每日備份。要打開資料夾看看嗎？";
        if (MessageBoxW(nullptr, text.c_str(), L"RiceNotes", MB_YESNO | MB_ICONWARNING | MB_SETFOREGROUND) == IDYES)
            ShellExecuteW(nullptr, L"open", kept.substr(0, kept.rfind(L'\\')).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    SetTimer(nullptr, 0, 150, StayOnDesktop);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
