// system monitor, weather, music bars. included by main.cpp before palette.h
// each one costs nothing while closed
#pragma once
#include <winhttp.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <endpointvolume.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <thread>
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "pdh.lib")
#pragma comment(lib, "ole32.lib")

static const wchar_t* WidgetNames[3] = { L"系統監測", L"天氣", L"音樂跳動" };
static const int WidgetH[3] = { 116, 116, 96 };
static HWND g_widget[3]{};
struct WidgetCfg { int on[3]; int x[3], y[3]; int city; };
static WidgetCfg g_wc{ { 0, 0, 0 }, { 120, 400, 680 }, { 420, 420, 420 }, 0 };
static int g_wsize[3][2]{};     // logical width, height; 0 = natural size
static bool g_wpin[3]{};
static int g_wbar = -1;         // widget showing its toolbar
static int g_whot = 0;          // button under the mouse: 30 new, 31 pin, 32 colour, 9 hide, 8 remove picture
static int g_wmore = -1;        // widget whose "remove picture" button is open
static int g_wedge = 0;         // edges being dragged
static int g_wpan = -1;         // widget whose picture is being Shift+dragged
static POINT g_wpanAt{};
static ULONGLONG g_wdrawn[3]{}; // last timed redraw

static std::wstring WidgetFile()
{
    std::wstring s = LookFile();
    return s.substr(0, s.rfind(L'\\')) + L"\\widgets.dat";
}
static void SaveWidgets() { std::ofstream(WidgetFile().c_str(), std::ios::binary).write(reinterpret_cast<const char*>(&g_wc), sizeof(g_wc)); }
static void SaveWidgetSizes()
{
    std::ofstream(SizeSetting(L"widgetsize.dat").c_str(), std::ios::binary).write(reinterpret_cast<const char*>(g_wsize), sizeof(g_wsize));
}
static void AddWidgets(std::vector<HWND>& list)
{
    for (HWND h : g_widget)
        if (h) list.push_back(h);
}

// ---------- monitor ----------
static int g_use[3] = { 0, 0, -1 }; // cpu, ram, gpu in percent; -1 = not available
static ULONGLONG g_idle = 0, g_total = 0;
static PDH_HQUERY g_pdh = nullptr;
static PDH_HCOUNTER g_gpu = nullptr;

static void ReadUse()
{
    FILETIME i, k, u;
    if (GetSystemTimes(&i, &k, &u))
    {
        auto n = [](FILETIME f) { return (static_cast<ULONGLONG>(f.dwHighDateTime) << 32) | f.dwLowDateTime; };
        const ULONGLONG idle = n(i), total = n(k) + n(u); // kernel time includes idle
        if (g_total && total > g_total) g_use[0] = static_cast<int>(100 - (idle - g_idle) * 100 / (total - g_total));
        g_idle = idle;
        g_total = total;
    }
    MEMORYSTATUSEX m{ sizeof(m) };
    if (GlobalMemoryStatusEx(&m)) g_use[1] = static_cast<int>(m.dwMemoryLoad);
    g_use[2] = -1;
    DWORD size = 0, count = 0;
    if (!g_pdh || PdhCollectQueryData(g_pdh) != ERROR_SUCCESS) return;
    if (PdhGetFormattedCounterArrayW(g_gpu, PDH_FMT_DOUBLE, &size, &count, nullptr) != static_cast<PDH_STATUS>(PDH_MORE_DATA)) return;
    std::vector<BYTE> buf(size);
    auto items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buf.data());
    if (PdhGetFormattedCounterArrayW(g_gpu, PDH_FMT_DOUBLE, &size, &count, items) != ERROR_SUCCESS) return;
    std::vector<std::pair<std::wstring, double>> engines; // add up the processes of each engine
    double most = 0;
    for (DWORD a = 0; a < count; a++)
    {
        const wchar_t* key = wcsstr(items[a].szName, L"luid_");
        if (!key) continue;
        size_t at = 0;
        while (at < engines.size() && engines[at].first != key) at++;
        if (at == engines.size()) engines.push_back({ key, 0 });
        engines[at].second += items[a].FmtValue.doubleValue;
        most = std::max(most, engines[at].second); // the busiest engine, as Task Manager does
    }
    g_use[2] = static_cast<int>(std::min(most, 100.0) + 0.5);
}

