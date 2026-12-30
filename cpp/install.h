// install for this user only (no admin, no extra files). included by main.cpp after arrange.h
#pragma once
#include <shlobj.h>

static std::wstring EnvPath(const wchar_t* var, const wchar_t* rest)
{
    wchar_t base[MAX_PATH]{};
    GetEnvironmentVariableW(var, base, MAX_PATH);
    return std::wstring(base) + rest;
}
static std::wstring MyExe()
{
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    return path;
}
static std::wstring InstalledExe() { return EnvPath(L"LOCALAPPDATA", L"\\Programs\\RiceNotes\\RiceNotesCpp.exe"); }
static std::wstring ShortcutFile() { return EnvPath(L"APPDATA", L"\\Microsoft\\Windows\\Start Menu\\Programs\\RiceNotes.lnk"); }
static bool IsInstalled() { return _wcsicmp(MyExe().c_str(), InstalledExe().c_str()) == 0; }

// the entry in Windows' own list of installed apps (this user only)
static const wchar_t* UninstallKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\RiceNotes";
static void RegisterUninstall()
{
    auto text = [](const wchar_t* name, const std::wstring& v)
    {
        RegSetKeyValueW(HKEY_CURRENT_USER, UninstallKey, name, REG_SZ, v.c_str(),
            static_cast<DWORD>((v.size() + 1) * sizeof(wchar_t)));
    };
    text(L"DisplayName", L"RiceNotes");
    text(L"DisplayIcon", InstalledExe());
    text(L"UninstallString", L"\"" + InstalledExe() + L"\" --uninstall");
    const DWORD one = 1;
    RegSetKeyValueW(HKEY_CURRENT_USER, UninstallKey, L"NoModify", REG_DWORD, &one, sizeof(one));
    RegSetKeyValueW(HKEY_CURRENT_USER, UninstallKey, L"NoRepair", REG_DWORD, &one, sizeof(one));
}

// copy the exe, add a Start menu shortcut, point auto start at the new copy
static void InstallApp(HWND owner)
{
    std::wstring target = InstalledExe();
    CreateDirectoryW(EnvPath(L"LOCALAPPDATA", L"\\Programs").c_str(), nullptr);
    CreateDirectoryW(EnvPath(L"LOCALAPPDATA", L"\\Programs\\RiceNotes").c_str(), nullptr);
    bool ok = CopyFileW(MyExe().c_str(), target.c_str(), FALSE) != 0;
    if (ok)
    {
        ok = false;
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        IShellLinkW* link = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))))
        {
            link->SetPath(target.c_str());
            IPersistFile* file = nullptr;
            if (SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&file))))
            {
                ok = SUCCEEDED(file->Save(ShortcutFile().c_str(), TRUE));
                file->Release();
            }
            link->Release();
        }
    }
    if (ok && AutoStart())
    {
        std::wstring cmd = L"\"" + target + L"\"";
        RegSetKeyValueW(HKEY_CURRENT_USER, RunKey, L"RiceNotesCpp", REG_SZ, cmd.c_str(),
            static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
    }
    if (ok && RenameMenuOn()) SetRenameMenu(true, target);
    if (ok) RegisterUninstall();
    MessageBoxW(owner, ok ? L"安裝好了，下次可以從開始功能表打開。\n\n想移除時：設定 → 系統 → 解除安裝，或 Windows 的「已安裝的應用程式」。"
        : L"安裝沒有成功。如果安裝版正在執行，請先把它結束再試一次。", L"RiceNotes",
        MB_OK | MB_SETFOREGROUND | (ok ? MB_ICONINFORMATION : MB_ICONWARNING));
}

// removes the shortcut and auto start, then shows the exe so it can be deleted; notes stay
static bool UninstallApp(HWND owner)
{
    if (MessageBoxW(owner, L"要解除安裝嗎？便利貼內容會保留。\n\n按「確定」後會：\n1. 移除開始功能表捷徑和開機啟動\n2. 結束 RiceNotes\n3. 打開程式資料夾，把選取的 RiceNotesCpp.exe 刪掉就完成了",
            L"RiceNotes", MB_OKCANCEL | MB_ICONQUESTION | MB_SETFOREGROUND) != IDOK)
        return false;
    DeleteFileW(ShortcutFile().c_str());
    SetRenameMenu(false);
    RegDeleteKeyW(HKEY_CURRENT_USER, UninstallKey);
    RegDeleteKeyValueW(HKEY_CURRENT_USER, RunKey, L"RiceNotesCpp");
    std::wstring args = L"/select,\"" + InstalledExe() + L"\"";
    ShellExecuteW(nullptr, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
    return true;
}
