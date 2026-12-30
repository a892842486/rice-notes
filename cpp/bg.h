// background mode: acrylic, plain, wallpaper / own picture (soft focus). included by main.cpp after look.h
#pragma once
#include <commdlg.h>
#include <wincodec.h>
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")

// mode 0 acrylic, 1 plain, 2 picture; each remembers its own opacity and dim (same defaults as the C# version)
static int g_mode = 0;
struct BgCfg { int mode = 0; int opacity[3] = { 10, 90, 20 }; int dim[3] = { 50, 20, 80 }; int blur = 6; };
static BgCfg g_bg;
static Picture g_picture; // the shared background

static std::wstring BgPath(const wchar_t* name)
{
    std::wstring s = LookFile();
    return s.substr(0, s.rfind(L'\\')) + L"\\" + name;
}

// the cover over what is behind: theme colour at "opacity", then black at "dim"
static float Depth() // its combined alpha; never 0, or clicks would fall through
{
    float o = g_bg.opacity[g_mode] / 100.0f, d = g_bg.dim[g_mode] / 100.0f;
    return std::max(0.02f, 1 - (1 - o) * (1 - d));
}
static float Shade() // how much of the theme colour is left in it
{
    float o = g_bg.opacity[g_mode] / 100.0f, d = g_bg.dim[g_mode] / 100.0f;
    return o * (1 - d) / Depth();
}

static void SaveBg()
{
    g_bg.mode = g_mode;
    std::ofstream(BgPath(L"bg2.dat").c_str(), std::ios::binary).write(reinterpret_cast<const char*>(&g_bg), sizeof(g_bg));
}

static void BoxBlur(std::vector<DWORD>& img, int lines, int len, int lineStep, int step, int r)
{
    std::vector<DWORD> line(len);
    for (int l = 0; l < lines; l++)
    {
        DWORD* p = img.data() + l * lineStep;
        for (int i = 0; i < len; i++) line[i] = p[i * step];
        for (int shift = 0; shift <= 16; shift += 8)
        {
            auto at = [&](int i) { return static_cast<int>(line[std::clamp(i, 0, len - 1)] >> shift & 255); };
            int sum = 0;
            for (int i = -r; i <= r; i++) sum += at(i);
            for (int i = 0; i < len; i++)
            {
                p[i * step] = (p[i * step] & ~(255u << shift)) | static_cast<DWORD>(sum / (2 * r + 1)) << shift;
                sum += at(i + r + 1) - at(i - r);
            }
        }
    }
}

// read an image file, scaled to this width; out stays empty if it cannot be read
static void Decode(const std::wstring& path, int width, Picture& out)
{
    out = Picture{};
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IWICImagingFactory* factory = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICBitmapScaler* scaler = nullptr;
    IWICFormatConverter* converter = nullptr;
    UINT w = 0, h = 0;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))
        && SUCCEEDED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder))
        && SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(frame->GetSize(&w, &h)) && w && h
        && SUCCEEDED(factory->CreateBitmapScaler(&scaler))
        && SUCCEEDED(scaler->Initialize(frame, width, std::max<int>(1, MulDiv(h, width, w)), WICBitmapInterpolationModeFant))
        && SUCCEEDED(factory->CreateFormatConverter(&converter))
        && SUCCEEDED(converter->Initialize(scaler, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0,
            WICBitmapPaletteTypeCustom)))
    {
        out.w = width;
        out.h = std::max<int>(1, MulDiv(h, width, w));
        out.px.resize(static_cast<size_t>(out.w) * out.h);
        if (FAILED(converter->CopyPixels(nullptr, out.w * 4, static_cast<UINT>(out.px.size() * 4),
            reinterpret_cast<BYTE*>(out.px.data())))) out = Picture{};
    }
    if (converter) converter->Release();
    if (scaler) scaler->Release();
    if (frame) frame->Release();
    if (decoder) decoder->Release();
    if (factory) factory->Release();
}

