// keep a copy of an image file as this note's picture
static void Save();
// keep a copy of an image file in the pics folder
static bool AdoptPicture(const std::wstring& from, std::wstring& name, Picture& pic)
{
    size_t dot = from.rfind(L'.');
    if (dot == std::wstring::npos) return false;
    const std::wstring to = std::to_wstring(GetTickCount64()) + from.substr(dot);
    CreateDirectoryW(PicDir().c_str(), nullptr);
    Picture test;
    Decode(from, 880, test);
    if (test.px.empty() || !CopyFileW(from.c_str(), (PicDir() + to).c_str(), FALSE)) return false; // not a picture
    name = to;
    pic = std::move(test);
    return true;
}
static void SetNotePicture(Note& n, const std::wstring& from)
{
    if (!AdoptPicture(from, n.picName, n.pic)) return;
    Paint(n);
    Save();
}
// take the picture off (the copy stays for the trash and backups)
static void DropNotePicture(Note& n)
{
    n.picName.clear();
    n.pic = Picture{};
    Paint(n);
    Save();
}

// the time tools' own pictures, names kept in toolpics.dat
static Picture g_toolPic[5]; // one per tool, ToolN in tools.h
static std::wstring g_toolPicName[5];
static Picture g_widgetPic[3]; // the three widgets in widgets.h; saved after the tools' names
static std::wstring g_widgetPicName[3];
static void SaveToolPics()
{
    std::ofstream f(SizeSetting(L"toolpics.dat").c_str(), std::ios::binary);
    for (auto& name : g_toolPicName) PutName(f, name);
    for (auto& name : g_widgetPicName) PutName(f, name);
}
static void LoadToolPics()
{
    std::ifstream f(SizeSetting(L"toolpics.dat").c_str(), std::ios::binary);
    for (int i = 0; i < 5 && GetName(f, g_toolPicName[i]); i++) LoadPic(g_toolPicName[i], g_toolPic[i]);
    for (int i = 0; i < 3 && GetName(f, g_widgetPicName[i]); i++) LoadPic(g_widgetPicName[i], g_widgetPic[i]);
}
static void Refit(Note& n, bool fromCentre);

