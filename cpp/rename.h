// batch rename, in place of PowerRename: its own short-lived process (--rename "path"), so it costs
// nothing while closed. included by main.cpp after taskbar.h
#pragma once
#include <commctrl.h>
#include <shlwapi.h>
#include <dwmapi.h>
#include <cwctype>
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "gdi32.lib")

// ---------- the right-click entry (per user, no admin) ----------
static const wchar_t* RenameKeys[2] = { L"Software\\Classes\\*\\shell\\RiceRename",
    L"Software\\Classes\\Directory\\shell\\RiceRename" };

static bool RenameMenuOn()
{
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RenameKeys[0], 0, KEY_READ, &k) != ERROR_SUCCESS) return false;
    RegCloseKey(k);
    return true;
}
static void SetRegText(const std::wstring& key, const wchar_t* name, const std::wstring& value)
{
    RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), name, REG_SZ, value.c_str(),
        static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
}
static void SetRenameMenu(bool on, std::wstring exe = L"") // empty = this program
{
    if (exe.empty())
    {
        wchar_t path[MAX_PATH]{};
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        exe = path;
    }
    for (const wchar_t* key : RenameKeys)
    {
        if (!on) { RegDeleteTreeW(HKEY_CURRENT_USER, key); continue; }
        SetRegText(key, nullptr, L"批次改名");
        SetRegText(key, L"MultiSelectModel", L"Player"); // no 15-file limit
        SetRegText(key, L"Icon", exe);
        SetRegText(std::wstring(key) + L"\\command", nullptr, L"\"" + exe + L"\" --rename \"%1\"");
    }
}

// ---------- the rules ----------
using Moves = std::vector<std::pair<std::wstring, std::wstring>>; // from, to

static std::wstring LowerName(std::wstring s)
{
    if (!s.empty()) CharLowerBuffW(&s[0], static_cast<DWORD>(s.size()));
    return s;
}
static size_t NameAt(const std::wstring& path) { return path.find_last_of(L'\\') + 1; }

static bool Matches(const std::wstring& path, const std::wstring& find)
{
    return find.empty() || LowerName(path.substr(NameAt(path))).find(LowerName(find)) != std::wstring::npos;
}

// search only picks which files change: the whole name becomes the replacement. {n} = number, {name} = old name. the extension stays
static std::wstring NewName(const std::wstring& path, const std::wstring& find, const std::wstring& put, int n, int width)
{
    const std::wstring name = path.substr(NameAt(path));
    if (put.empty() || !Matches(path, find)) return name;
    const bool folder = (GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_DIRECTORY) != 0;
    size_t dot = folder ? std::wstring::npos : name.find_last_of(L'.');
    if (dot == 0) dot = std::wstring::npos;
    std::wstring stem = name.substr(0, dot);
    const std::wstring ext = dot == std::wstring::npos ? L"" : name.substr(dot);
    std::wstring with = put, number = std::to_wstring(n);
    while (static_cast<int>(number.size()) < width) number.insert(0, L"0");
    for (size_t at = with.find(L"{n}"); at != std::wstring::npos; at = with.find(L"{n}", at + number.size()))
        with.replace(at, 3, number);
    for (size_t at = with.find(L"{name}"); at != std::wstring::npos; at = with.find(L"{name}", at + stem.size()))
        with.replace(at, 6, stem);
    return with + ext;
}
static bool GoodName(const std::wstring& name)
{
    if (name.empty() || name.size() > 255 || name.back() == L'.' || name.back() == L' ') return false;
    for (wchar_t c : name)
        if (c < 32 || wcschr(L"\\/:*?\"<>|", c)) return false;
    const std::wstring base = LowerName(name.substr(0, name.find(L'.')));
    if (base == L"con" || base == L"prn" || base == L"aux" || base == L"nul") return false;
    return !(base.size() == 4 && (base.compare(0, 3, L"com") == 0 || base.compare(0, 3, L"lpt") == 0) && iswdigit(base[3]));
}

// two passes through temporary names, so files may trade names; any failure puts everything back.
// MoveFileW never overwrites
static bool MoveAll(const Moves& moves)
{
    std::vector<std::wstring> temp;
    for (size_t i = 0; i < moves.size(); i++) temp.push_back(moves[i].first + L".rice~" + std::to_wstring(i));
    size_t out = 0, in = 0;
    while (out < moves.size() && MoveFileW(moves[out].first.c_str(), temp[out].c_str())) out++;
    if (out == moves.size())
        while (in < moves.size() && MoveFileW(temp[in].c_str(), moves[in].second.c_str())) in++;
    if (in == moves.size()) return true;
    while (in > 0) { in--; MoveFileW(moves[in].second.c_str(), temp[in].c_str()); }
    while (out > 0) { out--; MoveFileW(temp[out].c_str(), moves[out].first.c_str()); }
    return false;
}

// the last batch, for undo: from and to on alternating lines (UTF-16)
static void SaveUndo(const Moves& moves)
{
    std::wstring all;
    for (auto& m : moves) all += m.first + L"\n" + m.second + L"\n";
    std::ofstream f(SizeSetting(L"rename.dat").c_str(), std::ios::binary);
    f.write(reinterpret_cast<const char*>(all.data()), all.size() * sizeof(wchar_t));
}
static Moves LoadUndo()
{
    std::ifstream f(SizeSetting(L"rename.dat").c_str(), std::ios::binary);
    std::wstring all, from;
    wchar_t c;
    while (f.read(reinterpret_cast<char*>(&c), sizeof(c))) all += c;
    Moves moves;
    for (size_t a = 0, b; (b = all.find(L'\n', a)) != std::wstring::npos; a = b + 1)
    {
        const std::wstring line = all.substr(a, b - a);
        if (from.empty()) from = line;
        else { moves.push_back({ from, line }); from.clear(); }
    }
    return moves;
}

