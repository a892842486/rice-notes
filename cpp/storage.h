// ---------- saving (separate from the C# version's data) ----------

static std::wstring DataFile()
{
    wchar_t base[MAX_PATH]{};
    GetEnvironmentVariableW(L"APPDATA", base, MAX_PATH);
    std::wstring dir = std::wstring(base) + L"\\RiceNotesCpp";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir + L"\\notes.dat";
}

template <class T> static void Put(std::ofstream& f, T v) { f.write(reinterpret_cast<const char*>(&v), sizeof(v)); }
template <class T> static bool Get(std::ifstream& f, T& v) { return !!f.read(reinterpret_cast<char*>(&v), sizeof(v)); }

// each note's own picture: a copy kept in pics\, names listed in the same order as the notes
static std::wstring PicDir()
{
    std::wstring s = DataFile();
    return s.substr(0, s.rfind(L'\\')) + L"\\pics\\";
}
static void PutName(std::ofstream& f, const std::wstring& s)
{
    Put(f, static_cast<uint32_t>(s.size()));
    f.write(reinterpret_cast<const char*>(s.data()), s.size() * sizeof(wchar_t));
}
static bool GetName(std::ifstream& f, std::wstring& s)
{
    uint32_t len = 0;
    if (!Get(f, len) || len > 260) return false;
    s.resize(len);
    return !len || !!f.read(reinterpret_cast<char*>(s.data()), len * sizeof(wchar_t));
}
// this picture's own soft focus (0..10); px is what gets drawn, sharp keeps the original
static void Soften(Picture& pic)
{
    if (pic.px.empty() || (pic.blur <= 0 && pic.sharp.empty())) return;
    if (pic.sharp.empty()) pic.sharp = pic.px;
    pic.px = pic.sharp;
    const int radius = static_cast<int>(pic.blur);
    for (int pass = 0; radius > 0 && pass < 3; pass++)
    {
        BoxBlur(pic.px, pic.h, pic.w, pic.w, 1, radius);
        BoxBlur(pic.px, pic.w, pic.h, 1, pic.w, radius);
    }
}
static void LoadPic(const std::wstring& name, Picture& pic)
{
    pic = Picture{};
    if (name.empty()) return;
    Decode(PicDir() + name, 880, pic);
    // position, zoom and dimming sit beside the picture, so trash and restore keep them
    std::ifstream f((PicDir() + name + L".pos").c_str(), std::ios::binary);
    float v[3], dim = 0;
    if (f.read(reinterpret_cast<char*>(v), sizeof(v)))
    {
        pic.dx = v[0];
        pic.dy = v[1];
        pic.zoom = std::clamp(v[2], 1.0f, 3.0f);
    }
    if (Get(f, dim)) pic.dim = std::clamp(dim, 0.0f, 0.9f);
    float blur = 0;
    if (Get(f, blur)) pic.blur = std::clamp(blur, 0.0f, 10.0f);
    Soften(pic);
}
static void LoadNotePicture(Note& n) { LoadPic(n.picName, n.pic); }
static void SavePos(const std::wstring& name, const Picture& pic)
{
    const float v[5] = { pic.dx, pic.dy, pic.zoom, pic.dim, pic.blur };
    std::ofstream((PicDir() + name + L".pos").c_str(), std::ios::binary).write(reinterpret_cast<const char*>(v), sizeof(v));
}
static void SavePlace(const Note& n) { SavePos(n.picName, n.pic); }
// move / zoom the picture inside a box without ever showing an empty edge
static void PlaceBox(Picture& pic, float bw, float bh, float movex, float movey, float zoom)
{
    if (pic.px.empty() || bw <= 0 || bh <= 0) return;
    pic.zoom = std::clamp(pic.zoom * zoom, 1.0f, 3.0f);
    float s = std::max(bw / pic.w, bh / pic.h) * pic.zoom;
    float mx = std::max(0.0f, (pic.w * s - bw) / 2 / bw), my = std::max(0.0f, (pic.h * s - bh) / 2 / bh);
    // only an axis being dragged is limited here: the drawing limits the rest for each box
    if (movex != 0) pic.dx = std::clamp(pic.dx + movex / bw, -mx, mx);
    if (movey != 0) pic.dy = std::clamp(pic.dy + movey / bh, -my, my);
}
static void PlaceIn(HWND hwnd, Picture& pic, float movex, float movey, float zoom)
{
    RECT r;
    GetClientRect(hwnd, &r);
    PlaceBox(pic, float(r.right), float(r.bottom), movex, movey, zoom);
}
static void PlacePicture(Note& n, float movex, float movey, float zoom) { PlaceIn(n.hwnd, n.pic, movex, movey, zoom); }
// Alt+wheel: up = brighter
static void Brighten(Picture& pic, int delta) { pic.dim = std::clamp(pic.dim + (delta > 0 ? -0.05f : 0.05f), 0.0f, 0.9f); }

