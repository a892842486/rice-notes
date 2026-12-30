static D2D1_POINT_2F PanelPoint(HWND hwnd, POINT client)
{
    float k = 96.0f / GetDpiForWindow(hwnd);
    return D2D1::Point2F(client.x * k, client.y * k);
}

// the last item wins: tool rows lie on their cards
static int PanelHit(HWND hwnd, POINT client, D2D1_RECT_F* at = nullptr)
{
    D2D1_POINT_2F m = PanelPoint(hwnd, client);
    auto items = BuildPanel().items;
    for (auto i = items.rbegin(); i != items.rend(); ++i)
    {
        const D2D1_RECT_F& r = i->first;
        if (m.x >= r.left && m.x < r.right && m.y >= r.top && m.y < r.bottom)
        {
            if (at) *at = r;
            return i->second;
        }
    }
    return -1;
}

static bool CardRect(int i, D2D1_RECT_F& out)
{
    for (auto& [r, code] : BuildPanel().items)
        if (code == 100 + i) { out = r; return true; }
    return false;
}

// after any change of looks: everything on screen follows
static void RepaintAll()
{
    for (auto& n : g_notes)
        if (IsWindowVisible(n->hwnd))
        {
            Blur(n->hwnd, 3); // Blur() switches it off outside acrylic
            Paint(*n);
        }
    for (HWND tool : ToolWindows()) Blur(tool, 3);
    if (g_panel) Blur(g_panel, 3);
    PaintTools();
    PaintPanel();
}

static void Slide(HWND hwnd, int x)
{
    for (auto& [r, code] : BuildPanel().items)
    {
        if (code != (g_slide == 5 ? 89 : g_slide == 8 ? 16 : g_slide == 9 ? 17 : g_slide >= 6 ? g_slide + 22 : 95 + g_slide)) continue;
        float from, to;
        SlideTrack(r, from, to);
        float part = std::clamp((x * 96.0f / GetDpiForWindow(hwnd) - from) / (to - from), 0.0f, 1.0f);
        int value = SlideMin(g_slide) + static_cast<int>(std::lround(part * (SlideMax(g_slide) - SlideMin(g_slide))));
        if (value == *SlideValue(g_slide)) return;
        *SlideValue(g_slide) = value;
        if (g_slide >= 6) { RefreshBar(); PaintPanel(); return; }
        if (g_slide == 2) { PaintPanel(); return; } // softening the picture is slow: done on release
        if (g_slide == 3) ApplyFont(GetDpiForSystem() / 96.0f);
        RepaintAll();
        return;
    }
}

static NoteFolder* Named()
{
    for (NoteFolder& d : g_folders)
        if (d.id == g_naming) return &d;
    return nullptr;
}
static void EndNaming()
{
    if (!g_naming) return;
    if (NoteFolder* d = Named(); d && d->name.empty()) d->name = L"資料夾";
    g_naming = 0;
    g_nameComp.clear();
    SaveFolders();
}
// typing a folder's name, input method included
static bool NameKey(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    NoteFolder* d = Named();
    if (!d) return false;
    auto add = [&](const std::wstring& s)
    {
        if (g_nameFresh) d->name.clear();
        g_nameFresh = false;
        d->name += s;
        if (d->name.size() > 12) d->name.resize(12);
    };
    if (msg == WM_KEYDOWN)
    {
        if (wp == VK_RETURN || wp == VK_ESCAPE) { EndNaming(); PaintPanel(); }
        return true;
    }
    if (msg == WM_CHAR)
    {
        if (wp == VK_BACK)
        {
            if (!d->name.empty()) d->name.pop_back();
            g_nameFresh = false;
        }
        else if (wp >= 32 && wp != 127) add(std::wstring(1, static_cast<wchar_t>(wp)));
    }
    else if (msg == WM_IME_COMPOSITION)
    {
        if (HIMC imc = ImmGetContext(hwnd))
        {
            if (lp & GCS_RESULTSTR) add(ImeString(imc, GCS_RESULTSTR));
            g_nameComp = ImeString(imc, GCS_COMPSTR);
            ImmReleaseContext(hwnd, imc);
        }
    }
    else if (msg == WM_IME_ENDCOMPOSITION) g_nameComp.clear();
    else if (msg != WM_IME_STARTCOMPOSITION) return false;
    PaintPanel();
    return true;
}