// ---------- the window ----------
// all drawn by us, text fields included (caret and selection as on a note), so a picture can lie
// behind it all and any empty spot drags the window
static std::vector<std::wstring> g_renFiles;
static Moves g_renPlan;
static std::vector<std::pair<std::wstring, std::wstring>> g_renRows; // old name, new name
static std::wstring g_renNote, g_renHud;
static HWND g_renWnd;
struct RenInput { std::wstring text, was; size_t caret = 0, anchor = 0; float scroll = 0; };
static RenInput g_renIn[2]; // search, replacement
static int g_renActive = 0;
static std::wstring g_renComp; // still being composed by the input method
static size_t g_renCompCaret = 0;
static bool g_renSelecting = false;
static D2D1_RECT_F g_renCaretAt{}; // design pixels, for the candidate list
static float g_renK = 1, g_renDpi = 1; // design pixel to screen (follows the text size), and dpi alone
static int g_renHot = -1, g_renScroll = 0;
static bool g_renHover = false, g_renCanUndo = false, g_renSizing = false, g_renPan = false, g_renDirty = true;
static POINT g_renPanAt{};
static Picture g_renPic;
static HDC g_renMem = nullptr;
static HBITMAP g_renBack = nullptr; // the picture, prepared once per change
static DWORD* g_renBits = nullptr;
static SIZE g_renSize{};
struct RenSaved { int color = 1, pin = 0, w = 520, h = 520; float dx = 0, dy = 0, zoom = 1, dim = 0.45f, blur = 0; };
static RenSaved g_ren;

// hit codes
constexpr int RenPinBtn = 0, RenColourBtn = 1, RenNoPicBtn = 2, RenHideBtn = 3, RenChip = 10, RenUndoBtn = 20, RenGoBtn = 21;

static void RenDraw() { InvalidateRect(g_renWnd, nullptr, FALSE); }

static void RenSaveLook()
{
    g_ren.dx = g_renPic.dx;
    g_ren.dy = g_renPic.dy;
    g_ren.zoom = g_renPic.zoom;
    g_ren.dim = g_renPic.dim;
    g_ren.blur = g_renPic.blur;
    std::ofstream(SizeSetting(L"renlook.dat").c_str(), std::ios::binary).write(reinterpret_cast<const char*>(&g_ren), sizeof(g_ren));
}

// the window in design pixels
static void RenArea(float& w, float& h)
{
    RECT rc;
    GetClientRect(g_renWnd, &rc);
    w = rc.right / g_renK;
    h = rc.bottom / g_renK;
}
static int RenVisible()
{
    float w, h;
    RenArea(w, h);
    return std::max(1, static_cast<int>((h - 310) / 24));
}
static float RenBarZoom(float& width) // the toolbar follows the notes' size setting
{
    RECT rc;
    GetClientRect(g_renWnd, &rc);
    width = rc.right / g_renDpi;
    return std::min(BarZoom(width), 46 * g_renK / g_renDpi / 28); // stay above the first field
}
static int RenBarCount() { return g_renPic.px.empty() ? 3 : 4; }

static D2D1_RECT_F RenButton(int code)
{
    float w, h;
    RenArea(w, h);
    if (code == RenUndoBtn) return D2D1::RectF(w - 232, h - 54, w - 128, h - 20);
    if (code == RenGoBtn) return D2D1::RectF(w - 118, h - 54, w - 24, h - 20);
    const float x = 80 + (code - RenChip) * 142.f;
    return D2D1::RectF(x, 192, x + 132, 222);
}
static bool RenEnabled(int code)
{
    return code == RenGoBtn ? !g_renPlan.empty() : code == RenUndoBtn ? g_renCanUndo : true;
}

static int RenHit(POINT p) // client pixels
{
    float w;
    const float z = RenBarZoom(w), n = static_cast<float>(RenBarCount());
    const float bx = p.x / g_renDpi / z - (w / z - n * 28), by = p.y / g_renDpi / z;
    if (bx >= 0 && bx < n * 28 && by >= 0 && by < 28)
    {
        const int cell = static_cast<int>(bx / 28);
        return cell < 2 ? cell : RenBarCount() == 3 ? RenHideBtn : cell;
    }
    const float x = p.x / g_renK, y = p.y / g_renK;
    for (int code : { RenChip, RenChip + 1, RenChip + 2, RenUndoBtn, RenGoBtn })
    {
        const D2D1_RECT_F r = RenButton(code);
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return code;
    }
    return -1;
}
static D2D1_RECT_F RenFieldRect(int i)
{
    float w, h;
    RenArea(w, h);
    const float top = i ? 124.f : 50.f;
    return D2D1::RectF(80, top, w - 24, top + 36);
}
static int RenFieldAt(POINT p) // -1 = none
{
    const float x = p.x / g_renK, y = p.y / g_renK;
    for (int i = 0; i < 2; i++)
    {
        const D2D1_RECT_F r = RenFieldRect(i);
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return i;
    }
    return -1;
}