// ---------- weather: MET Norway, CC BY 4.0 (commercial use allowed, credit shown) ----------
// before releasing, add a contact (email or website) here: their terms ask for one
static const wchar_t* WeatherAgent = L"RiceNotesCpp/1.0 github.com/a892842486/rice-notes";
struct City { const wchar_t* name; const wchar_t* query; };
static const City Cities[8] = {
    { L"台南", L"lat=22.99&lon=120.21" }, { L"高雄", L"lat=22.63&lon=120.30" },
    { L"嘉義", L"lat=23.48&lon=120.45" }, { L"台中", L"lat=24.15&lon=120.67" },
    { L"新竹", L"lat=24.80&lon=120.97" }, { L"台北", L"lat=25.04&lon=121.56" },
    { L"花蓮", L"lat=23.98&lon=121.60" }, { L"台東", L"lat=22.76&lon=121.14" } };
struct Sky { int city; float temp; std::string code; };
static Sky g_sky{ -1, 0, "" };
static ULONGLONG g_askAt = 0; // next time to ask
static int g_asked = -1;

static void AskWeather(HWND hwnd)
{
    const int city = g_wc.city;
    if (g_asked == city && GetTickCount64() < g_askAt) return;
    g_asked = city;
    g_askAt = GetTickCount64() + 10 * 60000; // a failure is retried in ten minutes
    std::thread([hwnd, city]
    {
        std::string body;
        HINTERNET s = WinHttpOpen(WeatherAgent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
        HINTERNET c = s ? WinHttpConnect(s, L"api.met.no", INTERNET_DEFAULT_HTTPS_PORT, 0) : nullptr;
        const std::wstring path = std::wstring(L"/weatherapi/locationforecast/2.0/compact?") + Cities[city].query;
        HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", path.c_str(), nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE) : nullptr;
        if (r && WinHttpSendRequest(r, nullptr, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr))
        {
            char part[4096];
            DWORD got = 0;
            while (body.size() < 1000000 && WinHttpReadData(r, part, sizeof(part), &got) && got) body.append(part, got);
        }
        for (HINTERNET h : { r, c, s })
            if (h) WinHttpCloseHandle(h);
        const size_t now = body.find("\"instant\"");
        if (now == std::string::npos) return;
        const size_t t = body.find("\"air_temperature\":", now), code = body.find("\"symbol_code\":\"", now);
        if (t == std::string::npos || code == std::string::npos) return;
        const size_t from = code + 15, to = body.find('"', from);
        if (to == std::string::npos) return;
        auto sky = new Sky{ city, static_cast<float>(atof(body.c_str() + t + 18)), body.substr(from, to - from) };
        if (!PostMessageW(hwnd, WM_APP + 20, 0, reinterpret_cast<LPARAM>(sky))) delete sky;
    }).detach();
}

static const wchar_t* SkyName(const std::string& c)
{
    auto has = [&](const char* w) { return c.find(w) != std::string::npos; };
    if (has("thunder")) return L"雷雨";
    if (has("snow") || has("sleet")) return L"雪";
    if (has("heavyrain")) return L"大雨";
    if (has("rain")) return L"有雨";
    if (has("fog")) return L"有霧";
    if (has("partlycloudy")) return L"多雲";
    if (has("cloudy")) return L"陰";
    return L"晴";
}

// ---------- music: what the speakers are playing ----------
constexpr int Bars = 16, Window = 1024;
static IAudioClient* g_audio = nullptr;
static IAudioCaptureClient* g_capture = nullptr;
static WAVEFORMATEX* g_wave = nullptr;
static float g_sample[Window]{}, g_bar[Bars]{};
static int g_at_sample = 0;
static ULONGLONG g_retry = 0;

static void StopAudio()
{
    if (g_audio) g_audio->Stop();
    if (g_capture) { g_capture->Release(); g_capture = nullptr; }
    if (g_audio) { g_audio->Release(); g_audio = nullptr; }
    if (g_wave) { CoTaskMemFree(g_wave); g_wave = nullptr; }
}
static void StartAudio()
{
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IMMDeviceEnumerator* list = nullptr;
    IMMDevice* out = nullptr;
    bool ok = SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&list)))
        && SUCCEEDED(list->GetDefaultAudioEndpoint(eRender, eConsole, &out))
        && SUCCEEDED(out->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&g_audio)))
        && SUCCEEDED(g_audio->GetMixFormat(&g_wave))
        && SUCCEEDED(g_audio->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, 2000000, 0, g_wave, nullptr))
        && SUCCEEDED(g_audio->GetService(__uuidof(IAudioCaptureClient), reinterpret_cast<void**>(&g_capture)))
        && SUCCEEDED(g_audio->Start());
    if (out) out->Release();
    if (list) list->Release();
    if (!ok) StopAudio();
}
static bool StepAudio() // true: the bars moved
{
    if (!g_capture)
    {
        if (GetTickCount64() >= g_retry) { g_retry = GetTickCount64() + 3000; StartAudio(); }
    }
    bool heard = false;
    UINT32 next = 0;
    while (g_capture)
    {
        if (FAILED(g_capture->GetNextPacketSize(&next))) { StopAudio(); break; } // device changed
        if (!next) break;
        BYTE* data = nullptr;
        UINT32 frames = 0;
        DWORD flags = 0;
        if (FAILED(g_capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr))) break;
        const bool quiet = (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0;
        for (UINT32 f = 0; f < frames; f++)
        {
            const BYTE* p = data + static_cast<size_t>(f) * g_wave->nBlockAlign; // first channel
            g_sample[g_at_sample] = quiet ? 0 : g_wave->wBitsPerSample == 32 ? *reinterpret_cast<const float*>(p)
                : *reinterpret_cast<const short*>(p) / 32768.0f;
            g_at_sample = (g_at_sample + 1) % Window;
        }
        heard = heard || !quiet;
        g_capture->ReleaseBuffer(frames);
    }
    bool moved = false;
    for (int b = 0; b < Bars; b++)
    {
        float level = 0;
        if (heard && g_wave)
        {
            const float hz = 60 * std::pow(200.0f, b / (Bars - 1.0f)); // 60 Hz to 12 kHz
            const float k = 2 * std::cos(6.2831853f * hz / g_wave->nSamplesPerSec);
            float a = 0, z = 0;
            for (int i = 0; i < Window; i++) // Goertzel, oldest sample first
            {
                const float v = g_sample[(g_at_sample + i) % Window] + k * a - z;
                z = a;
                a = v;
            }
            const float mag = std::sqrt(std::max(0.0f, a * a + z * z - k * a * z)) / (Window / 2);
            level = std::clamp((20 * std::log10(mag + 1e-6f) + 55) / 45, 0.0f, 1.0f);
        }
        float now = std::max(level, g_bar[b] * 0.85f); // rise at once, fall softly
        if (now < 0.01f) now = 0;
        moved = moved || std::abs(now - g_bar[b]) > 0.004f;
        g_bar[b] = now;
    }
    return moved;
}

