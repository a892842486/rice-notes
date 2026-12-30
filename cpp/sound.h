// alert sounds for pomodoro, countdown and alarm: made from a few notes, no sound files.
// included by tools.h before tools_draw.h
#pragma once
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")

struct SoundNote { float hz, at, len; };
struct SoundKind { const wchar_t* name; int wave; int count; SoundNote note[4]; }; // wave: 0 sine, 1 square, 2 triangle

constexpr int SoundN = 10, SoundMute = 10;
static const SoundKind Sounds[SoundN] = {
    { L"柔和", 0, 2, { { 440, 0, 0.6f }, { 659, 0.4f, 0.8f } } },
    { L"鈴聲", 0, 2, { { 784, 0, 0.8f }, { 1046, 0.5f, 1.1f } } },
    { L"嗶嗶", 1, 3, { { 880, 0, 0.13f }, { 880, 0.25f, 0.13f }, { 880, 0.5f, 0.13f } } },
    { L"完成", 0, 3, { { 523, 0, 0.25f }, { 659, 0.22f, 0.25f }, { 784, 0.44f, 0.65f } } },
    { L"木魚", 2, 2, { { 330, 0, 0.09f }, { 260, 0.3f, 0.1f } } },
    { L"風鈴", 0, 3, { { 1046, 0, 0.8f }, { 1318, 0.2f, 0.8f }, { 1568, 0.4f, 1 } } },
    { L"水滴", 0, 2, { { 1200, 0, 0.12f }, { 800, 0.15f, 0.25f } } },
    { L"電子", 2, 3, { { 1000, 0, 0.12f }, { 1500, 0.15f, 0.12f }, { 1000, 0.3f, 0.12f } } },
    { L"晨光", 0, 4, { { 392, 0, 0.4f }, { 523, 0.3f, 0.4f }, { 659, 0.6f, 0.4f }, { 784, 0.9f, 0.8f } } },
    { L"禪", 0, 2, { { 220, 0, 1.8f }, { 440, 0, 1.2f } } },
};

static int g_soundOf[3] = { 0, 1, 8 }; // pomodoro, countdown, alarm
static int g_soundPick = -1;           // tool whose sound list is open

static int SoundSlot(int tool) { return tool == 1 ? 0 : tool == 2 ? 1 : 2; }

static void LoadSounds()
{
    std::ifstream f(SizeSetting(L"sounds.dat").c_str(), std::ios::binary);
    int saved[3];
    if (f.read(reinterpret_cast<char*>(saved), sizeof(saved)))
        for (int k = 0; k < 3; k++) g_soundOf[k] = std::clamp(saved[k], 0, SoundMute);
}
static void SaveSounds()
{
    std::ofstream(SizeSetting(L"sounds.dat").c_str(), std::ios::binary).write(reinterpret_cast<const char*>(g_soundOf), sizeof(g_soundOf));
}

static float SoundLength(int s)
{
    float end = 0;
    for (int i = 0; s < SoundN && i < Sounds[s].count; i++) end = std::max(end, Sounds[s].note[i].at + Sounds[s].note[i].len);
    return end;
}
// milliseconds from one ring to the next
static ULONGLONG SoundGap(int tool)
{
    return std::max<ULONGLONG>(1200, static_cast<ULONGLONG>((SoundLength(g_soundOf[SoundSlot(tool)]) + 0.5f) * 1000));
}

static void StopSound() { PlaySoundW(nullptr, nullptr, 0); }

static void PlayTool(int tool)
{
    const int s = g_soundOf[SoundSlot(tool)];
    if (s >= SoundN) return;
    static std::vector<uint8_t> wave; // must outlive the playing
    StopSound();
    constexpr int Rate = 44100;
    const int count = static_cast<int>(SoundLength(s) * Rate) + 1;
    std::vector<float> mix(count, 0.0f);
    const SoundKind& k = Sounds[s];
    const float loud = k.wave == 1 ? 0.12f : k.wave == 2 ? 0.45f : 0.35f;
    for (int n = 0; n < k.count; n++)
    {
        const SoundNote& t = k.note[n];
        const int from = static_cast<int>(t.at * Rate), len = static_cast<int>(t.len * Rate);
        for (int i = 0; i < len && from + i < count; i++)
        {
            const float sec = static_cast<float>(i) / Rate, phase = std::fmod(t.hz * sec, 1.0f);
            const float v = k.wave == 0 ? std::sin(phase * 6.2831853f) : k.wave == 1 ? (phase < 0.5f ? 1.0f : -1.0f)
                : 1 - 4 * std::fabs(phase - 0.5f);
            // a quick soft start, then fading to nothing by the end of the note
            mix[from + i] += v * loud * std::min(1.0f, sec / 0.012f) * std::exp(-5.5f * sec / t.len)
                * std::min(1.0f, (len - i) / 400.0f);
        }
    }
    const uint32_t data = static_cast<uint32_t>(count * 2);
    wave.assign(44 + data, 0);
    auto put = [&](int at, uint32_t v, int bytes) { for (int b = 0; b < bytes; b++) wave[at + b] = static_cast<uint8_t>(v >> (8 * b)); };
    memcpy(wave.data(), "RIFF", 4);
    put(4, 36 + data, 4);
    memcpy(wave.data() + 8, "WAVEfmt ", 8);
    put(16, 16, 4);
    put(20, 1, 2);
    put(22, 1, 2);
    put(24, Rate, 4);
    put(28, Rate * 2, 4);
    put(32, 2, 2);
    put(34, 16, 2);
    memcpy(wave.data() + 36, "data", 4);
    put(40, data, 4);
    for (int i = 0; i < count; i++)
        put(44 + i * 2, static_cast<uint16_t>(static_cast<int16_t>(std::clamp(mix[i], -1.0f, 1.0f) * 32000)), 2);
    PlaySoundW(reinterpret_cast<LPCWSTR>(wave.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

// the list: codes 101 + sound (the last one is mute), three in a row
static D2D1_RECT_F SoundCell(int k)
{
    const float x = 14 + (k % 3) * 79.f, y = 44 + (k / 3) * 34.f;
    return D2D1::RectF(x, y, x + 74, y + 29);
}