// ---------- the two text fields ----------
static IDWriteTextLayout* RenLayout(const std::wstring& s)
{
    const bool own = g_look.font >= 0 && g_look.font < static_cast<int>(g_families.size());
    IDWriteTextFormat* f = nullptr;
    if (FAILED(g_dwrite->CreateTextFormat(own ? g_families[g_look.font].c_str() : L"Microsoft JhengHei UI",
        own ? g_fonts : nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, 15, L"zh-TW", &f))) return nullptr;
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    IDWriteTextLayout* layout = nullptr;
    g_dwrite->CreateTextLayout(s.c_str(), static_cast<UINT32>(s.size()), f, 100000, 36, &layout);
    f->Release();
    return layout;
}
static size_t RenIndexAt(int i, POINT p) // text position under the mouse
{
    const RenInput& in = g_renIn[i];
    IDWriteTextLayout* layout = RenLayout(in.text);
    if (!layout) return in.caret;
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS m{};
    layout->HitTestPoint(p.x / g_renK - RenFieldRect(i).left - 12 + in.scroll, 18, &trailing, &inside, &m);
    layout->Release();
    return std::min<size_t>(m.textPosition + (trailing ? m.length : 0), in.text.size());
}
static size_t RenStep(const std::wstring& s, size_t i, int way) // one character, surrogate pairs whole
{
    if (way < 0)
    {
        if (i == 0) return 0;
        i--;
        if (i > 0 && IS_LOW_SURROGATE(s[i])) i--;
        return i;
    }
    if (i >= s.size()) return s.size();
    i++;
    if (i < s.size() && IS_LOW_SURROGATE(s[i])) i++;
    return i;
}
static void RenReplace(const std::wstring& with) // the selection, or insert at the caret
{
    RenInput& in = g_renIn[g_renActive];
    const size_t from = std::min(in.anchor, in.caret), to = std::max(in.anchor, in.caret);
    if (from == to && with.empty()) return;
    in.was = in.text;
    in.text.replace(from, to - from, with);
    in.caret = in.anchor = from + with.size();
}
static void RenSet(int i, const std::wstring& s)
{
    g_renIn[i].was = g_renIn[i].text;
    g_renIn[i].text = s;
    g_renIn[i].caret = g_renIn[i].anchor = s.size();
}
static void RenCopy()
{
    const RenInput& in = g_renIn[g_renActive];
    const size_t from = std::min(in.anchor, in.caret), to = std::max(in.anchor, in.caret);
    if (from == to || !OpenClipboard(g_renWnd)) return;
    EmptyClipboard();
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (to - from + 1) * sizeof(wchar_t)))
    {
        wchar_t* out = static_cast<wchar_t*>(GlobalLock(mem));
        std::copy(in.text.begin() + from, in.text.begin() + to, out);
        out[to - from] = 0;
        GlobalUnlock(mem);
        if (!SetClipboardData(CF_UNICODETEXT, mem)) GlobalFree(mem);
    }
    CloseClipboard();
}
static void RenPaste() // the first line only
{
    if (!OpenClipboard(g_renWnd)) return;
    std::wstring s;
    if (HANDLE mem = GetClipboardData(CF_UNICODETEXT))
        if (auto text = static_cast<const wchar_t*>(GlobalLock(mem)))
        {
            s = text;
            GlobalUnlock(mem);
        }
    CloseClipboard();
    RenReplace(s.substr(0, s.find_first_of(L"\r\n\t")));
}

static void Preview()
{
    const std::wstring find = g_renIn[0].text, put = g_renIn[1].text;
    const int count = static_cast<int>(g_renFiles.size());
    int matched = 0;
    for (const auto& file : g_renFiles) matched += Matches(file, find);
    const int width = std::max(2, static_cast<int>(std::to_wstring(matched).size()));
    std::vector<std::wstring> names, targets;
    for (int i = 0, n = 0; i < count; i++)
    {
        if (Matches(g_renFiles[i], find)) n++; // numbers run over the picked files only
        names.push_back(NewName(g_renFiles[i], find, put, n, width));
        targets.push_back(LowerName(g_renFiles[i].substr(0, NameAt(g_renFiles[i])) + names[i]));
    }
    g_renPlan.clear();
    g_renRows.clear();
    std::vector<std::wstring> leaving; // old paths that will be free
    for (int i = 0; i < count; i++)
        if (names[i] != g_renFiles[i].substr(NameAt(g_renFiles[i]))) leaving.push_back(LowerName(g_renFiles[i]));
    int bad = 0;
    for (int i = 0; i < count; i++)
    {
        const std::wstring& from = g_renFiles[i];
        const std::wstring old = from.substr(NameAt(from)), to = from.substr(0, NameAt(from)) + names[i];
        std::wstring shown = names[i] == old ? L"—" : names[i];
        if (names[i] != old)
        {
            const wchar_t* why = nullptr;
            if (!GoodName(names[i])) why = L"名稱不能用";
            else if (std::count(targets.begin(), targets.end(), targets[i]) > 1) why = L"重名";
            else if (targets[i] != LowerName(from) && GetFileAttributesW(to.c_str()) != INVALID_FILE_ATTRIBUTES
                && std::find(leaving.begin(), leaving.end(), targets[i]) == leaving.end()) why = L"已經有同名";
            if (why) { shown += L"　（" + std::wstring(why) + L"）"; bad++; }
            else g_renPlan.push_back({ from, to });
        }
        g_renRows.push_back({ old, shown });
    }
    if (bad) g_renPlan.clear(); // all or nothing
    g_renNote = bad ? std::to_wstring(bad) + L" 個有問題，改好才能套用"
        : std::to_wstring(count) + L" 個項目，" + std::to_wstring(g_renPlan.size()) + L" 個會改名";
    g_renCanUndo = !LoadUndo().empty();
    g_renScroll = std::clamp(g_renScroll, 0, std::max(0, count - RenVisible()));
    RenDraw();
}