// folders: their names in folders.dat, each note's folder id beside the notes (same order)
struct NoteFolder { int id; std::wstring name; int color = 0; }; // "Folder" is taken by the Windows shell headers
static int g_folderMenu = 0; // folder opened by right-click: its colour and show / hide row
static const uint32_t FolderColors[4] = { 0xE38BA6, 0x9CBF7A, 0x7FB2D9, 0xE8B45A };
static std::vector<NoteFolder> g_folders;
static int g_folderSel = 0; // the one the settings are showing, 0 = all
static int g_scope = 0;     // while set, resizing everything touches only this folder
static std::wstring FolderFile()
{
    std::wstring s = DataFile();
    return s.substr(0, s.rfind(L'\\')) + L"\\folders.dat";
}
static void SaveFolders()
{
    std::ofstream f(FolderFile().c_str(), std::ios::binary);
    for (const NoteFolder& d : g_folders) { Put(f, d.id); PutName(f, d.name); }
    std::ofstream c((FolderFile() + L".color").c_str(), std::ios::binary); // apart, so old files still load
    for (const NoteFolder& d : g_folders) { Put(c, d.id); Put(c, d.color); }
}
static void LoadFolders()
{
    std::ifstream f(FolderFile().c_str(), std::ios::binary);
    g_folders.clear();
    NoteFolder d{};
    while (g_folders.size() < 12 && Get(f, d.id) && GetName(f, d.name)) g_folders.push_back(d);
    std::ifstream c((FolderFile() + L".color").c_str(), std::ios::binary);
    for (int id = 0, color = 0; Get(c, id) && Get(c, color); )
        for (NoteFolder& one : g_folders)
            if (one.id == id && color >= 0 && color <= 4) one.color = color;
}

// a coloured folder dresses its notes; their own colour is kept and returns with "original"
static uint32_t NoteAccent(const Note& n)
{
    for (const NoteFolder& d : g_folders)
        if (d.id == n.folder && d.color) return FolderColors[d.color - 1];
    return T().accent[n.color];
}

// size and pin live in their own file, same order as the notes
static void SaveExtras()
{
    std::ofstream f((DataFile() + L".extra").c_str(), std::ios::binary);
    for (auto& n : g_notes) { Put(f, n->size); Put(f, static_cast<uint8_t>(n->pin)); }
    std::ofstream p((DataFile() + L".pic").c_str(), std::ios::binary);
    for (auto& n : g_notes) PutName(p, n->picName);
    std::ofstream s((DataFile() + L".size").c_str(), std::ios::binary);
    for (auto& n : g_notes) { Put(s, n->cw); Put(s, n->ch); }
    std::ofstream d((DataFile() + L".folder").c_str(), std::ios::binary);
    for (auto& n : g_notes) Put(d, n->folder);
}

static void LoadExtras()
{
    LoadFolders();
    std::ifstream d((DataFile() + L".folder").c_str(), std::ios::binary);
    for (auto& n : g_notes)
    {
        int id = 0;
        if (!Get(d, id)) break;
        // a folder that no longer exists would hide the card for good
        const bool known = std::any_of(g_folders.begin(), g_folders.end(), [id](const NoteFolder& f) { return f.id == id; });
        n->folder = known ? id : 0;
    }
    std::ifstream p((DataFile() + L".pic").c_str(), std::ios::binary);
    for (auto& n : g_notes)
    {
        if (!GetName(p, n->picName)) break;
        LoadNotePicture(*n);
    }
    std::ifstream f((DataFile() + L".extra").c_str(), std::ios::binary);
    for (auto& n : g_notes)
    {
        uint8_t size = 0, pin = 0;
        if (!Get(f, size) || !Get(f, pin)) break;
        n->size = size < 5 ? size : 0;
        n->pin = pin != 0;
    }
    std::ifstream s((DataFile() + L".size").c_str(), std::ios::binary);
    for (auto& n : g_notes)
    {
        int w = 0, h = 0;
        if (!Get(s, w) || !Get(s, h)) break;
        if (w >= 180 && w <= 8000 && h >= 100 && h <= 8000) { n->cw = w; n->ch = h; }
    }
}

