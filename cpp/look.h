// themes (same colours as ..\Extras.cs), embedded fonts, settings; included by main.cpp
#pragma once
#include <dwrite_3.h>

struct Theme { const wchar_t* name; uint32_t bg, fg, accent[4]; };
static const Theme Themes[9] = {
    { L"櫻", 0x1F171A, 0xF8EBEF, { 0xFCDDE7, 0xF7B7CC, 0xE78FAD, 0xC46D8D } },
    { L"茶", 0x1A1811, 0xF3EFDC, { 0xE8DAA0, 0xCBB46C, 0xA69150, 0x806F3E } },
    { L"森", 0x151912, 0xECF1E0, { 0xD3DBB6, 0xAFBF8D, 0x8C9F70, 0x6C7F59 } },
    { L"海", 0x11171E, 0xE8F0F7, { 0xC5D6E0, 0x98B4C8, 0x7592AB, 0x5A738C } },
    { L"栗", 0x1A1411, 0xF6EDE3, { 0xE8D5C4, 0xCBAE96, 0xA98B75, 0x86695A } },
    { L"彩", 0x141419, 0xEEEEF4, { 0xF0DFAF, 0xAFD8BE, 0x98B6E3, 0xC495BC } },
    { L"藤", 0x120F19, 0xEEE9F7, { 0xD4C7E6, 0xAD9BC9, 0x8A78A8, 0x685985 } },
    { L"豆", 0x150C0D, 0xF5E9E7, { 0xEBB3AA, 0xC9746E, 0xA4514E, 0x7E3D3D } },
    { L"墨", 0x0C0C0D, 0xE4E4E7, { 0xBFC0C3, 0x97999E, 0x73767D, 0x55585F } },
};

struct Look { int theme = 0, tone = 2, font = -1; };
static Look g_look;
static IDWriteFontCollection1* g_fonts = nullptr;
static std::vector<std::wstring> g_families, g_labels;

static const Theme& T() { return Themes[g_look.theme]; }

static uint32_t Mix(uint32_t a, uint32_t b, float k)
{
    uint32_t out = 0;
    for (int s = 0; s <= 16; s += 8)
    {
        float x = float(a >> s & 255), y = float(b >> s & 255);
        out |= static_cast<uint32_t>(x + (y - x) * k + 0.5f) << s;
    }
    return out;
}

static uint32_t Ink()
{
    const float keep[4] = { 1.0f, 0.84f, 0.70f, 0.52f };
    return Mix(T().bg, T().fg, keep[g_look.tone]);
}

// the fonts travel inside the exe (fonts.rc); unpack them once so DirectWrite can map the files
static std::wstring ExtractFonts()
{
    wchar_t base[MAX_PATH]{};
    GetEnvironmentVariableW(L"APPDATA", base, MAX_PATH);
    std::wstring dir = std::wstring(base) + L"\\RiceNotesCpp";
    CreateDirectoryW(dir.c_str(), nullptr);
    dir += L"\\fonts\\";
    CreateDirectoryW(dir.c_str(), nullptr);

    const wchar_t* names[3] = { L"Iansui-Regular.ttf", L"JasonHandwriting1.ttf", L"TaiwanPearl-Regular.ttf" };
    for (int i = 0; i < 3; i++)
    {
        HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(101 + i), RT_RCDATA);
        if (!res) continue;
        DWORD size = SizeofResource(nullptr, res);
        std::wstring path = dir + names[i];
        WIN32_FILE_ATTRIBUTE_DATA have{};
        if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &have) && have.nFileSizeLow == size) continue;
        if (auto data = static_cast<const char*>(LockResource(LoadResource(nullptr, res))))
            std::ofstream(path.c_str(), std::ios::binary).write(data, size);
    }
    return dir;
}

static void LoadFonts()
{
    std::wstring dir = ExtractFonts();

    IDWriteFactory5* factory = nullptr;
    if (FAILED(g_dwrite->QueryInterface(__uuidof(IDWriteFactory5), reinterpret_cast<void**>(&factory)))) return;
    IDWriteFontSetBuilder1* builder = nullptr;
    if (SUCCEEDED(factory->CreateFontSetBuilder(&builder)))
    {
        WIN32_FIND_DATAW found;
        HANDLE h = FindFirstFileW((dir + L"*.?tf").c_str(), &found); // ttf and otf
        if (h != INVALID_HANDLE_VALUE)
        {
            do
            {
                IDWriteFontFile* file = nullptr;
                if (SUCCEEDED(factory->CreateFontFileReference((dir + found.cFileName).c_str(), nullptr, &file)))
                {
                    builder->AddFontFile(file);
                    file->Release();
                }
            } while (FindNextFileW(h, &found));
            FindClose(h);
        }
        IDWriteFontSet* set = nullptr;
        if (SUCCEEDED(builder->CreateFontSet(&set)))
        {
            factory->CreateFontCollectionFromFontSet(set, &g_fonts);
            set->Release();
        }
        builder->Release();
    }
    factory->Release();

    for (UINT32 i = 0; g_fonts && i < g_fonts->GetFontFamilyCount(); i++)
    {
        IDWriteFontFamily1* family = nullptr;
        IDWriteLocalizedStrings* names = nullptr;
        if (FAILED(g_fonts->GetFontFamily(i, &family))) continue;
        if (SUCCEEDED(family->GetFamilyNames(&names)))
        {
            wchar_t name[128]{};
            names->GetString(0, name, 128);
            std::wstring id = name, label = name;
            if (id.find(L"Iansui") != std::wstring::npos) label = L"芫荽";
            else if (id.find(L"Jason") != std::wstring::npos) label = L"清松手寫";
            else if (id.find(L"Pearl") != std::wstring::npos) label = L"台灣圓體";
            g_families.push_back(id);
            g_labels.push_back(label);
            names->Release();
        }
        family->Release();
    }
}