static void Fill()
{
    std::sort(g_renFiles.begin(), g_renFiles.end(),
        [](const std::wstring& a, const std::wstring& b) { return StrCmpLogicalW(a.c_str(), b.c_str()) < 0; });
    Preview();
}
static void AddFile(const std::wstring& path)
{
    if (path.empty() || GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    for (auto& f : g_renFiles)
        if (LowerName(f) == LowerName(path)) return;
    g_renFiles.push_back(path);
}

static void Run(const Moves& moves, bool undo)
{
    if (!MoveAll(moves))
    {
        MessageBoxW(g_renWnd, L"有檔案改不了（可能正在使用中），已全部維持原狀。", L"批次改名", MB_OK | MB_ICONWARNING);
        return;
    }
    for (auto& f : g_renFiles)
        for (auto& m : moves)
            if (f == m.first) { f = m.second; break; }
    Moves back;
    if (!undo)
        for (auto& m : moves) back.push_back({ m.second, m.first });
    SaveUndo(back);
    RenSet(0, L"");
    RenSet(1, L"");
    Fill();
}

// ---------- the picture behind it, like a note's ----------
// its own copy: the notes' picture folder gets cleaned of anything no note uses
static std::wstring RenPicFile() { return SizeSetting(L"renbg.img"); }

static void RenPicChanged()
{
    g_renDirty = true;
    RenSaveLook();
    RenDraw();
}
static void RenDropPicture(const std::wstring& from)
{
    Picture test;
    Decode(from, 880, test);
    if (test.px.empty() || !CopyFileW(from.c_str(), RenPicFile().c_str(), FALSE)) return; // not a picture
    g_renPic = std::move(test);
    RenPicChanged();
}
static void RenRemovePicture()
{
    if (g_renPic.px.empty()) return;
    DeleteFileW(RenPicFile().c_str());
    g_renPic = Picture{};
    RenPicChanged();
}

// ---------- drawing ----------
static void RenText(const std::wstring& s, D2D1_RECT_F r, float size, uint32_t color, float alpha, bool centre = false)
{
    const bool own = g_look.font >= 0 && g_look.font < static_cast<int>(g_families.size());
    IDWriteTextFormat* f = nullptr;
    if (FAILED(g_dwrite->CreateTextFormat(own ? g_families[g_look.font].c_str() : L"Microsoft JhengHei UI",
        own ? g_fonts : nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, size, L"zh-TW", &f))) return;
    if (centre) f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    g_brush->SetColor(D2D1::ColorF(color, alpha));
    g_rt->DrawText(s.c_str(), static_cast<UINT32>(s.size()), f, r, g_brush, D2D1_DRAW_TEXT_OPTIONS_CLIP);
    f->Release();
}
static void RenFill(D2D1_RECT_F r, float radius, uint32_t color, float alpha)
{
    g_brush->SetColor(D2D1::ColorF(color, alpha));
    g_rt->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), g_brush);
}
static void RenBar()
{
    float w;
    const float z = RenBarZoom(w), right = w / z, left = right - RenBarCount() * 28, corner = 14 / z;
    g_rt->SetTransform(D2D1::Matrix3x2F::Scale(g_renDpi * z, g_renDpi * z));
    g_brush->SetColor(D2D1::ColorF(Mix(T().bg, T().fg, 0.06f), 0.96f));
    FillCorners(D2D1::RectF(left, 0, right, 28), 0, corner, 0, 9);
    const bool pic = !g_renPic.px.empty();
    const int hot = g_renHot == RenHideBtn ? RenBarCount() - 1 : g_renHot;
    g_brush->SetColor(D2D1::ColorF(T().fg, 0.14f));
    if (hot >= 0 && hot < RenBarCount()) FillCorners(D2D1::RectF(left + hot * 28.f, 0, left + hot * 28.f + 28, 28),
        0, hot == RenBarCount() - 1 ? corner : 0, 0, hot == 0 ? 9.0f : 0);
    g_brush->SetColor(D2D1::ColorF(Ink()));
    PinIcon(left + 14, 14, 1, g_ren.pin != 0);
    if (pic) NoPicIcon(left + 70, 14, 1);
    Stroke(right - 14, 14, 1, -5, 0, 5, 0); // minus: put away
    g_brush->SetColor(D2D1::ColorF(T().accent[g_ren.color]));
    g_rt->FillEllipse(D2D1::Ellipse({ left + 42, 14 }, 6, 6), g_brush);
}

