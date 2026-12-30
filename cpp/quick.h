// for the command palette: sums, and the programs in the Start menu. included before palette.h
#pragma once

// ---------- sums: + - * / ^ % and brackets ----------

struct Sum
{
    const wchar_t* p;
    bool ok = true;
    int ops = 0, deep = 0; // ops: a lone number is not a sum
    bool Take(const wchar_t* any)
    {
        while (*p == L' ') p++;
        if (!*p || !wcschr(any, *p)) return false;
        p++;
        return true;
    }
    double Add()
    {
        double v = Mul();
        for (;;)
        {
            if (Take(L"+")) { v += Mul(); ops++; }
            else if (Take(L"-")) { v -= Mul(); ops++; }
            else return v;
        }
    }
    double Mul()
    {
        double v = Power();
        for (;;)
        {
            if (Take(L"*x×")) { v *= Power(); ops++; }
            else if (Take(L"/÷")) { v /= Power(); ops++; }
            else return v;
        }
    }
    double Power()
    {
        const bool minus = Take(L"-");
        double v = Value();
        if (ok && Take(L"^") && ++deep < 40) { v = std::pow(v, Power()); ops++; }
        return minus ? -v : v;
    }
    double Value()
    {
        double v = 0;
        if (Take(L"("))
        {
            if (++deep > 40) { ok = false; return 0; }
            v = Add();
            Take(L")"); // a missing last bracket is fine
        }
        else
        {
            while (*p == L' ') p++;
            if (!iswdigit(*p) && *p != L'.') { ok = false; return 0; }
            std::wstring digits;
            for (; iswdigit(*p) || *p == L'.' || *p == L','; p++)
                if (*p != L',') digits += *p;
            v = wcstod(digits.c_str(), nullptr);
        }
        if (Take(L"%")) { v /= 100; ops++; }
        return v;
    }
};

// false = not a sum
static bool Calculate(const std::wstring& text, std::wstring& out)
{
    Sum s{ text.c_str() };
    const double v = s.Add();
    s.Take(L"=");
    while (*s.p == L' ') s.p++;
    if (!s.ok || *s.p || !s.ops || !std::isfinite(v)) return false;
    wchar_t made[48];
    swprintf_s(made, L"%.12g", v);
    out = made;
    return true;
}

static void QuickCopy(HWND owner, const std::wstring& s)
{
    if (!OpenClipboard(owner)) return;
    EmptyClipboard();
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (s.size() + 1) * sizeof(wchar_t)))
    {
        wchar_t* to = static_cast<wchar_t*>(GlobalLock(mem));
        std::copy(s.c_str(), s.c_str() + s.size() + 1, to);
        GlobalUnlock(mem);
        if (!SetClipboardData(CF_UNICODETEXT, mem)) GlobalFree(mem);
    }
    CloseClipboard();
}

// ---------- programs ----------

struct App { std::wstring name, path; };
static std::vector<App> g_apps;

static void FindApps(const std::wstring& dir, int deep)
{
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &f);
    if (h == INVALID_HANDLE_VALUE) return;
    do
    {
        const std::wstring file = f.cFileName;
        if (file == L"." || file == L"..") continue;
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        {
            if (deep < 4) FindApps(dir + L"\\" + file, deep + 1);
            continue;
        }
        const size_t dot = file.rfind(L'.');
        if (dot == std::wstring::npos) continue;
        const wchar_t* ext = file.c_str() + dot;
        if (_wcsicmp(ext, L".lnk") && _wcsicmp(ext, L".url") && _wcsicmp(ext, L".appref-ms")) continue;
        const std::wstring name = file.substr(0, dot);
        std::wstring low = name;
        for (auto& c : low) c = static_cast<wchar_t>(towlower(c));
        if (low.find(L"uninstall") != std::wstring::npos || low.find(L"解除安裝") != std::wstring::npos) continue;
        if (std::any_of(g_apps.begin(), g_apps.end(), [&](const App& a) { return a.name == name; })) continue;
        g_apps.push_back({ name, dir + L"\\" + file });
    } while (FindNextFileW(h, &f));
    FindClose(h);
}

// read again each time the palette opens, so new installs show up
static void LoadApps()
{
    g_apps.clear();
    for (const wchar_t* root : { L"APPDATA", L"ProgramData" })
    {
        wchar_t base[MAX_PATH]{};
        if (GetEnvironmentVariableW(root, base, MAX_PATH))
            FindApps(std::wstring(base) + L"\\Microsoft\\Windows\\Start Menu\\Programs", 0);
    }
}

static void RunApp(const std::wstring& path)
{
    AllowSetForegroundWindow(ASFW_ANY); // the palette hands the focus on as it closes: let the program take it
    ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