// note text size (12-40) and hover toolbar size (28-56), same defaults as the C# version
static int g_textSize = 20, g_barSize = 50;
static bool g_peek = false; // the toolbars show while their size is being dragged
static int g_gap = 6;       // space kept between windows, 0-30
static std::wstring LookFile();
static std::wstring SizeSetting(const wchar_t* name)
{
    std::wstring s = LookFile();
    return s.substr(0, s.rfind(L'\\')) + L"\\" + name;
}
static void SaveTextSize() { std::ofstream(SizeSetting(L"fontsize.dat").c_str(), std::ios::binary).put(static_cast<char>(g_textSize)); }
static void SaveBarSize() { std::ofstream(SizeSetting(L"barsize.dat").c_str(), std::ios::binary).put(static_cast<char>(g_barSize)); }
// how much the toolbar is enlarged; a narrow note keeps it inside its own width
static float BarZoom(float noteWidth) { return std::min(g_barSize / 28.0f, (noteWidth - 8) / 170.0f); }
static void SaveGap() { std::ofstream(SizeSetting(L"gap.dat").c_str(), std::ios::binary).put(static_cast<char>(g_gap)); }

static void ApplyFont(float scale)
{
    if (g_format) { g_format->Release(); g_format = nullptr; }
    bool own = g_look.font >= 0 && g_look.font < static_cast<int>(g_families.size());
    g_dwrite->CreateTextFormat(own ? g_families[g_look.font].c_str() : L"Microsoft JhengHei UI",
        own ? g_fonts : nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, g_textSize * scale, L"zh-TW", &g_format);
    // easy on long reading, as in the C# version: lines 1.5 times the text size
    if (g_format) g_format->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, g_textSize * scale * 1.5f, g_textSize * scale * 1.15f);
}

static std::wstring LookFile()
{
    wchar_t base[MAX_PATH]{};
    GetEnvironmentVariableW(L"APPDATA", base, MAX_PATH);
    return std::wstring(base) + L"\\RiceNotesCpp\\settings.dat";
}

// the font is remembered by name too: adding fonts changes their order (empty = system font)
static std::wstring FontNameFile()
{
    std::wstring s = LookFile();
    return s.substr(0, s.rfind(L'\\')) + L"\\fontname.dat";
}

static void SaveLook()
{
    std::ofstream f(LookFile().c_str(), std::ios::binary);
    f.write(reinterpret_cast<const char*>(&g_look), sizeof(g_look));
    std::wstring name = g_look.font >= 0 && g_look.font < static_cast<int>(g_families.size()) ? g_families[g_look.font] : L"";
    std::ofstream(FontNameFile().c_str(), std::ios::binary)
        .write(reinterpret_cast<const char*>(name.data()), name.size() * sizeof(wchar_t));
}

// point g_look.font at the remembered family; false = nothing remembered yet
static bool FindFont()
{
    std::ifstream f(FontNameFile().c_str(), std::ios::binary);
    if (!f) return false;
    wchar_t name[128]{};
    f.read(reinterpret_cast<char*>(name), sizeof(name) - sizeof(wchar_t));
    g_look.font = -1;
    if (!name[0]) return true;
    for (size_t i = 0; i < g_families.size(); i++)
        if (g_families[i] == name) { g_look.font = static_cast<int>(i); return true; }
    return false;
}

static void ReloadFonts()
{
    if (g_fonts) { g_fonts->Release(); g_fonts = nullptr; }
    g_families.clear();
    g_labels.clear();
    LoadFonts();
    FindFont();
}

static void LoadLook()
{
    const int size = std::ifstream(SizeSetting(L"fontsize.dat").c_str(), std::ios::binary).get();
    const int old = std::ifstream(SizeSetting(L"textsize.dat").c_str(), std::ios::binary).get(); // the four steps before
    if (size >= 12 && size <= 40) g_textSize = size;
    else if (old >= 0 && old < 4) g_textSize = 18 + old * 2;
    const int bar = std::ifstream(SizeSetting(L"barsize.dat").c_str(), std::ios::binary).get();
    if (bar >= 28 && bar <= 56) g_barSize = bar;
    const int gap = std::ifstream(SizeSetting(L"gap.dat").c_str(), std::ios::binary).get();
    if (gap >= 0 && gap <= 30) g_gap = gap;
    std::ifstream f(LookFile().c_str(), std::ios::binary);
    Look l;
    if (f.read(reinterpret_cast<char*>(&l), sizeof(l))) g_look = l;
    g_look.theme = std::clamp(g_look.theme, 0, 8);
    g_look.tone = std::clamp(g_look.tone, 0, 3);
    if (FindFont()) return;
    if (g_look.font < 0 || g_look.font >= static_cast<int>(g_families.size()))
        for (size_t i = 0; i < g_labels.size(); i++)
            if (g_labels[i] == L"芫荽") g_look.font = static_cast<int>(i);
}