static bool RenBuffer(HDC dc, int w, int h)
{
    if (g_renBack && g_renSize.cx == w && g_renSize.cy == h) return true;
    if (!g_renMem) g_renMem = CreateCompatibleDC(dc);
    BITMAPINFO bi{};
    bi.bmiHeader = { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB };
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp) return false;
    SelectObject(g_renMem, bmp);
    if (g_renBack) DeleteObject(g_renBack);
    g_renBack = bmp;
    g_renBits = static_cast<DWORD*>(bits);
    g_renSize = { w, h };
    g_renDirty = true;
    return true;
}
// soft round corners: fade the corner pixels of the finished frame (premultiplied, so all four bytes)
static void RenRound(int w, int h)
{
    const float r = 14 * g_renDpi;
    const int n = static_cast<int>(std::ceil(r));
    for (int y = 0; y < n && y < h; y++)
        for (int x = 0; x < n && x < w; x++)
        {
            const float dx = r - (x + 0.5f), dy = r - (y + 0.5f);
            if (dx <= 0 || dy <= 0) continue;
            const float a = std::clamp(r - std::hypot(dx, dy) + 0.5f, 0.0f, 1.0f);
            if (a >= 1) continue;
            for (int at : { y * w + x, y * w + (w - 1 - x), (h - 1 - y) * w + x, (h - 1 - y) * w + (w - 1 - x) })
            {
                const DWORD p = g_renBits[at];
                DWORD out = 0;
                for (int k = 0; k < 32; k += 8) out |= static_cast<DWORD>((p >> k & 255) * a + 0.5f) << k;
                g_renBits[at] = out;
            }
        }
}
static void RenPaint(HWND hwnd)
{
    static std::vector<DWORD> behind; // the picture at this size
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    if (rc.right <= 0 || rc.bottom <= 0 || !RenBuffer(dc, rc.right, rc.bottom)) { EndPaint(hwnd, &ps); return; }
    const bool pic = !g_renPic.px.empty();
    if (pic && (g_renDirty || behind.size() != static_cast<size_t>(rc.right) * rc.bottom))
    {
        behind.resize(static_cast<size_t>(rc.right) * rc.bottom);
        const uint32_t bg = T().bg;
        for (int y = 0; y < rc.bottom; y++)
            for (int x = 0; x < rc.right; x++)
            {
                const DWORD p = PictureAt(g_renPic, x, y, rc);
                DWORD out = 0xFF000000;
                for (int k = 0; k < 3; k++)
                {
                    const float from = float(p >> (k * 8) & 255);
                    out |= static_cast<DWORD>(from + (float(bg >> (k * 8) & 255) - from) * g_renPic.dim) << (k * 8);
                }
                behind[static_cast<size_t>(y) * rc.right + x] = out;
            }
        g_renDirty = false;
    }
    if (pic) { GdiFlush(); std::copy(behind.begin(), behind.end(), g_renBits); }

    float w, h;
    RenArea(w, h);
    const uint32_t accent = T().accent[g_ren.color];
    g_rt->BindDC(g_renMem, &rc);
    g_rt->BeginDraw();
    g_rt->SetTransform(D2D1::Matrix3x2F::Identity());
    if (!pic) g_rt->Clear(D2D1::ColorF(T().bg));
    g_rt->SetTransform(D2D1::Matrix3x2F::Scale(g_renDpi, g_renDpi)); // the same frame as the time tools
    g_brush->SetColor(D2D1::ColorF(Mix(T().bg, accent, 0.55f)));
    g_rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(0.75f, 0.75f, rc.right / g_renDpi - 0.75f, rc.bottom / g_renDpi - 0.75f), 13.25f, 13.25f), g_brush, 1.5f);
    g_rt->SetTransform(D2D1::Matrix3x2F::Scale(g_renK, g_renK));
    RenText(L"改名", D2D1::RectF(24, 12, 200, 40), 14, Ink(), 0.6f);

    auto field = [&](int i, const wchar_t* label, const wchar_t* hint)
    {
        const D2D1_RECT_F r = RenFieldRect(i);
        const bool active = i == g_renActive && GetFocus() == hwnd;
        RenText(label, D2D1::RectF(24, r.top, r.left, r.bottom), 15, Ink(), 1);
        RenFill(r, 9, Mix(T().bg, T().fg, 0.08f), 1);
        if (active) // where the typing goes
        {
            g_brush->SetColor(D2D1::ColorF(accent, 0.7f));
            g_rt->DrawRoundedRectangle(D2D1::RoundedRect(r, 9, 9), g_brush, 1.2f);
        }
        RenInput& in = g_renIn[i];
        std::wstring shown = in.text;
        if (active) shown.insert(in.caret, g_renComp);
        if (IDWriteTextLayout* layout = RenLayout(shown))
        {
            float cx = 0, cy = 0;
            DWRITE_HIT_TEST_METRICS m{};
            layout->HitTestTextPosition(static_cast<UINT32>(in.caret + (active ? g_renCompCaret : 0)), FALSE, &cx, &cy, &m);
            DWRITE_TEXT_METRICS all{};
            layout->GetMetrics(&all);
            const float left = r.left + 12, view = r.right - r.left - 24;
            if (active && cx - in.scroll > view) in.scroll = cx - view;
            if (active && cx < in.scroll) in.scroll = cx;
            in.scroll = std::clamp(in.scroll, 0.0f, std::max(0.0f, all.widthIncludingTrailingWhitespace - view));
            g_rt->PushAxisAlignedClip(D2D1::RectF(left - 2, r.top, r.right - 10, r.bottom), D2D1_ANTIALIAS_MODE_ALIASED);
            if (active && in.anchor != in.caret && g_renComp.empty()) // selection, as on a note
            {
                const UINT32 from = static_cast<UINT32>(std::min(in.anchor, in.caret));
                const UINT32 len = static_cast<UINT32>(std::max(in.anchor, in.caret)) - from;
                UINT32 count = 0;
                layout->HitTestTextRange(from, len, left - in.scroll, r.top, nullptr, 0, &count);
                std::vector<DWRITE_HIT_TEST_METRICS> boxes(count);
                if (count && SUCCEEDED(layout->HitTestTextRange(from, len, left - in.scroll, r.top, boxes.data(), count, &count)))
                {
                    g_brush->SetColor(D2D1::ColorF(Ink(), 0.25f));
                    FillSelection(boxes, count, 5);
                }
            }
            if (active && !g_renComp.empty())
                layout->SetUnderline(TRUE, { static_cast<UINT32>(in.caret), static_cast<UINT32>(g_renComp.size()) });
            g_brush->SetColor(D2D1::ColorF(Ink()));
            g_rt->DrawTextLayout(D2D1::Point2F(left - in.scroll, r.top), layout, g_brush);
            if (active)
            {
                const float x = left + cx - in.scroll, y = r.top + cy;
                g_renCaretAt = D2D1::RectF(x, y, x + 2, y + m.height);
                DrawCaret(hwnd, x, y, m.height, 1, accent);
            }
            g_rt->PopAxisAlignedClip();
            layout->Release();
        }
        RenText(hint, D2D1::RectF(r.left + 12, r.bottom + 2, r.right, r.bottom + 24), 12, Ink(), pic ? 0.8f : 0.5f);
    };
    field(0, L"搜尋", L"留空 = 全部");
    field(1, L"改成", L"{n} 流水號　{name} 原檔名");

    auto button = [&](int code, const wchar_t* text)
    {
        const D2D1_RECT_F r = RenButton(code);
        const bool on = RenEnabled(code);
        if (pic) RenFill(r, 9, T().bg, 0.7f);
        RenFill(r, 9, accent, !on ? 0.06f : (code == RenGoBtn ? 0.4f : 0.14f) + (g_renHot == code ? 0.12f : 0));
        RenText(text, r, 14, Ink(), on ? 1.0f : 0.35f, true);
    };
    button(RenChip, L"開頭加編號");
    button(RenChip + 1, L"結尾加編號");
    button(RenChip + 2, L"換新名＋編號");
    button(RenUndoBtn, L"復原上一次");
    button(RenGoBtn, L"套用");

    if (pic) RenFill(D2D1::RectF(20, 236, w - 20, h - 64), 9, T().bg, 0.6f);
    const int rows = static_cast<int>(g_renRows.size()), visible = RenVisible();
    const float half = (w - 48) / 2;
    for (int i = 0; i < visible && g_renScroll + i < rows; i++)
    {
        const float y = 240 + i * 24.f;
        const auto& row = g_renRows[g_renScroll + i];
        RenText(row.first, D2D1::RectF(28, y, 20 + half, y + 24), 14, Ink(), 1);
        RenText(row.second, D2D1::RectF(28 + half, y, w - 32, y + 24), 14, Ink(), 1);
    }
    if (rows > visible) // thin scrollbar
    {
        const float track = visible * 24.f, length = std::max(16.0f, track * visible / rows);
        const float at = 240 + (track - length) * g_renScroll / (rows - visible);
        RenFill(D2D1::RectF(w - 27, at, w - 24, at + length), 1.5f, Ink(), 0.35f);
    }
    if (pic) RenFill(D2D1::RectF(20, h - 52, w - 240, h - 22), 9, T().bg, 0.6f);
    RenText(g_renNote, D2D1::RectF(28, h - 54, w - 240, h - 20), 13, Ink(), 0.7f);

    if (!g_renHud.empty())
    {
        const D2D1_RECT_F r = D2D1::RectF(w / 2 - 70, h / 2 - 18, w / 2 + 70, h / 2 + 18);
        RenFill(r, 18, T().bg, 0.92f);
        RenText(g_renHud, r, 14, Ink(), 1, true);
    }
    if (g_renHover) RenBar();
    g_rt->SetTransform(D2D1::Matrix3x2F::Identity());
    g_rt->EndDraw();
    GdiFlush();
    RenRound(rc.right, rc.bottom);
    BitBlt(dc, 0, 0, rc.right, rc.bottom, g_renMem, 0, 0, SRCCOPY);
    EndPaint(hwnd, &ps);
    if (GetFocus() != hwnd) return;
    if (HIMC imc = ImmGetContext(hwnd)) // candidate list under the caret
    {
        const POINT at{ static_cast<LONG>(g_renCaretAt.left * g_renK), static_cast<LONG>(g_renCaretAt.top * g_renK) };
        const RECT line{ at.x, at.y, at.x + 2, static_cast<LONG>(g_renCaretAt.bottom * g_renK) };
        COMPOSITIONFORM comp{ CFS_POINT, at, {} };
        ImmSetCompositionWindow(imc, &comp);
        CANDIDATEFORM cand{ 0, CFS_EXCLUDE, { at.x, line.bottom }, line };
        ImmSetCandidateWindow(imc, &cand);
        ImmReleaseContext(hwnd, imc);
    }
}