// finish composing and leave the card
static void StopWriting()
{
    EndNaming();
    if (Note* n = Writing())
    {
        if (!n->comp.empty() && g_panel)
            if (HIMC imc = ImmGetContext(g_panel))
            {
                ImmNotifyIME(imc, NI_COMPOSITIONSTR, CPS_COMPLETE, 0);
                ImmReleaseContext(g_panel, imc);
            }
        n->comp.clear();
        n->compCaret = 0;
        n->anchor = n->caret;
        Paint(*n);
        Save();
    }
    g_write = nullptr;
}

static void Solo(HWND hwnd, bool alone); // in main.cpp

static void ShowNote(Note& n, bool show)
{
    if (!show) { ShowWindow(n.hwnd, SW_HIDE); return; }
    Solo(n.hwnd, true); // on its own: raising a desktop-owned window brings all the others with it
    ShowWindow(n.hwnd, SW_SHOWNA);
    // a panel that is not on top stays above the note it just showed
    const HWND after = n.pin ? HWND_TOPMOST : g_panel && g_pc.pin == 2 ? g_panel : HWND_TOP;
    SetWindowPos(n.hwnd, after, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    Paint(n);
}

static void CycleView()
{
    auto onScreen = []
    {
        std::vector<HWND> list;
        for (auto& n : g_notes)
            if (IsWindowVisible(n->hwnd)) list.push_back(n->hwnd);
        return list;
    };
    if (onScreen() != g_viewLeft) g_view = 0; // some were switched one by one since: start over
    if (g_view == 0)
    {
        g_viewShown = onScreen();
        if (g_viewShown.size() == g_notes.size()) g_view = 1; // all showing already: this click hides
    }
    for (auto& n : g_notes)
        ShowNote(*n, g_view == 0 || (g_view == 2 && std::find(g_viewShown.begin(), g_viewShown.end(), n->hwnd) != g_viewShown.end()));
    g_view = (g_view + 1) % 3;
    g_viewLeft = onScreen();
}

static void ResetLooks() // looks only: notes, pictures and time tools stay as they are
{
    g_look = Look{};
    for (size_t i = 0; i < g_labels.size(); i++)
        if (g_labels[i] == L"芫荽") g_look.font = static_cast<int>(i);
    SaveLook();
    g_textSize = 20;
    SaveTextSize();
    g_barSize = 50;
    SaveBarSize();
    ApplyFont(GetDpiForSystem() / 96.0f);
    g_bg = BgCfg{};
    g_mode = 0;
    SaveBg();
    LoadPicture();
    g_toolColor = 1;
    std::ofstream(ToolColorFile().c_str(), std::ios::binary).put(static_cast<char>(g_toolColor));
    g_pc.size = 1;
    g_pc.color = 2;
    SavePanel();
    ResetBehave();
}

// keep the panel while something else briefly takes the focus
template <class F> static void KeepFocus(F action)
{
    g_keepPanel = true;
    action();
    SetForegroundWindow(g_panel);
    g_keepPanel = false;
}

// the small row on a card: 0 next colour, 4 size, 5 show / hide, 6 pin, 7 picture; 8 trash (side strip)
static void CardAction(Note& n, int a)
{
    if (a == 0) { n.color = static_cast<uint8_t>((n.color + 1) % 4); Paint(n); Save(); }
    else if (a == 4) BarClick(n, 2);
    else if (a == 5) ShowNote(n, !IsWindowVisible(n.hwnd));
    else if (a == 6) { Solo(n.hwnd, true); BarClick(n, 3); }
    else if (a == 7 && !n.picName.empty()) DropNotePicture(n); // click again to choose another
    else if (a == 7)
    {
        wchar_t file[MAX_PATH]{};
        OPENFILENAMEW o{ sizeof(o) };
        o.hwndOwner = g_panel;
        o.lpstrFilter = L"圖片\0*.jpg;*.jpeg;*.png;*.bmp\0";
        o.lpstrFile = file;
        o.nMaxFile = MAX_PATH;
        o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
        const HWND note = n.hwnd;
        KeepFocus([&] { if (GetOpenFileNameW(&o) && IsWindow(note)) SetNotePicture(n, file); });
    }
    else
    {
        StopWriting();
        g_near = -1;
        KeepFocus([&] { TrashNote(n); });
    }
}

static void EndRecord()
{
    if (g_record < 0) return;
    g_record = -1;
    RegisterKeys();
}
// show the whole folder, or put it all away if any of it is up
static void FolderEye()
{
    const bool up = std::any_of(g_notes.begin(), g_notes.end(),
        [](auto& n) { return n->folder == g_folderSel && IsWindowVisible(n->hwnd) != 0; });
    for (auto& n : g_notes)
        if (n->folder == g_folderSel) ShowNote(*n, !up);
}

static void FolderPick(int code)
{
    const int i = code - 8001;
    const bool folder = i >= 0 && i < static_cast<int>(g_folders.size());
    const bool again = folder && g_folders[i].id == g_folderSel;
    StopWriting();
    if (code >= 8300 && g_folderSel) // the right-click row
    {
        if (code == 8304) KeepFocus([] { FolderEye(); });
        else
        {
            const int pick = code == 8305 ? 0 : code - 8299; // 8305: back to the notes' own colours
            for (NoteFolder& d : g_folders)
                if (d.id == g_folderSel) d.color = d.color == pick ? 0 : pick; // again = none
        }
        SaveFolders();
        RepaintAll();
        PaintPanel();
        return;
    }
    g_folderMenu = 0;
    if (code == 8000) g_folderSel = 0;
    else if (code == 8100 && g_folders.size() < 12)
    {
        int id = 1;
        for (const NoteFolder& d : g_folders) id = std::max(id, d.id + 1);
        g_folders.push_back({ id, L"資料夾" });
        g_folderSel = g_naming = id;
        g_nameFresh = true;
        SaveFolders();
    }
    else if (code == 8200 && g_folderSel)
    {
        if (!g_sureFolder) g_sureFolder = true;
        else // the notes stay, only the folder goes
        {
            for (auto& n : g_notes)
                if (n->folder == g_folderSel) n->folder = 0;
            std::erase_if(g_folders, [](const NoteFolder& d) { return d.id == g_folderSel; });
            g_folderSel = 0;
            g_sureFolder = false;
            SaveFolders();
            Save();
            RepaintAll();
        }
    }
    else if (again) { g_naming = g_folderSel; g_nameFresh = true; }
    else if (folder) g_folderSel = g_folders[i].id;
    PaintPanel();
}

static void Pick(int code)
{
    if (code < 0 || code == 16 || code == 17 || code == 28 || code == 29 || code == 89 || (code >= 95 && code < 1000)) return; // sliders and cards are handled by the mouse
    if (code != 70) g_sure = false;
    if (code != 3001) g_sureBin = false;
    if (code != 8200) g_sureFolder = false;
    if (code >= 8000) { FolderPick(code); return; }
    EndNaming();

    if (code >= 6000)
    {
        KeepFocus([&] { SetClock(code - 6000); });
        PaintPanel();
        return;
    }
    if (code >= 5000)
    {
        const int i = code - 5000;
        if (g_sureItem != i) g_sureItem = i;
        else
        {
            DeleteTrashed(i);
            g_sureItem = g_over = -1;
        }
        PaintPanel();
        return;
    }
    if (code >= 4000)
    {
        const size_t i = code - 4000;
        g_over = -1;
        if (i < g_notes.size()) CardAction(*g_notes[i], 8);
        PaintPanel();
        return;
    }
    if (code >= 3000)
    {
        if (code == 3000)
        {
            StopWriting();
            size_t before = g_notes.size();
            KeepFocus([] { NewNote(Note{}); });
            if (g_notes.size() > before)
            {
                g_write = g_notes.back().get();
                g_cardScroll = 0;
                g_write->folder = g_folderSel; // born in the folder being looked at
                Save();
            }
        }
        else if (code == 3001)
        {
            if (!g_sureBin) g_sureBin = true;
            else { g_sureBin = false; ClearTrash(); }
        }
        else if (code == 3010) { if (g_folders.empty()) CycleView(); else FolderEye(); }
        else if (code <= 3015) // notes and time tools, bouncing together; a folder: only its notes
        {
            g_scope = g_folderSel ? g_folderSel : g_folders.empty() ? 0 : -1; // -1: unfiled notes and the tools
            SizeAll(code - 3011);
            g_scope = 0;
        }
        else if (code <= 3023) Tidy(code - 3020);
        else if (code == 3024) FillAll();
        else UndoLayout();
        PaintPanel();
        return;
    }
    if (code >= 2000)
    {
        const size_t i = (code - 2000) / 10;
        if (i < g_notes.size()) CardAction(*g_notes[i], (code - 2000) % 10);
        PaintPanel();
        return;
    }
    if (code >= 1000) // back from the trash, the panel stays open
    {
        KeepFocus([&] { Restore(code - 1000); });
        PaintPanel();
        return;
    }
    if (code == 93) { PostMessageW(g_panel, WM_CLOSE, 0, 0); return; }
    if (code == 92) // stay on top, or let other windows cover the panel
    {
        g_pc.pin = g_pc.pin != 2 ? 2 : 1;
        SetWindowPos(g_panel, g_pc.pin != 2 ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        SavePanel();
        PaintPanel();
        return;
    }
    if ((code >= 55 && code <= 59) || (code >= 45 && code <= 47))
    {
        g_record = code >= 55 ? code - 55 : code - 40;
        DropKeys(); // or the old combination would fire instead of being recorded
        PaintPanel();
        return;
    }
    EndRecord();
    if (code == 18) { SetRenameMenu(!RenameMenuOn()); PaintPanel(); return; }
    if (code == 19) { g_zonesOn = !g_zonesOn; SaveZones(); ZoneHook(); PaintPanel(); return; }
    if (code == 71) { g_zoneLayout = (g_zoneLayout + 1) % 4; SaveZones(); PaintPanel(); return; }
    if (code == 15) { SetBarPicture(L""); PaintPanel(); return; }
    if (code == 14)
    {
        wchar_t file[MAX_PATH]{};
        OPENFILENAMEW o{ sizeof(o) };
        o.hwndOwner = g_panel;
        o.lpstrFilter = L"圖片\0*.jpg;*.jpeg;*.png;*.bmp\0";
        o.lpstrFile = file;
        o.nMaxFile = MAX_PATH;
        o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
        KeepFocus([&] { if (GetOpenFileNameW(&o)) SetBarPicture(file); });
        PaintPanel();
        return;
    }
    if (code >= 24 && code <= 27) { SetBarLook(code - 24); PaintPanel(); return; }
    if (code == 62 || code == 63)
    {
        if (code == 62)
        {
            g_taskbar = !g_taskbar;
            KeepFocus([] { for (auto& n : g_notes) ApplyTaskbar(n->hwnd); });
        }
        else g_palOn = !g_palOn;
        SaveSys();
        RegisterKeys();
        PaintPanel();
        return;
    }
    if (code >= 85 && code <= 88)
    {
        if (code == 88) OpenPalette();
        else SysToggle(code - 85);
        PaintPanel();
        return;
    }
    if (code == 60)
    {
        std::wstring dir = LookFile();
        dir = dir.substr(0, dir.rfind(L'\\')) + L"\\backup";
        CreateDirectoryW(dir.c_str(), nullptr);
        ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    if (code == 72 || code == 73) return; // only text
    if (code == 68 || code == 69) // the tray does the work, as its menu does
    {
        if (HWND tray = FindWindowW(L"RiceTray", nullptr)) PostMessageW(tray, code == 68 ? WM_APP + 3 : WM_APP + 1, 0, 0);
        return;
    }
    if (code == 61)
    {
        StopWriting();
        g_tab = 3;
        g_scroll = g_scrollTo = g_scrollV = 0;
        g_near = g_over = -1;
        PaintPanel();
        return;
    }
    if (code == 78 || (code >= 80 && code <= 84))
    {
        if (code == 78) ToggleHour12();
        else KeepFocus([&] { ToggleTool(code - 80); });
        PaintPanel();
        return;
    }
    if (code >= 90)
    {
        StopWriting();
        g_tab = code == 94 ? 2 : code - 90;
        g_scroll = g_scrollTo = g_scrollV = 0;
        g_near = -1;
        if (g_tab == 0) ReloadFonts(); // picks up fonts just added to the folder
        PaintPanel();
        return;
    }
    if (code >= 74) { g_pc.color = code - 74; SavePanel(); PaintPanel(); return; }
    if (code >= 64 && code < 68) { g_pc.size = code - 64; SavePanel(); PaintPanel(); return; }
    if (code == 70)
    {
        if (!g_sure) { g_sure = true; PaintPanel(); return; }
        g_sure = false;
        ResetLooks();
    }
    else if (code == 53 || code == 54) KeepFocus([&] { PickBg(code == 53 ? 3 : 2, g_panel); });
    else if (code >= 50)
    {
        const int mode[3] = { 1, 0, 2 };
        g_mode = mode[code - 50];
        SaveBg();
        LoadPicture();
    }
    else if (code == 49)
    {
        ShellExecuteW(nullptr, L"open", ExtractFonts().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    else if (code >= 30)
    {
        g_look.font = code - 31;
        ApplyFont(GetDpiForSystem() / 96.0f);
        SaveLook();
    }
    else if (code >= 20) { g_look.tone = code - 20; SaveLook(); }
    else if (code >= 10 && g_tab == 1 && g_folderSel) // just the folder's notes
    {
        for (auto& n : g_notes)
            if (n->folder == g_folderSel) n->color = static_cast<uint8_t>(code - 10);
        Save();
    }
    else if (code >= 10) // every note and time tool takes this colour
    {
        g_toolColor = code - 10;
        std::ofstream(ToolColorFile().c_str(), std::ios::binary).put(static_cast<char>(g_toolColor));
        for (auto& n : g_notes)
            if (g_tab != 1 || !n->folder) n->color = static_cast<uint8_t>(code - 10); // filed ones keep theirs
        Save();
    }
    else { g_look.theme = code; SaveLook(); }
    RepaintAll();
}

// typing in a card goes through the note itself, so every editing rule is shared
static bool CardKey(UINT msg, WPARAM wp, LPARAM lp)
{
    Note* n = Writing();
    if (!n) return false;
    if (msg == WM_KEYDOWN)
    {
        const bool ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0;
        if (wp == VK_ESCAPE) { StopWriting(); PaintPanel(); return true; }
        if (ctrl && (wp == 'N' || wp == 'W' || wp == 'P')) return true;
        if (wp == VK_UP || wp == VK_DOWN || wp == VK_HOME || wp == VK_END) // by the card's own lines
        {
            D2D1_RECT_F r;
            const int i = static_cast<int>(std::find_if(g_notes.begin(), g_notes.end(),
                [&](auto& p) { return p.get() == n; }) - g_notes.begin());
            if (!CardRect(i, r)) return true;
            const float width = TextArea(r).right - TextArea(r).left;
            if (IDWriteTextLayout* layout = CardLayout(*n, width))
            {
                float x = 0, y = 0;
                DWRITE_HIT_TEST_METRICS m{};
                layout->HitTestTextPosition(static_cast<UINT32>(n->caret), FALSE, &x, &y, &m);
                layout->Release();
                y += wp == VK_UP ? -m.height / 2 : wp == VK_DOWN ? m.height * 1.5f : m.height / 2;
                if (wp == VK_HOME) x = 0;
                if (wp == VK_END) x = width;
                n->caret = CardPoint(*n, width, x, y);
                if (!shift) n->anchor = n->caret;
            }
        }
        else SendMessageW(n->hwnd, msg, wp, lp);
    }
    else SendMessageW(n->hwnd, msg, wp, lp);
    g_follow = true;
    PaintPanel();
    return true;
}

// which note's card an item belongs to (card, its tool row, its trash strip), or -1
static int CardOf(int code)
{
    const int i = code >= 100 && code < 1000 ? code - 100 : code >= 2000 && code < 3000 ? (code - 2000) / 10
        : code >= 4000 && code < 5000 ? code - 4000 : -1;
    return i < static_cast<int>(g_notes.size()) ? i : -1;
}

// closing the panel must not let Windows pick one of the notes (that lifts all of them):
// hand the focus back to whatever program was in front before
static HWND g_outside = nullptr;
static void CALLBACK OutsideSeen(HWINEVENTHOOK, DWORD, HWND h, LONG, LONG, DWORD, DWORD)
{
    wchar_t name[64]{};
    GetClassNameW(h, name, 64);
    if (!wcscmp(name, L"Shell_TrayWnd") || !wcscmp(name, L"NotifyIconOverflowWindow")
        || !wcscmp(name, L"TopLevelWindowOverflowXamlIsland")) return; // the taskbar itself
    g_outside = h;
}
// focusing a window raises it: would that bury something of ours that is in front of it now?
static bool WouldCover(HWND to, HWND leaving)
{
    RECT under, r, both;
    GetWindowRect(to, &under);
    for (HWND up = GetWindow(to, GW_HWNDPREV); up; up = GetWindow(up, GW_HWNDPREV))
    {
        DWORD who = 0;
        GetWindowThreadProcessId(up, &who);
        if (up == leaving || who != GetCurrentProcessId() || !IsWindowVisible(up)
            || (GetWindowLongPtrW(up, GWL_EXSTYLE) & WS_EX_TOPMOST)) continue;
        GetWindowRect(up, &r);
        if (IntersectRect(&both, &under, &r)) return true;
    }
    return false;
}
// where the focus goes when one of our windows leaves: the program used before, unless raising it
// would cover our windows; then the taskbar. Never one of the notes
static HWND FocusHome(HWND leaving)
{
    const HWND to = g_outside;
    if (to && IsWindow(to) && IsWindowVisible(to) && !IsIconic(to) && !WouldCover(to, leaving)) return to;
    return FindWindowW(L"Shell_TrayWnd", nullptr);
}
static void GiveBack()
{
    if (!g_panel || GetForegroundWindow() != g_panel) return;
    g_keepPanel = true;
    SetForegroundWindow(FocusHome(g_panel));
    g_keepPanel = false;
}

