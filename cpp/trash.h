// trash can (keeps the last 30 deleted notes), included by main.cpp before BarClick
#pragma once

struct Trashed
{
    std::wstring text;
    std::vector<uint8_t> style;
    uint8_t color = 1, size = 0;
    std::wstring pic;
    int cw = 0, ch = 0;
};
static std::vector<Trashed> g_trash; // newest first

// for the list in the settings panel
static int TrashCount() { return static_cast<int>(g_trash.size()); }
static std::wstring TrashInfo(size_t i, uint8_t& color)
{
    color = g_trash[i].color;
    return FirstLine(g_trash[i].text, !g_trash[i].pic.empty());
}

static void SaveTrash()
{
    std::ofstream f((DataFile() + L".trash").c_str(), std::ios::binary);
    for (auto& t : g_trash)
    {
        Put(f, static_cast<uint32_t>(t.text.size()));
        f.write(reinterpret_cast<const char*>(t.text.data()), t.text.size() * sizeof(wchar_t));
        f.write(reinterpret_cast<const char*>(t.style.data()), t.style.size());
        Put(f, t.color);
        Put(f, t.size);
    }
    std::ofstream p((DataFile() + L".trash.pic").c_str(), std::ios::binary);
    for (auto& t : g_trash) PutName(p, t.pic);
    std::ofstream s((DataFile() + L".trash.size").c_str(), std::ios::binary);
    for (auto& t : g_trash) { Put(s, t.cw); Put(s, t.ch); }
}

static void ClearTrash()
{
    g_trash.clear();
    SaveTrash();
}

static void DeleteTrashed(size_t i) // one item, for good
{
    if (i >= g_trash.size()) return;
    g_trash.erase(g_trash.begin() + i);
    SaveTrash();
}

static void LoadTrash()
{
    std::ifstream f((DataFile() + L".trash").c_str(), std::ios::binary);
    uint32_t len = 0;
    while (g_trash.size() < 30 && Get(f, len) && len <= 1000000)
    {
        Trashed t;
        t.text.resize(len);
        t.style.resize(len);
        if (len && !f.read(reinterpret_cast<char*>(t.text.data()), len * sizeof(wchar_t))) break;
        if (len && !f.read(reinterpret_cast<char*>(t.style.data()), len)) break;
        if (!Get(f, t.color) || !Get(f, t.size) || t.color > 3 || t.size > 4) break;
        g_trash.push_back(std::move(t));
    }
    std::ifstream p((DataFile() + L".trash.pic").c_str(), std::ios::binary);
    for (auto& t : g_trash)
        if (!GetName(p, t.pic)) break;
    std::ifstream s((DataFile() + L".trash.size").c_str(), std::ios::binary);
    for (auto& t : g_trash)
    {
        int w = 0, h = 0;
        if (!Get(s, w) || !Get(s, h)) break;
        if (w >= 180 && w <= 8000 && h >= 100 && h <= 8000) { t.cw = w; t.ch = h; }
    }
}

// pictures nothing points to any more (notes, trash, daily backups) go to the recycle bin
static void CleanPictures()
{
    if (g_broken) return; // some names may be missing
    std::vector<std::wstring> used;
    for (auto& n : g_notes) used.push_back(n->picName);
    for (auto& t : g_trash) used.push_back(t.pic);
    for (auto& name : g_toolPicName) used.push_back(name); // the time tools' pictures count too
    for (auto& name : g_widgetPicName) used.push_back(name);

    std::wstring data = DataFile();
    std::wstring backup = data.substr(0, data.rfind(L'\\')) + L"\\backup\\";
    WIN32_FIND_DATAW found;
    HANDLE search = FindFirstFileW((backup + L"*.pic").c_str(), &found);
    if (search != INVALID_HANDLE_VALUE)
    {
        do
        {
            std::ifstream p((backup + found.cFileName).c_str(), std::ios::binary);
            std::wstring name;
            while (GetName(p, name)) used.push_back(name);
        } while (FindNextFileW(search, &found));
        FindClose(search);
    }

    std::wstring gone; // full paths, each ending in \0
    search = FindFirstFileW((PicDir() + L"*").c_str(), &found);
    if (search == INVALID_HANDLE_VALUE) return;
    do
    {
        if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::wstring name = found.cFileName;
        if (name.ends_with(L".pos")) name.resize(name.size() - 4); // goes with its picture
        if (std::find(used.begin(), used.end(), name) == used.end())
        {
            gone += PicDir() + found.cFileName;
            gone += L'\0';
        }
    } while (FindNextFileW(search, &found));
    FindClose(search);
    if (gone.empty()) return;

    SHFILEOPSTRUCTW op{};
    op.wFunc = FO_DELETE;
    op.pFrom = gone.c_str();
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
    SHFileOperationW(&op);
}

static void TrashNote(Note& n)
{
    FinishGlide();
    if (!n.picName.empty() || n.text.find_first_not_of(L" \r\n\t\u3000") != std::wstring::npos) // empty notes just vanish
    {
        g_trash.insert(g_trash.begin(), { n.text, n.style, n.color, n.size, n.picName, n.cw, n.ch });
        if (g_trash.size() > 30) g_trash.pop_back();
        SaveTrash();
    }
    DestroyWindow(n.hwnd);
    std::erase_if(g_notes, [&](auto& p) { return p.get() == &n; });
    Save();
}

static void Restore(size_t i)
{
    if (i >= g_trash.size()) return;
    auto n = std::make_unique<Note>();
    n->text = g_trash[i].text;
    n->style = g_trash[i].style;
    n->color = g_trash[i].color;
    n->size = g_trash[i].size;
    n->cw = g_trash[i].cw;
    n->ch = g_trash[i].ch;
    n->picName = g_trash[i].pic;
    LoadNotePicture(*n);
    n->caret = n->anchor = n->text.size();
    Note& ref = *n;
    g_notes.push_back(std::move(n));
    if (!Open(ref)) { g_notes.pop_back(); return; } // stays in the trash
    g_trash.erase(g_trash.begin() + i);
    SaveTrash();
    Save();
}