// before the first save of each day, keep a copy; the newest 7 stay
static void DailyBackup(const std::wstring& path)
{
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    std::wstring dir = path.substr(0, path.rfind(L'\\')) + L"\\backup\\";
    SYSTEMTIME now;
    GetLocalTime(&now);
    wchar_t name[32];
    swprintf_s(name, L"notes-%04d%02d%02d.dat", now.wYear, now.wMonth, now.wDay);
    CreateDirectoryW(dir.c_str(), nullptr);
    if (!CopyFileW(path.c_str(), (dir + name).c_str(), TRUE)) return; // today's is already there
    CopyFileW((path + L".extra").c_str(), (dir + name + L".extra").c_str(), FALSE);
    CopyFileW((path + L".pic").c_str(), (dir + name + L".pic").c_str(), FALSE);
    CopyFileW((path + L".size").c_str(), (dir + name + L".size").c_str(), FALSE);
    CopyFileW((path + L".folder").c_str(), (dir + name + L".folder").c_str(), FALSE);

    std::vector<std::wstring> all;
    WIN32_FIND_DATAW found;
    HANDLE search = FindFirstFileW((dir + L"notes-*.dat").c_str(), &found);
    if (search == INVALID_HANDLE_VALUE) return;
    do all.push_back(found.cFileName); while (FindNextFileW(search, &found));
    FindClose(search);
    std::sort(all.begin(), all.end());
    for (size_t i = 0; i + 7 < all.size(); i++)
    {
        DeleteFileW((dir + all[i]).c_str());
        DeleteFileW((dir + all[i] + L".extra").c_str());
        DeleteFileW((dir + all[i] + L".pic").c_str());
        DeleteFileW((dir + all[i] + L".size").c_str());
        DeleteFileW((dir + all[i] + L".folder").c_str());
    }
}

static void Save()
{
    std::wstring path = DataFile(), tmp = path + L".tmp";
    if (!g_broken) DailyBackup(path); // don't let a half-read set push out good copies
    {
        std::ofstream f(tmp.c_str(), std::ios::binary);
        Put(f, Magic);
        Put(f, static_cast<uint32_t>(g_notes.size()));
        for (auto& n : g_notes)
        {
            Put(f, n->x);
            Put(f, n->y);
            Put(f, static_cast<uint32_t>(n->text.size()));
            f.write(reinterpret_cast<const char*>(n->text.data()), n->text.size() * sizeof(wchar_t));
            f.write(reinterpret_cast<const char*>(n->style.data()), n->style.size());
            Put(f, n->color);
        }
        f.flush();
        if (!f) return; // keep the old file if writing failed
    }
    MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
    SaveExtras();
}

static void Load()
{
    std::wstring path = DataFile();
    std::ifstream f(path.c_str(), std::ios::binary);
    if (!f) { g_broken = GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; return; }
    uint32_t magic = 0, count = 0;
    bool ok = Get(f, magic) && (magic == Magic || magic == StyleMagic || magic == OldMagic) && Get(f, count) && count <= 500;
    for (uint32_t i = 0; ok && i < count; i++)
    {
        auto n = std::make_unique<Note>();
        uint32_t len = 0;
        ok = Get(f, n->x) && Get(f, n->y) && Get(f, len) && len <= 1000000;
        if (!ok) break;
        n->text.resize(len);
        ok = !!f.read(reinterpret_cast<char*>(n->text.data()), len * sizeof(wchar_t));
        if (!ok) break;
        n->style.resize(len);
        if (magic != OldMagic && len) ok = !!f.read(reinterpret_cast<char*>(n->style.data()), len);
        if (ok && magic == Magic) ok = Get(f, n->color) && n->color < 4;
        if (!ok) break;
        n->caret = n->anchor = len;
        g_notes.push_back(std::move(n));
    }
    g_broken = !ok;
    // keep a copy of the old format before it gets replaced (a broken file is kept by KeepBroken)
    if (ok && magic != Magic) CopyFileW(path.c_str(), (path + L".bak").c_str(), FALSE);
    LoadExtras();
}

// set the unreadable file aside under its own name; empty = that failed too
static std::wstring KeepBroken()
{
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t tail[48];
    swprintf_s(tail, L".broken-%04d%02d%02d-%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    std::wstring path = DataFile(), to = path + tail;
    if (!CopyFileW(path.c_str(), to.c_str(), TRUE)) return L"";
    for (const wchar_t* ext : { L".extra", L".pic", L".size" })
        CopyFileW((path + ext).c_str(), (to + ext).c_str(), TRUE);
    return to;
}

static void QueueSave(HWND hwnd) { SetTimer(hwnd, SaveTimer, 500, nullptr); }

