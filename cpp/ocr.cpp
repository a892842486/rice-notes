// its own file: the WinRT headers are large and slow to compile
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Media.Ocr.h>
#include <winrt/Windows.Security.Cryptography.h>
#include <winrt/Windows.Storage.Streams.h>
#include "ocr.h"

using namespace winrt::Windows::Media::Ocr;
using namespace winrt::Windows::Graphics::Imaging;
using winrt::Windows::Globalization::Language;

int OcrLongestSide() { return 2600; } // OcrEngine::MaxImageDimension

// words joined with spaces, except around Chinese and Japanese characters
static std::wstring Read(const Language& lang, const SoftwareBitmap& picture)
{
    std::wstring all;
    const OcrEngine engine = OcrEngine::TryCreateFromLanguage(lang);
    if (!engine) return all;
    for (const auto& line : engine.RecognizeAsync(picture).get().Lines())
    {
        std::wstring s;
        for (const auto& word : line.Words())
        {
            const std::wstring w{ word.Text() };
            if (!s.empty() && !w.empty() && s.back() < 0x2E80 && w.front() < 0x2E80) s += L' ';
            s += w;
        }
        if (!all.empty()) all += L"\r\n";
        all += s;
    }
    return all;
}

static void Count(const std::wstring& s, int& kana, int& han)
{
    kana = han = 0;
    for (wchar_t c : s)
    {
        if (c >= 0x3041 && c <= 0x30FA) kana++;
        if (c >= 0x4E00 && c <= 0x9FFF) han++;
    }
}

bool OcrText(std::vector<uint32_t> px, int w, int h, std::wstring& out)
{
    bool ok = false;
    try
    {
        winrt::init_apartment();
        {
            for (auto& p : px) p |= 0xFF000000;
            const auto bytes = reinterpret_cast<const uint8_t*>(px.data());
            const auto buffer = winrt::Windows::Security::Cryptography::CryptographicBuffer::CreateFromByteArray(
                winrt::array_view<const uint8_t>(bytes, bytes + px.size() * 4));
            const SoftwareBitmap picture = SoftwareBitmap::CreateCopyFromBuffer(buffer, BitmapPixelFormat::Bgra8, w, h);

            // each recogniser knows one language (plus Latin letters): try them and keep what fits
            Language ja{ nullptr }, zh{ nullptr }, en{ nullptr }, any{ nullptr };
            for (const auto& lang : OcrEngine::AvailableRecognizerLanguages())
            {
                const std::wstring tag{ lang.LanguageTag() };
                if (!any) any = lang;
                if (tag.rfind(L"ja", 0) == 0) ja = lang;
                else if (tag.rfind(L"en", 0) == 0) en = lang;
                else if (tag.rfind(L"zh", 0) == 0 && (!zh || tag.find(L"Hant") != std::wstring::npos)) zh = lang;
            }
            if (any)
            {
                ok = true;
                int kana = 0, han = 0;
                std::wstring japanese;
                if (ja)
                {
                    japanese = Read(ja, picture);
                    Count(japanese, kana, han);
                }
                if (ja && kana >= 2 && kana * 10 >= han) out = japanese;
                else
                {
                    if (zh) out = Read(zh, picture);
                    Count(out, kana, han);
                    if (han == 0 && en) out = Read(en, picture);
                    else if (!zh) out = ja ? japanese : Read(any, picture);
                }
            }
        }
        winrt::clear_factory_cache();
        winrt::uninit_apartment();
    }
    catch (...) { ok = false; }
    return ok;
}
