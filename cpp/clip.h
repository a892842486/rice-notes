// clipboard drawer: recent texts, shown in the command palette (Ctrl+Alt+C).
// only pinned ones are written to disk. included by main.cpp before palette.h
#pragma once

struct Clip { std::wstring text; bool pinned = false; };
static std::vector<Clip> g_clips; // newest first
static bool g_clipPaused = false, g_clipMode = false, g_clipWanted = false; // mode: what the palette is showing
static HWND g_clipHost = nullptr;
static int g_clipTries = 0;
constexpr size_t ClipKeep = 30, ClipLongest = 20000; // unpinned entries, characters each

static void OpenClips(); // in palette.h

static std::wstring ClipFile()
{
    std::wstring s = LookFile();
    return s.substr(0, s.rfind(L'\\')) + L"\\clips.dat";
}

static void SaveClips()
{
    std::ofstream f(ClipFile().c_str(), std::ios::binary);
    f.write(reinterpret_cast<const char*>(&g_clipPaused), sizeof(g_clipPaused));
    for (const Clip& c : g_clips)
    {
        if (!c.pinned) continue;
        const uint32_t n = static_cast<uint32_t>(c.text.size());
        f.write(reinterpret_cast<const char*>(&n), sizeof(n));
        f.write(reinterpret_cast<const char*>(c.text.data()), n * sizeof(wchar_t));
    }
}

static void LoadClips()
{
    std::ifstream f(ClipFile().c_str(), std::ios::binary);
    if (!f.read(reinterpret_cast<char*>(&g_clipPaused), sizeof(g_clipPaused))) return;
    uint32_t n = 0;
    while (f.read(reinterpret_cast<char*>(&n), sizeof(n)) && n <= ClipLongest)
    {
        std::wstring s(n, L'\0');
        if (!f.read(reinterpret_cast<char*>(s.data()), n * sizeof(wchar_t))) break;
        g_clips.push_back({ s, true });
    }
}

// password managers mark what must not be remembered
static bool ClipPrivate()
{
    static const UINT skip = RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
    static const UINT ignore = RegisterClipboardFormatW(L"Clipboard Viewer Ignore");
    static const UINT history = RegisterClipboardFormatW(L"CanIncludeInClipboardHistory");
    if (IsClipboardFormatAvailable(skip) || IsClipboardFormatAvailable(ignore)) return true;
    bool no = false;
    if (HANDLE mem = GetClipboardData(history))
        if (auto v = static_cast<const DWORD*>(GlobalLock(mem)))
        {
            no = *v == 0;
            GlobalUnlock(mem);
        }
    return no;
}

static void ClipRead()
{
    if (g_clipPaused) return;
    if (!OpenClipboard(g_clipHost)) // whoever copied may still hold it: look again shortly
    {
        if (++g_clipTries < 5) SetTimer(g_clipHost, 1, 100, nullptr);
        return;
    }
    std::wstring s;
    if (!ClipPrivate())
        if (HANDLE mem = GetClipboardData(CF_UNICODETEXT))
            if (auto text = static_cast<const wchar_t*>(GlobalLock(mem)))
            {
                s.assign(text, wcsnlen(text, GlobalSize(mem) / sizeof(wchar_t)));
                GlobalUnlock(mem);
            }
    CloseClipboard();
    if (s.size() > ClipLongest || s.find_first_not_of(L" \r\n\t\u3000") == std::wstring::npos) return;
    auto same = std::find_if(g_clips.begin(), g_clips.end(), [&](const Clip& c) { return c.text == s; });
    const bool pinned = same != g_clips.end() && same->pinned;
    if (same != g_clips.end()) g_clips.erase(same);
    g_clips.insert(g_clips.begin(), { s, pinned });
    size_t loose = 0;
    for (size_t i = 0; i < g_clips.size(); i++)
        if (!g_clips[i].pinned && ++loose > ClipKeep) { g_clips.erase(g_clips.begin() + i); break; }
}

// copy, then paste into the program that gets the focus once the palette has gone
static void ClipPaste(const std::wstring& s)
{
    QuickCopy(g_clipHost, s);
    SetTimer(g_clipHost, 2, 150, nullptr);
}

static void ClipSoon() { SetTimer(g_clipHost, 3, 200, nullptr); } // from the palette itself

static LRESULT CALLBACK ClipProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_CLIPBOARDUPDATE) { g_clipTries = 0; ClipRead(); return 0; }
    if (msg == WM_HOTKEY) { OpenClips(); return 0; }
    if (msg == WM_TIMER)
    {
        KillTimer(hwnd, wp);
        if (wp == 1) ClipRead();
        if (wp == 3) OpenClips();
        if (wp == 2)
        {
            DWORD who = 0;
            GetWindowThreadProcessId(GetForegroundWindow(), &who);
            if (who && who != GetCurrentProcessId()) // otherwise it just stays copied
            {
                INPUT key[4]{};
                const WORD vk[4] = { VK_CONTROL, 'V', 'V', VK_CONTROL };
                for (int i = 0; i < 4; i++)
                {
                    key[i].type = INPUT_KEYBOARD;
                    key[i].ki.wVk = vk[i];
                    if (i > 1) key[i].ki.dwFlags = KEYEVENTF_KEYUP;
                }
                SendInput(4, key, sizeof(INPUT));
            }
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void InitClips()
{
    LoadClips();
    WNDCLASSW wc{};
    wc.hInstance = g_instance;
    wc.lpfnWndProc = ClipProc;
    wc.lpszClassName = L"RiceClip";
    RegisterClassW(&wc);
    g_clipHost = CreateWindowExW(0, L"RiceClip", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, g_instance, nullptr);
    if (!g_clipHost) return;
    AddClipboardFormatListener(g_clipHost);
}