// ---------- windows ----------
static Fit WidgetFit(HWND hwnd, int i) // the design shape, scaled to fit and centred
{
    RECT rc;
    GetClientRect(hwnd, &rc);
    const float k = 96.0f / GetDpiForWindow(hwnd), w = rc.right * k, h = rc.bottom * k;
    const float z = std::min(w / ToolW, h / WidgetH[i]);
    return { z, (w - ToolW * z) / 2, (h - WidgetH[i] * z) / 2 };
}

static void PaintWidget(int i)
{
    HWND hwnd = g_widget[i];
    if (!hwnd) return;
    const uint32_t accent = T().accent[g_toolColor];
    Present(hwnd, T().bg, Mix(T().bg, accent, 0.55f), [&](HDC dc, int w, int h, float scale)
    {
        RECT rc{ 0, 0, w, h };
        g_rt->BindDC(dc, &rc);
        g_rt->BeginDraw();
        const Fit fit = WidgetFit(hwnd, i);
        g_rt->SetTransform(D2D1::Matrix3x2F::Scale(fit.z * scale, fit.z * scale)
            * D2D1::Matrix3x2F::Translation(fit.x * scale, fit.y * scale));
        auto pill = [&](float l, float t, float r, float b, float alpha)
        {
            g_brush->SetColor(D2D1::ColorF(accent, alpha));
            const float round = std::min(r - l, b - t) / 2;
            g_rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(l, t, r, b), round, round), g_brush);
        };
        if (i == 0)
        {
            const wchar_t* names[3] = { L"CPU", L"RAM", L"GPU" };
            for (int k = 0; k < 3; k++)
            {
                const float y = 18 + k * 30.f;
                CText(names[k], D2D1::RectF(14, y, 58, y + 20), 13, Ink(), 0.7f);
                pill(64, y + 7, 196, y + 13, 0.18f);
                if (g_use[k] > 0) pill(64, y + 7, 64 + std::max(6.f, 1.32f * g_use[k]), y + 13, 1);
                CText(g_use[k] < 0 ? L"—" : std::to_wstring(g_use[k]) + L"%", D2D1::RectF(202, y, 248, y + 20), 13, Ink());
            }
        }
        else if (i == 1)
        {
            const bool ready = g_sky.city == g_wc.city;
            CText(std::wstring(Cities[g_wc.city].name) + (ready ? std::wstring(L"・") + SkyName(g_sky.code) : L""),
                D2D1::RectF(0, 10, 260, 34), 14, Ink(), 0.7f);
            wchar_t temp[16] = L"…";
            if (ready) swprintf_s(temp, L"%.0f°", g_sky.temp);
            CText(temp, D2D1::RectF(0, 32, 260, 90), 40, accent);
            CText(L"資料：MET Norway（CC BY 4.0）", D2D1::RectF(0, 92, 260, 110), 10, Ink(), 0.45f);
        }
        else
            for (int k = 0; k < Bars; k++)
            {
                const float x = 26 + k * 13.f, tall = 6 + g_bar[k] * 58;
                pill(x, 78 - tall, x + 7, 78, 0.45f + 0.55f * g_bar[k]);
            }
        if (g_wbar == i) // the same corner toolbar as the time tools
        {
            const float lw = w / scale, z = BarZoom(lw), right = lw / z, left = right - 112;
            const float corner = 14 * GetDpiForWindow(hwnd) / 96.0f / (scale * z);
            g_rt->SetTransform(D2D1::Matrix3x2F::Scale(scale * z, scale * z));
            const bool more = g_wmore == i && !g_widgetPic[i].px.empty();
            g_brush->SetColor(D2D1::ColorF(Mix(T().bg, T().fg, 0.06f), 0.96f));
            FillCorners(D2D1::RectF(left, 0, right, 28), 0, corner, 0, 9);
            if (more) FillCorners(D2D1::RectF(right - 56, 28, right - 28, 56), 0, 0, 9, 9);
            g_brush->SetColor(D2D1::ColorF(T().fg, 0.14f));
            const int top[4] = { 30, 31, 32, 9 };
            for (int k = 0; k < 4; k++)
                if (g_whot == top[k]) FillCorners(D2D1::RectF(left + k * 28.f, 0, left + k * 28.f + 28, 28),
                    0, k == 3 ? corner : 0, 0, k == 0 ? 9.0f : 0);
            if (more && g_whot == 8) FillCorners(D2D1::RectF(right - 56, 28, right - 28, 56), 0, 0, 9, 9);
            g_brush->SetColor(D2D1::ColorF(Ink()));
            const float x = left + 14;
            Stroke(x, 14, 1, -5, 0, 5, 0);
            Stroke(x, 14, 1, 0, -5, 0, 5);
            PinIcon(x + 28, 14, 1, g_wpin[i]);
            Stroke(x + 84, 14, 1, -5, 0, 5, 0); // minus: put away
            if (more) NoPicIcon(right - 42, 42, 1);
            g_brush->SetColor(D2D1::ColorF(accent));
            g_rt->FillEllipse(D2D1::Ellipse({ x + 56, 14 }, 6, 6), g_brush);
        }
        g_rt->SetTransform(D2D1::Matrix3x2F::Identity());
        g_rt->EndDraw();
    }, g_widgetPic[i].px.empty() ? nullptr : &g_widgetPic[i]);
}

