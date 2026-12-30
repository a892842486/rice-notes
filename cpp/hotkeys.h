// ---------- system settings: taskbar, palette switch, global shortcuts ----------

struct Hot { UINT mod, vk; };
static const Hot HotDefault[8] = { { MOD_CONTROL | MOD_ALT, 'N' }, { MOD_CONTROL | MOD_ALT, 'H' },
    { MOD_CONTROL | MOD_ALT, 'J' }, { MOD_ALT, VK_SPACE }, { MOD_CONTROL | MOD_ALT, 'G' },
    { MOD_CONTROL | MOD_ALT, 'S' }, { MOD_CONTROL | MOD_ALT, 'T' }, { MOD_CONTROL | MOD_ALT, 'C' } }; // shot, text, clipboard
static Hot g_keys[8] = { HotDefault[0], HotDefault[1], HotDefault[2], HotDefault[3], HotDefault[4],
    HotDefault[5], HotDefault[6], HotDefault[7] };
static bool g_taskbar = false, g_palOn = true, g_keyBusy[8]{};

static std::wstring SysFile() { return SizeSetting(L"system.dat"); }
static void SaveSys()
{
    std::ofstream f(SysFile().c_str(), std::ios::binary);
    Put(f, g_taskbar);
    Put(f, g_palOn);
    f.write(reinterpret_cast<const char*>(g_keys), sizeof(g_keys));
    Put(f, true); // marks a file written since the palette moved to Alt+Space
}
static void LoadSys()
{
    std::ifstream f(SysFile().c_str(), std::ios::binary);
    bool bar = false, pal = true;
    Hot key;
    if (!Get(f, bar) || !Get(f, pal)) return;
    g_taskbar = bar;
    g_palOn = pal;
    // one by one: an older file holds fewer keys, and the rest keep their defaults
    for (int i = 0; i < 8 && Get(f, key); i++) g_keys[i] = key;
    // an older file still on the old default follows the new one, once; a chosen key is left alone
    bool moved = false;
    if (!Get(f, moved) && g_keys[3].mod == (MOD_CONTROL | MOD_ALT) && g_keys[3].vk == 'F') g_keys[3] = HotDefault[3];
}
static void DropKeys()
{
    if (HWND tray = FindWindowW(L"RiceTray", nullptr))
        for (int i = 0; i < 8; i++) UnregisterHotKey(tray, 11 + i);
}
static void RegisterKeys()
{
    DropKeys();
    HWND tray = FindWindowW(L"RiceTray", nullptr);
    for (int i = 0; tray && i < 8; i++)
    {
        g_keyBusy[i] = false;
        if (!g_keys[i].vk || !g_palOn) continue; // g_palOn: the master switch for shortcuts
        g_keyBusy[i] = !RegisterHotKey(tray, 11 + i, g_keys[i].mod | MOD_NOREPEAT, g_keys[i].vk);
    }
}
static std::wstring KeyText(int i)
{
    const Hot k = g_keys[i];
    if (!k.vk) return L"未設定";
    std::wstring s;
    if (k.mod & MOD_CONTROL) s += L"Ctrl+";
    if (k.mod & MOD_ALT) s += L"Alt+";
    if (k.mod & MOD_SHIFT) s += L"Shift+";
    wchar_t name[32]{};
    if ((k.vk >= 'A' && k.vk <= 'Z') || (k.vk >= '0' && k.vk <= '9')) name[0] = static_cast<wchar_t>(k.vk);
    else GetKeyNameTextW(MapVirtualKeyW(k.vk, MAPVK_VK_TO_VSC) << 16, name, 32);
    return s + name + (g_keyBusy[i] ? L"（被占用）" : L"");
}

// a note with a taskbar button must not be a tool window; hide and show so the taskbar notices
static void ApplyTaskbar(HWND hwnd)
{
    const bool shown = IsWindowVisible(hwnd) != 0;
    if (shown) ShowWindow(hwnd, SW_HIDE);
    LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & ~static_cast<LONG_PTR>(WS_EX_TOOLWINDOW | WS_EX_APPWINDOW);
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex | (g_taskbar ? WS_EX_APPWINDOW : WS_EX_TOOLWINDOW));
    if (shown) ShowWindow(hwnd, SW_SHOWNA);
}