// the chosen picture if there is one, otherwise the desktop wallpaper
static void LoadPicture()
{
    g_picture = Picture{};
    if (g_mode != 2) return;

    std::wstring path = BgPath(L"bg.img");
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        wchar_t wall[MAX_PATH]{};
        SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, wall, 0);
        path = wall;
        if (GetFileAttributesW(wall) == INVALID_FILE_ATTRIBUTES)
        {
            wchar_t base[MAX_PATH]{};
            GetEnvironmentVariableW(L"APPDATA", base, MAX_PATH);
            path = std::wstring(base) + L"\\Microsoft\\Windows\\Themes\\TranscodedWallpaper";
        }
    }

    Decode(path, 960, g_picture);
    if (g_picture.px.empty()) return;
    const int radius = (g_bg.blur + 1) / 2;
    for (int pass = 0; radius && pass < 3; pass++) // soft focus
    {
        BoxBlur(g_picture.px, g_picture.h, g_picture.w, g_picture.w, 1, radius);
        BoxBlur(g_picture.px, g_picture.w, g_picture.h, 1, g_picture.w, radius);
    }
}

static void LoadBg()
{
    BgCfg c;
    if (std::ifstream(BgPath(L"bg2.dat").c_str(), std::ios::binary).read(reinterpret_cast<char*>(&c), sizeof(c))) g_bg = c;
    else // keep the mode chosen in the older file
    {
        int mode = 0;
        if (std::ifstream(BgPath(L"bg.dat").c_str(), std::ios::binary).read(reinterpret_cast<char*>(&mode), sizeof(mode)))
            g_bg.mode = mode;
    }
    g_mode = std::clamp(g_bg.mode, 0, 2);
    for (int i = 0; i < 3; i++)
    {
        g_bg.opacity[i] = std::clamp(g_bg.opacity[i], 0, 100);
        g_bg.dim[i] = std::clamp(g_bg.dim[i], 0, 90);
    }
    g_bg.blur = std::clamp(g_bg.blur, 0, 30);
    LoadPicture();
}

// picture mode: 2 = use the wallpaper, 3 = choose a picture
static void PickBg(int pick, HWND owner)
{
    if (pick == 3)
    {
        wchar_t file[MAX_PATH]{};
        OPENFILENAMEW o{ sizeof(o) };
        o.hwndOwner = owner;
        o.lpstrFilter = L"圖片\0*.jpg;*.jpeg;*.png;*.bmp\0";
        o.lpstrFile = file;
        o.nMaxFile = MAX_PATH;
        o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetOpenFileNameW(&o) || !CopyFileW(file, BgPath(L"bg.img").c_str(), FALSE)) return;
    }
    else if (pick == 2) DeleteFileW(BgPath(L"bg.img").c_str()); // only our copy
    g_mode = 2;
    SaveBg();
    LoadPicture();
}

// colour under a screen point when the picture fills this rectangle (monitor, or one note)
static DWORD PictureAt(const Picture& pic, int x, int y, const RECT& box)
{
    float bw = float(box.right - box.left), bh = float(box.bottom - box.top);
    float s = std::max(bw / pic.w, bh / pic.h) * pic.zoom;
    // the same position is shared by boxes of other shapes (window, card): never show past an edge
    const float sx = std::max(0.0f, (pic.w * s - bw) / 2), sy = std::max(0.0f, (pic.h * s - bh) / 2);
    int u = static_cast<int>((x - box.left - (bw - pic.w * s) / 2 - std::clamp(pic.dx * bw, -sx, sx)) / s);
    int v = static_cast<int>((y - box.top - (bh - pic.h * s) / 2 - std::clamp(pic.dy * bh, -sy, sy)) / s);
    return pic.px[std::clamp(v, 0, pic.h - 1) * pic.w + std::clamp(u, 0, pic.w - 1)];
}