static int WidgetHit(HWND hwnd, int i, POINT client) // toolbar buttons only
{
    const float k = 96.0f / GetDpiForWindow(hwnd);
    RECT rc;
    GetClientRect(hwnd, &rc);
    const float s = k / BarZoom(rc.right * k), X = client.x * s, Y = client.y * s, W = rc.right * s;
    if (Y >= 0 && Y < 28 && X >= W - 112 && X < W)
    {
        const int top[4] = { 30, 31, 32, 9 };
        return top[std::min(static_cast<int>((X - (W - 112)) / 28), 3)];
    }
    if (g_wmore == i && !g_widgetPic[i].px.empty() && Y >= 28 && Y < 56 && X >= W - 56 && X < W - 28) return 8;
    return -1;
}

static void WidgetBounds(int i, const RECT& r)
{
    HWND hwnd = g_widget[i];
    const int w = r.right - r.left, h = r.bottom - r.top, d = MulDiv(24, GetDpiForWindow(hwnd), 96);
    SetWindowPos(hwnd, nullptr, r.left, r.top, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowRgn(hwnd, CreateRoundRectRgn(0, 0, w + 1, h + 1, d, d), TRUE);
    PaintWidget(i);
}

static void KeepWidget(int i)
{
    RECT r;
    GetWindowRect(g_widget[i], &r);
    const UINT dpi = GetDpiForWindow(g_widget[i]);
    g_wsize[i][0] = MulDiv(r.right - r.left, 96, dpi);
    g_wsize[i][1] = MulDiv(r.bottom - r.top, 96, dpi);
    g_wc.x[i] = r.left;
    g_wc.y[i] = r.top;
    SaveWidgets();
    SaveWidgetSizes();
}

// after a push, swap or tidy (called from RememberTools)
static void RememberWidgets()
{
    for (auto& item : g_items)
        for (int i = 0; i < 3; i++)
            if (g_widget[i] == item.hwnd)
            {
                g_wc.x[i] = item.goal.x;
                g_wc.y[i] = item.goal.y;
            }
    SaveWidgets();
}

static void SetWidgetBox(HWND hwnd, const RECT& r) // fill and its undo (arrange.h)
{
    for (int i = 0; i < 3; i++)
        if (g_widget[i] == hwnd)
        {
            WidgetBounds(i, r);
            KeepWidget(i);
        }
}

// "same size for all" (tools_actions.h): join the bounce
static void HopWidgets(int k, std::vector<Hop>& hops)
{
    for (int i = 0; i < 3; i++)
    {
        if (g_wpin[i]) continue;
        g_wsize[i][0] = NoteSizes[k][0]; // closed ones open in this shape too
        g_wsize[i][1] = NoteSizes[k][1];
        HWND hwnd = g_widget[i];
        if (!hwnd) continue;
        const UINT dpi = GetDpiForWindow(hwnd);
        const int w = MulDiv(NoteSizes[k][0], dpi, 96), h = MulDiv(NoteSizes[k][1], dpi, 96);
        RECT a;
        GetWindowRect(hwnd, &a);
        const RECT area = WorkArea(a);
        const int x = std::clamp<int>(a.left, area.left, std::max<int>(area.left, area.right - w));
        const int y = std::clamp<int>(a.top, area.top, std::max<int>(area.top, area.bottom - h));
        if (IsWindowVisible(hwnd)) hops.push_back({ hwnd, a, RECT{ x, y, x + w, y + h }, [i] { PaintWidget(i); } });
        else WidgetBounds(i, RECT{ x, y, x + w, y + h });
    }
}
static void KeepWidgets()
{
    for (int i = 0; i < 3; i++)
        if (g_widget[i] && !g_wpin[i]) KeepWidget(i);
    SaveWidgetSizes();
}

// Ctrl+wheel: the same five shapes as the notes and time tools
static void StepWidgetSize(int i, int dir)
{
    HWND hwnd = g_widget[i];
    int now = dir > 0 ? -1 : 0;
    for (int k = 0; k < 5; k++)
        if (g_wsize[i][0] == NoteSizes[k][0] && g_wsize[i][1] == NoteSizes[k][1]) now = k;
    const int* pick = NoteSizes[(now + dir + 5) % 5];
    const UINT dpi = GetDpiForWindow(hwnd);
    const int w = MulDiv(pick[0], dpi, 96), h = MulDiv(pick[1], dpi, 96);
    FinishGlide();
    RECT r;
    GetWindowRect(hwnd, &r);
    const RECT area = WorkArea(r);
    const int x = std::clamp<int>(r.left, area.left, std::max<int>(area.left, area.right - w));
    const int y = std::clamp<int>(r.top, area.top, std::max<int>(area.top, area.bottom - h));
    Spring(hwnd, r, RECT{ x, y, x + w, y + h }, [&] { PaintWidget(i); });
    KeepWidget(i);
}

// a picture dropped on a widget becomes its own background
static void SetWidgetPicture(int i, const std::wstring& from)
{
    if (!AdoptPicture(from, g_widgetPicName[i], g_widgetPic[i])) return;
    PaintWidget(i);
    SaveToolPics();
}
static void DropWidgetPicture(int i)
{
    g_widgetPicName[i].clear();
    g_widgetPic[i] = Picture{};
    SaveToolPics();
    PaintWidget(i);
}

static void ToggleWidget(int i);

static LRESULT CALLBACK WidgetProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    int i = -1;
    for (int k = 0; k < 3; k++)
        if (g_widget[k] == hwnd) i = k;
    if (i < 0) return DefWindowProcW(hwnd, msg, wp, lp);
    const POINT mouse{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
    switch (msg)
    {
    case WM_SYSCOMMAND:
        if ((wp & 0xFFF0) == SC_KEYMENU) return 0; // Alt+wheel must not open a menu
        break;
    case WM_NCHITTEST:
    {
        POINT p = mouse;
        ScreenToClient(hwnd, &p);
        const int code = WidgetHit(hwnd, i, p);
        const int hot = code > 0 ? code : 0;
        const int more = code == 32 || code == 8 ? i : -1; // over the colour dot: offer "remove picture"
        if (g_wbar != i || g_whot != hot || g_wmore != more)
        {
            g_wbar = i;
            g_whot = hot;
            g_wmore = more;
            PaintWidget(i);
        }
        const bool panning = !g_widgetPic[i].px.empty() && GetAsyncKeyState(VK_SHIFT) < 0;
        return code >= 0 || CornerAt(hwnd, p) >= 0 || panning ? HTCLIENT : HTCAPTION;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT)
        {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(hwnd, &p);
            const int c = WidgetHit(hwnd, i, p) >= 0 ? -1 : CornerAt(hwnd, p);
            SetCursor(LoadCursorW(nullptr, c < 0 ? IDC_HAND : EdgeCursor(c)));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN:
    {
        const int code = WidgetHit(hwnd, i, mouse);
        if (!g_widgetPic[i].px.empty() && (wp & MK_SHIFT) && code < 0 && CornerAt(hwnd, mouse) < 0)
        {
            g_wpan = i;
            g_wpanAt = mouse;
            SetCapture(hwnd);
            return 0;
        }
        if (code >= 0 || CornerAt(hwnd, mouse) < 0) return 0;
        FinishGlide();
        g_wedge = CornerAt(hwnd, mouse);
        GetWindowRect(hwnd, &g_edgeFrom);
        GetCursorPos(&g_edgeAt);
        SetCapture(hwnd);
        Blur(hwnd, 0);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (g_wpan == i && GetCapture() == hwnd)
        {
            PlaceIn(hwnd, g_widgetPic[i], float(mouse.x - g_wpanAt.x), float(mouse.y - g_wpanAt.y), 1);
            g_wpanAt = mouse;
            PaintWidget(i);
        }
        else if (g_wedge && GetCapture() == hwnd) WidgetBounds(i, PullEdges(hwnd, g_wedge, 130, 80));
        return 0;
    case WM_CAPTURECHANGED:
        if (g_wpan == i)
        {
            g_wpan = -1;
            SavePos(g_widgetPicName[i], g_widgetPic[i]);
        }
        if (g_wedge)
        {
            g_wedge = 0;
            Blur(hwnd, 3);
            KeepWidget(i);
        }
        return 0;
    case WM_LBUTTONUP:
    {
        if (g_wedge || g_wpan >= 0) { ReleaseCapture(); return 0; }
        const int code = WidgetHit(hwnd, i, mouse);
        if (code == 9) { FocusAway(hwnd); g_wbar = g_wmore = -1; ToggleWidget(i); }
        else if (code == 8) { g_wmore = -1; DropWidgetPicture(i); }
        else if (code == 30) NewNote(Note{});
        else if (code == 31)
        {
            g_wpin[i] = !g_wpin[i];
            SetWindowPos(hwnd, g_wpin[i] ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            std::ofstream(SizeSetting(L"widgetpin.dat").c_str(), std::ios::binary).write(reinterpret_cast<const char*>(g_wpin), sizeof(g_wpin));
            PaintWidget(i);
        }
        else if (code == 32) // the dot: next colour, shared with the time tools
        {
            g_toolColor = (g_toolColor + 1) % 4;
            std::ofstream(ToolColorFile().c_str(), std::ios::binary).put(static_cast<char>(g_toolColor));
            PaintTools();
            for (int k = 0; k < 3; k++) PaintWidget(k);
        }
        return 0;
    }
    case WM_NCLBUTTONDBLCLK: // no maximise; weather: next city
        if (i == 1)
        {
            g_wc.city = (g_wc.city + 1) % 8;
            SaveWidgets();
            AskWeather(hwnd);
            PaintWidget(i);
        }
        return 0;
    case WM_NCRBUTTONUP: TogglePanel(nullptr); return 0;
    case WM_MOUSEACTIVATE: Solo(hwnd, true); return MA_ACTIVATE;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) Solo(hwnd, false);
        break;
    case WM_DROPFILES:
    {
        HDROP drop = reinterpret_cast<HDROP>(wp);
        wchar_t file[MAX_PATH]{};
        DragQueryFileW(drop, 0, file, MAX_PATH);
        DragFinish(drop);
        SetWidgetPicture(i, file);
        return 0;
    }
    case WM_KEYDOWN: // Ctrl+Shift+P: take the picture off
        if (wp == 'P' && GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_SHIFT) < 0)
        {
            DropWidgetPicture(i);
            return 0;
        }
        break;
    case WM_MOUSEWHEEL:
    {
        const int delta = GET_WHEEL_DELTA_WPARAM(wp);
        const bool ctrl = (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL) != 0;
        const bool alt = GetAsyncKeyState(VK_MENU) < 0;
        if (!g_widgetPic[i].px.empty() && (alt || (GET_KEYSTATE_WPARAM(wp) & MK_SHIFT)))
        {
            if (alt) AltWheel(hwnd, g_widgetPic[i], delta, ctrl, [i] { PaintWidget(i); });
            else PlaceIn(hwnd, g_widgetPic[i], 0, 0, delta > 0 ? 1.1f : 1 / 1.1f);
            SavePos(g_widgetPicName[i], g_widgetPic[i]);
            PaintWidget(i);
        }
        else if (ctrl) StepWidgetSize(i, delta > 0 ? 1 : -1);
        return 0;
    }
    case WM_MOVE: // keep the background picture still on the screen
        if (g_mode == 2) PaintWidget(i);
        break;
    case WM_ENTERSIZEMOVE: // same springy snap and push as the notes
    {
        StartPush(hwnd);
        RECT r;
        GetWindowRect(hwnd, &r);
        GetCursorPos(&g_grab);
        g_grab.x -= r.left;
        g_grab.y -= r.top;
        g_raw = g_goal = { r.left, r.top };
        g_off[0] = g_off[1] = g_vel[0] = g_vel[1] = 0;
        g_tick = GetTickCount64();
        SetTimer(hwnd, MoveTimer, 10, nullptr);
        Blur(hwnd, 0);
        return 0;
    }
    case WM_MOVING: // hold Alt to place freely
    {
        RECT& r = *reinterpret_cast<RECT*>(lp);
        POINT c;
        GetCursorPos(&c);
        OffsetRect(&r, c.x - g_grab.x - r.left, c.y - g_grab.y - r.top);
        g_raw = { r.left, r.top };
        RECT snapped = r;
        if (g_snap && GetKeyState(VK_MENU) >= 0)
            SnapRect(hwnd, snapped, c, MulDiv(32, GetDpiForWindow(hwnd), 96));
        g_goal = { snapped.left, snapped.top };
        MovePush(snapped, g_swap && GetKeyState(VK_MENU) >= 0);
        SpringStep(hwnd);
        OffsetRect(&r, std::lround(g_off[0]), std::lround(g_off[1]));
        return TRUE;
    }
    case WM_EXITSIZEMOVE:
    {
        KillTimer(hwnd, MoveTimer);
        RECT now;
        GetWindowRect(hwnd, &now);
        RECT me{ g_goal.x, g_goal.y, g_goal.x + now.right - now.left, g_goal.y + now.bottom - now.top };
        RECT end = DropPush(me, g_swap && GetKeyState(VK_MENU) >= 0);
        if (end.left != me.left || end.top != me.top) // glide into the swapped place
        {
            g_items.push_back({ hwnd, end, { end.left, end.top }, float(now.left), float(now.top) });
            RunGlide();
        }
        else Place(hwnd, end.left, end.top);
        g_wc.x[i] = end.left;
        g_wc.y[i] = end.top;
        RememberTools(); // the tools and widgets that were pushed aside
        for (auto& item : g_items) // and the notes
            if (std::any_of(g_notes.begin(), g_notes.end(), [&](auto& p) { return p->hwnd == item.hwnd; }))
            {
                auto note = reinterpret_cast<Note*>(GetWindowLongPtrW(item.hwnd, GWLP_USERDATA));
                note->x = item.goal.x;
                note->y = item.goal.y;
            }
        Save();
        Blur(hwnd, 3);
        PaintWidget(i);
        return 0;
    }
    case WM_APP + 20:
    {
        std::unique_ptr<Sky> sky(reinterpret_cast<Sky*>(lp));
        g_sky = *sky;
        g_askAt = GetTickCount64() + 60 * 60000; // once an hour is plenty
        PaintWidget(i);
        return 0;
    }
    case WM_TIMER:
    {
        if (wp == MoveTimer) { SpringStep(hwnd); return 0; }
        if (!IsWindowVisible(hwnd))
        {
            if (i == 2) StopAudio(); // put away: stop listening
            return 0;
        }
        // nothing is read or redrawn while a window is being dragged
        GUITHREADINFO gui{ sizeof(gui) };
        if (GetGUIThreadInfo(GetCurrentThreadId(), &gui) && (gui.flags & GUI_INMOVESIZE)) return 0;
        bool draw = false;
        if (g_wbar == i)
        {
            POINT p;
            GetCursorPos(&p);
            if (WindowFromPoint(p) != hwnd) { g_wbar = g_wmore = -1; draw = true; }
        }
        const ULONGLONG t = GetTickCount64();
        const bool due = t - g_wdrawn[i] >= 1000;
        if (i == 0 && due) ReadUse();
        if (i == 1) AskWeather(hwnd);
        if (i == 2 && StepAudio()) draw = true;
        if (due) { g_wdrawn[i] = t; draw = true; }
        if (draw) PaintWidget(i);
        return 0;
    }
    case WM_CLOSE: ToggleWidget(i); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void OpenWidget(int i)
{
    static bool registered = false;
    if (!registered)
    {
        WNDCLASSW wc{};
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = WidgetProc;
        wc.hInstance = g_instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"RiceWidget";
        registered = RegisterClassW(&wc) != 0;
    }
    const UINT dpi = GetDpiForSystem();
    const int w = MulDiv(g_wsize[i][0] ? g_wsize[i][0] : ToolW, dpi, 96);
    const int h = MulDiv(g_wsize[i][1] ? g_wsize[i][1] : WidgetH[i], dpi, 96);
    const int d = MulDiv(24, dpi, 96);
    const RECT area = WorkArea(RECT{ g_wc.x[i], g_wc.y[i], g_wc.x[i] + w, g_wc.y[i] + h });
    g_wc.x[i] = std::clamp<int>(g_wc.x[i], area.left, std::max<int>(area.left, area.right - w));
    g_wc.y[i] = std::clamp<int>(g_wc.y[i], area.top, std::max<int>(area.top, area.bottom - h));
    HWND hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW, L"RiceWidget", WidgetNames[i], WS_POPUP,
        g_wc.x[i], g_wc.y[i], w, h, FindWindowW(L"Progman", nullptr), nullptr, g_instance, nullptr);
    if (!hwnd) return;
    g_widget[i] = hwnd;
    DragAcceptFiles(hwnd, TRUE);
    ImmAssociateContext(hwnd, nullptr);
    if (i == 0)
    {
        g_total = 0;
        if (PdhOpenQueryW(nullptr, 0, &g_pdh) == ERROR_SUCCESS)
        {
            PdhAddEnglishCounterW(g_pdh, L"\\GPU Engine(*)\\Utilization Percentage", 0, &g_gpu);
            PdhCollectQueryData(g_pdh);
        }
        ReadUse();
    }
    if (i == 1) AskWeather(hwnd);
    PaintWidget(i);
    SetWindowRgn(hwnd, CreateRoundRectRgn(0, 0, w + 1, h + 1, d, d), TRUE);
    Blur(hwnd, 3);
    Solo(hwnd, true);
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    if (g_wpin[i]) SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetTimer(hwnd, 1, i == 2 ? 33 : 200, nullptr);
}

static void ToggleWidget(int i)
{
    HWND hwnd = g_widget[i];
    g_wc.on[i] = !hwnd;
    if (hwnd)
    {
        g_widget[i] = nullptr;
        DestroyWindow(hwnd);
        if (i == 0 && g_pdh) { PdhCloseQuery(g_pdh); g_pdh = nullptr; }
        if (i == 1) g_asked = g_sky.city; // keep what we have, ask again when it is due
        if (i == 2) StopAudio();
    }
    else OpenWidget(i);
    SaveWidgets();
}

static bool MusicOpen() { return g_widget[2] != nullptr; }
static void ToggleMusic() { ToggleWidget(2); }

// is anything coming out of the speakers? only the + menu asks, so it works with the widget closed
static bool MusicPlaying()
{
    static IAudioMeterInformation* meter = nullptr;
    static ULONGLONG made = 0, heard = 0;
    const ULONGLONG now = GetTickCount64();
    if (!made || now - made > 3000) // look again now and then: the output device may change
    {
        made = now;
        if (meter) { meter->Release(); meter = nullptr; }
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        IMMDeviceEnumerator* list = nullptr;
        IMMDevice* out = nullptr;
        if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&list)))
            && SUCCEEDED(list->GetDefaultAudioEndpoint(eRender, eConsole, &out)))
            out->Activate(__uuidof(IAudioMeterInformation), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&meter));
        if (out) out->Release();
        if (list) list->Release();
    }
    float peak = 0;
    if (meter && SUCCEEDED(meter->GetPeakValue(&peak)) && peak > 0.001f) heard = now;
    return heard && now - heard < 500; // short gaps don't stop the dance
}

static void StartWidgets()
{
    WidgetCfg c;
    std::ifstream f(WidgetFile().c_str(), std::ios::binary);
    if (f.read(reinterpret_cast<char*>(&c), sizeof(c))) g_wc = c;
    g_wc.city = std::clamp(g_wc.city, 0, 7);
    int z[3][2]{};
    if (std::ifstream(SizeSetting(L"widgetsize.dat").c_str(), std::ios::binary).read(reinterpret_cast<char*>(z), sizeof(z)))
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 2; j++) g_wsize[i][j] = z[i][j] ? std::clamp(z[i][j], 80, 4000) : 0;
    std::ifstream(SizeSetting(L"widgetpin.dat").c_str(), std::ios::binary).read(reinterpret_cast<char*>(g_wpin), sizeof(g_wpin));
    for (int i = 0; i < 3; i++)
        if (g_wc.on[i]) OpenWidget(i);
}