// ---------- events ----------
static void RenClick(int code)
{
    if (!RenEnabled(code)) return;
    if (code == RenHideBtn) { DestroyWindow(g_renWnd); return; }
    if (code == RenNoPicBtn) RenRemovePicture();
    else if (code == RenPinBtn)
    {
        g_ren.pin = !g_ren.pin;
        SetWindowPos(g_renWnd, g_ren.pin ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        RenSaveLook();
    }
    else if (code == RenColourBtn) { g_ren.color = (g_ren.color + 1) % 4; RenSaveLook(); }
    else if (code >= RenChip && code < RenChip + 3)
    {
        const wchar_t* put[3] = { L"{n}_{name}", L"{name}_{n}", L"照片_{n}" };
        RenSet(1, put[code - RenChip]);
        g_renActive = 1;
        Preview();
    }
    else if (code == RenUndoBtn) Run(LoadUndo(), true);
    else if (code == RenGoBtn) { Preview(); if (!g_renPlan.empty()) Run(Moves(g_renPlan), false); }
    RenDraw();
}

static LRESULT RenEdge(HWND hwnd, POINT p) // wide grips: 10 px on the sides, 18 at the corners
{
    RECT rc;
    GetClientRect(hwnd, &rc);
    const int side = static_cast<int>(10 * g_renDpi), corner = static_cast<int>(18 * g_renDpi);
    const bool left = p.x < corner, right = p.x >= rc.right - corner, top = p.y < corner, bottom = p.y >= rc.bottom - corner;
    if (top && left) return HTTOPLEFT;
    if (top && right) return HTTOPRIGHT;
    if (bottom && left) return HTBOTTOMLEFT;
    if (bottom && right) return HTBOTTOMRIGHT;
    if (p.x < side) return HTLEFT;
    if (p.x >= rc.right - side) return HTRIGHT;
    if (p.y < side) return HTTOP;
    if (p.y >= rc.bottom - side) return HTBOTTOM;
    return HTNOWHERE;
}

static LRESULT CALLBACK RenameProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (CaretWake(msg)) g_caretDim = false;
    switch (msg)
    {
    case WM_APP + 10: RenDraw(); return 0; // the caret fades
    case WM_SETFOCUS:
    case WM_KILLFOCUS: RenDraw(); return 0;
    case WM_CHAR:
        if (wp < 32 || wp == 127) return 0;
        RenReplace(std::wstring(1, static_cast<wchar_t>(wp)));
        Preview();
        return 0;
    case WM_KEYDOWN:
    {
        RenInput& in = g_renIn[g_renActive];
        const bool ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0;
        const bool selected = in.anchor != in.caret;
        if (wp == VK_ESCAPE) { DestroyWindow(hwnd); return 0; }
        if (wp == VK_TAB) { g_renActive ^= 1; g_renIn[g_renActive].anchor = 0; g_renIn[g_renActive].caret = g_renIn[g_renActive].text.size(); }
        else if (ctrl && wp == 'A') { in.anchor = 0; in.caret = in.text.size(); }
        else if (ctrl && wp == 'C') RenCopy();
        else if (ctrl && wp == 'X') { RenCopy(); RenReplace(L""); }
        else if (ctrl && wp == 'V') RenPaste();
        else if (ctrl && wp == 'Z') { std::swap(in.text, in.was); in.caret = in.anchor = in.text.size(); }
        else if (wp == VK_BACK || wp == VK_DELETE)
        {
            if (!selected) in.anchor = RenStep(in.text, in.caret, wp == VK_BACK ? -1 : 1);
            RenReplace(L"");
        }
        else if (wp == VK_LEFT || wp == VK_RIGHT || wp == VK_HOME || wp == VK_END)
        {
            if (wp == VK_HOME) in.caret = 0;
            else if (wp == VK_END) in.caret = in.text.size();
            else if (selected && !shift) in.caret = wp == VK_LEFT ? std::min(in.anchor, in.caret) : std::max(in.anchor, in.caret);
            else in.caret = RenStep(in.text, in.caret, wp == VK_LEFT ? -1 : 1);
            if (!shift) in.anchor = in.caret;
        }
        else return 0;
        Preview();
        return 0;
    }
    case WM_IME_SETCONTEXT: // we draw the composing text ourselves
        lp &= ~ISC_SHOWUICOMPOSITIONWINDOW;
        break;
    case WM_IME_STARTCOMPOSITION:
        RenReplace(L""); // typing replaces the selection
        Preview();
        return 0;
    case WM_IME_COMPOSITION:
        if (HIMC imc = ImmGetContext(hwnd))
        {
            auto part = [&](DWORD which)
            {
                const LONG bytes = ImmGetCompositionStringW(imc, which, nullptr, 0);
                std::wstring s(bytes > 0 ? bytes / sizeof(wchar_t) : 0, L'\0');
                if (!s.empty()) ImmGetCompositionStringW(imc, which, &s[0], bytes);
                return s;
            };
            if (lp & GCS_RESULTSTR) RenReplace(part(GCS_RESULTSTR));
            g_renComp = part(GCS_COMPSTR);
            const LONG pos = ImmGetCompositionStringW(imc, GCS_CURSORPOS, nullptr, 0);
            g_renCompCaret = std::min(static_cast<size_t>(std::max(pos, 0L)), g_renComp.size());
            ImmReleaseContext(hwnd, imc);
            Preview();
        }
        return 0;
    case WM_IME_ENDCOMPOSITION:
        g_renComp.clear();
        g_renCompCaret = 0;
        RenDraw();
        break;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT)
        {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(hwnd, &p);
            SetCursor(LoadCursorW(nullptr, RenHit(p) >= 0 ? IDC_HAND : RenFieldAt(p) >= 0 ? IDC_IBEAM : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_COPYDATA: // another selected file, sent by its own process
    {
        const auto* data = reinterpret_cast<COPYDATASTRUCT*>(lp);
        const std::wstring path(static_cast<const wchar_t*>(data->lpData), data->cbData / sizeof(wchar_t));
        AddFile(path);
        SetTimer(hwnd, 1, 400, nullptr); // show once they stop arriving
        return TRUE;
    }
    case WM_TIMER:
        if (wp == 2) // the toolbar shows while the mouse is over the window, like a note's
        {
            if (g_renSizing) return 0;
            POINT p;
            GetCursorPos(&p);
            const bool over = WindowFromPoint(p) == hwnd;
            ScreenToClient(hwnd, &p);
            const int hot = over ? RenHit(p) : -1;
            if (over != g_renHover || hot != g_renHot)
            {
                g_renHover = over;
                g_renHot = hot;
                RenDraw();
            }
            return 0;
        }
        KillTimer(hwnd, wp);
        if (wp == 3) { g_renHud.clear(); RenSaveLook(); RenDraw(); return 0; }
        Fill();
        ShowWindow(hwnd, SW_SHOWNORMAL);
        SetForegroundWindow(hwnd);
        SetFocus(hwnd);
        return 0;
    case WM_NCCALCSIZE: if (wp) return 0; break; // the sizing frame is there but takes no room
    case WM_NCACTIVATE: return DefWindowProcW(hwnd, msg, wp, -1); // and is never painted
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: RenPaint(hwnd); return 0;
    case WM_NCHITTEST:
    {
        POINT p{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
        ScreenToClient(hwnd, &p);
        const int code = RenHit(p);
        const int rim = static_cast<int>(4 * g_renDpi);
        RECT rc;
        GetClientRect(hwnd, &rc);
        if (code >= 0 && code < 10 && p.y >= rim && p.x < rc.right - rim) return HTCLIENT; // the toolbar wins inside the rim
        const LRESULT edge = RenEdge(hwnd, p);
        if (edge != HTNOWHERE) return edge;
        if (code >= 0 || RenFieldAt(p) >= 0 || (!g_renPic.px.empty() && GetKeyState(VK_SHIFT) < 0)) return HTCLIENT;
        return HTCAPTION; // drag it by any empty spot, like a note
    }
    case WM_LBUTTONDBLCLK:
    case WM_LBUTTONDOWN:
    {
        const POINT p{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
        SetFocus(hwnd);
        if (const int i = RenFieldAt(p); i >= 0 && RenHit(p) < 0)
        {
            if (!g_renComp.empty())
                if (HIMC imc = ImmGetContext(hwnd))
                {
                    ImmNotifyIME(imc, NI_COMPOSITIONSTR, CPS_COMPLETE, 0);
                    ImmReleaseContext(hwnd, imc);
                }
            g_renActive = i;
            RenInput& in = g_renIn[i];
            if (msg == WM_LBUTTONDBLCLK) { in.anchor = 0; in.caret = in.text.size(); }
            else
            {
                in.caret = RenIndexAt(i, p);
                if (!(wp & MK_SHIFT)) in.anchor = in.caret;
                g_renSelecting = true;
                SetCapture(hwnd);
            }
            RenDraw();
            return 0;
        }
        if (RenHit(p) < 0 && !g_renPic.px.empty() && (wp & MK_SHIFT)) // Shift+drag the picture
        {
            g_renPan = true;
            g_renPanAt = p;
            SetCapture(hwnd);
        }
        return 0;
    }
    case WM_MOUSEMOVE:
        if (g_renSelecting)
        {
            const POINT p{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
            g_renIn[g_renActive].caret = RenIndexAt(g_renActive, p);
            RenDraw();
            return 0;
        }
        if (g_renPan)
        {
            const POINT p{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
            PlaceIn(hwnd, g_renPic, float(p.x - g_renPanAt.x), float(p.y - g_renPanAt.y), 1);
            g_renPanAt = p;
            g_renDirty = true;
            RenDraw();
        }
        return 0;
    case WM_CAPTURECHANGED:
        g_renSelecting = false;
        if (g_renPan) { g_renPan = false; RenSaveLook(); }
        return 0;
    case WM_LBUTTONUP:
    {
        if (g_renPan || g_renSelecting) { ReleaseCapture(); return 0; }
        const POINT p{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
        const int code = RenHit(p);
        if (code >= 0) RenClick(code);
        return 0;
    }
    case WM_MOUSEWHEEL:
    {
        const int delta = GET_WHEEL_DELTA_WPARAM(wp);
        const bool alt = GetKeyState(VK_MENU) < 0, shift = GetKeyState(VK_SHIFT) < 0;
        if (!g_renPic.px.empty() && (alt || shift)) // Alt: brightness, with Ctrl: blur; Shift: size
        {
            if (alt && GetKeyState(VK_CONTROL) < 0)
            {
                g_renPic.blur = std::clamp(g_renPic.blur + (delta > 0 ? 1.0f : -1.0f), 0.0f, 10.0f);
                Soften(g_renPic);
                g_renHud = L"模糊 " + std::to_wstring(std::lround(g_renPic.blur * 10)) + L"%";
            }
            else if (alt)
            {
                Brighten(g_renPic, delta);
                g_renHud = L"亮度 " + std::to_wstring(std::lround((1 - g_renPic.dim) * 100)) + L"%";
            }
            else PlaceIn(hwnd, g_renPic, 0, 0, delta > 0 ? 1.1f : 1 / 1.1f);
            g_renDirty = true;
            SetTimer(hwnd, 3, 1000, nullptr); // saves and takes the label away
        }
        else
        {
            const int most = std::max(0, static_cast<int>(g_renRows.size()) - RenVisible());
            g_renScroll = std::clamp(g_renScroll + (delta > 0 ? -2 : 2), 0, most);
        }
        RenDraw();
        return 0;
    }
    case WM_SYSCOMMAND:
        if ((wp & 0xFFF0) == SC_KEYMENU) return 0; // letting go of Alt must not open a menu
        break;
    case WM_DROPFILES:
    {
        HDROP drop = reinterpret_cast<HDROP>(wp);
        wchar_t path[MAX_PATH]{};
        if (DragQueryFileW(drop, 0, path, MAX_PATH)) RenDropPicture(path);
        DragFinish(drop);
        return 0;
    }
    case WM_GETMINMAXINFO:
    {
        auto* info = reinterpret_cast<MINMAXINFO*>(lp);
        info->ptMinTrackSize = { static_cast<LONG>(520 * g_renK), static_cast<LONG>(430 * g_renK) };
        return 0;
    }
    case WM_SIZE:
    {
        const int w = LOWORD(lp), h = HIWORD(lp);
        if (wp == SIZE_MINIMIZED || !w || !h) return 0;
        g_renScroll = std::clamp(g_renScroll, 0, std::max(0, static_cast<int>(g_renRows.size()) - RenVisible()));
        // paint now: waiting leaves the newly uncovered part see-through
        RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
        return 0;
    }
    case WM_ENTERSIZEMOVE: g_renSizing = true; return 0;
    case WM_EXITSIZEMOVE:
    {
        g_renSizing = false;
        RECT rc;
        GetClientRect(hwnd, &rc);
        g_ren.w = static_cast<int>(rc.right / g_renK + 0.5f);
        g_ren.h = static_cast<int>(rc.bottom / g_renK + 0.5f);
        RenSaveLook();
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static int RunRename(HINSTANCE instance)
{
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::wstring> mine;
    for (int i = 2; argv && i < argc; i++) mine.push_back(argv[i]);
    if (argv) LocalFree(argv);

    HANDLE one = CreateMutexW(nullptr, FALSE, L"RiceRename.Single");
    if (GetLastError() == ERROR_ALREADY_EXISTS) // hand the paths to the first one
    {
        HWND to = nullptr;
        for (int tries = 0; tries < 250 && !(to = FindWindowW(L"RiceRename", nullptr)); tries++) Sleep(20);
        if (to)
            for (auto& path : mine)
            {
                COPYDATASTRUCT data{ 0, static_cast<DWORD>(path.size() * sizeof(wchar_t)), const_cast<wchar_t*>(path.c_str()) };
                SendMessageW(to, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&data));
            }
        return 0;
    }

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    g_instance = instance;
    WNDCLASSW wc{};
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc = RenameProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.lpszClassName = L"RiceRename";
    RegisterClassW(&wc);
    const int dpi = static_cast<int>(GetDpiForSystem());
    g_renDpi = g_renK = dpi / 96.0f;
    const DWORD style = WS_POPUP | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    g_renWnd = CreateWindowExW(0, L"RiceRename", L"批次改名", style, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    if (!g_renWnd || !InitText(dpi / 96.0f)) return 1; // InitText loads the theme and sizes

    // the window's own alpha shapes it (no window region, which lags behind while resizing); no system shadow
    const DWMNCRENDERINGPOLICY plain = DWMNCRP_DISABLED;
    DwmSetWindowAttribute(g_renWnd, DWMWA_NCRENDERING_POLICY, &plain, sizeof(plain));
    HRGN none = CreateRectRgn(0, 0, -1, -1);
    DWM_BLURBEHIND glass{ DWM_BB_ENABLE | DWM_BB_BLURREGION, TRUE, none, FALSE };
    DwmEnableBlurBehindWindow(g_renWnd, &glass);
    DeleteObject(none);

    RenSaved saved;
    if (std::ifstream(SizeSetting(L"renlook.dat").c_str(), std::ios::binary).read(reinterpret_cast<char*>(&saved), sizeof(saved)))
        g_ren = saved;
    g_ren.color &= 3;
    Decode(RenPicFile(), 880, g_renPic);
    if (!g_renPic.px.empty())
    {
        g_renPic.dx = g_ren.dx;
        g_renPic.dy = g_ren.dy;
        g_renPic.zoom = g_ren.zoom;
        g_renPic.dim = g_ren.dim;
        g_renPic.blur = g_ren.blur;
        Soften(g_renPic);
    }

    // grow with the notes' text size (labels match it), but never past the screen
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const int sw = work.right - work.left, sh = work.bottom - work.top;
    g_renK = g_renDpi * std::min(g_textSize / 15.0f, std::min(sw, sh) / (540 * g_renDpi));
    auto px = [](int v) { return static_cast<int>(v * g_renK + 0.5f); };
    const int w = std::max(px(520), std::min(px(g_ren.w), sw)), h = std::max(px(430), std::min(px(g_ren.h), sh));

    SetWindowPos(g_renWnd, g_ren.pin ? HWND_TOPMOST : HWND_NOTOPMOST, work.left + (sw - w) / 2, work.top + (sh - h) / 2,
        w, h, SWP_NOACTIVATE | SWP_FRAMECHANGED);
    DragAcceptFiles(g_renWnd, TRUE); // drop a picture to use it as the background
    SetTimer(g_renWnd, 2, 60, nullptr);

    for (auto& path : mine) AddFile(path);
    SetTimer(g_renWnd, 1, 400, nullptr);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        if (msg.message == WM_KEYDOWN && msg.wParam == 'P' && GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_SHIFT) < 0)
        {
            RenRemovePicture();
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    CloseHandle(one);
    return 0;
}
