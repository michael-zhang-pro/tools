#pragma once

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cwchar>
#include <future>
#include <string>
#include <utility>
#include <vector>

// ---------------------------------------------------------------- control ids
constexpr int IDC_SELECT_PDF_BTN = 1001;
constexpr int IDC_PREFIX_EDIT    = 1002;
constexpr int IDC_DPI_EDIT       = 1003;
constexpr int IDC_FORMAT_COMBO   = 1004;
constexpr int IDC_OUTDIR_EDIT    = 1005;
constexpr int IDC_BROWSE_OUT_BTN = 1006;
constexpr int IDC_PROGRESS       = 1007;
constexpr int IDC_STATUS_TEXT    = 1008;
constexpr int IDC_LOG_EDIT       = 1009;
constexpr int IDC_CANCEL_BTN     = 1010;
constexpr int IDC_START_BTN      = 1011;

// ----------------------------------------------------------- custom messages
constexpr UINT WM_APP_PROGRESS  = WM_APP + 1; // wParam = percent
constexpr UINT WM_APP_STATUS    = WM_APP + 2; // lParam = new std::wstring*
constexpr UINT WM_APP_LOG       = WM_APP + 3; // lParam = new std::wstring*
constexpr UINT WM_APP_DONE      = WM_APP + 4; // wParam = 1 ok / 0 cancelled / -1 error
constexpr UINT WM_APP_DROPFILES = WM_APP + 5; // lParam = new std::vector<std::wstring>*

// ------------------------------------------------------------------- palette
// Warm paper + ink brown, inspired by architectural print advertising.
constexpr COLORREF CLR_BG         = RGB(238, 235, 228); // #EEEBE4
constexpr COLORREF CLR_TEXT       = RGB( 58,  41,  31); // #3A291F
constexpr COLORREF CLR_ACCENT     = RGB(133,  85,  45); // #85552D
constexpr COLORREF CLR_ACCENT_DARK= RGB( 99,  62,  32); // #633E20
constexpr COLORREF CLR_SUCCESS    = RGB( 70, 111,  78);
constexpr COLORREF CLR_BORDER     = RGB(203, 194, 180);
constexpr COLORREF CLR_MUTED      = RGB(112, 102,  91);
constexpr COLORREF CLR_FAINT      = RGB(216, 208, 196);
constexpr COLORREF CLR_DROP_BG    = RGB(248, 246, 241);
constexpr COLORREF CLR_DROP_HOVER = RGB(236, 219, 198);
constexpr COLORREF CLR_PANEL_BG   = RGB(247, 245, 240);
constexpr COLORREF CLR_WHITE      = RGB(255, 255, 255);

// -------------------------------------------------------------------- formats
enum class ImageFormat { Png, Jpeg, Bmp, Tiff, Gif };

inline const wchar_t* FormatName(ImageFormat f)
{
    switch (f)
    {
    case ImageFormat::Jpeg: return L"JPEG (.jpg)";
    case ImageFormat::Bmp:  return L"BMP (.bmp)";
    case ImageFormat::Tiff: return L"TIFF (.tif)";
    case ImageFormat::Gif:  return L"GIF (.gif)";
    default:                return L"PNG (.png)";
    }
}

inline const wchar_t* FormatExt(ImageFormat f)
{
    switch (f)
    {
    case ImageFormat::Jpeg: return L"jpg";
    case ImageFormat::Bmp:  return L"bmp";
    case ImageFormat::Tiff: return L"tif";
    case ImageFormat::Gif:  return L"gif";
    default:                return L"png";
    }
}

inline ImageFormat ParseFormat(const std::wstring& text)
{
    if (_wcsicmp(text.c_str(), L"JPG") == 0 || _wcsicmp(text.c_str(), L"JPEG") == 0)
        return ImageFormat::Jpeg;
    if (_wcsicmp(text.c_str(), L"BMP") == 0) return ImageFormat::Bmp;
    if (_wcsicmp(text.c_str(), L"TIF") == 0 || _wcsicmp(text.c_str(), L"TIFF") == 0)
        return ImageFormat::Tiff;
    if (_wcsicmp(text.c_str(), L"GIF") == 0) return ImageFormat::Gif;
    return ImageFormat::Png;
}

inline bool IsPdfPath(const std::wstring& p)
{
    return p.size() >= 4 && _wcsicmp(p.c_str() + p.size() - 4, L".pdf") == 0;
}

inline HFONT MakeFont(int pointSize, bool bold, const wchar_t* face = L"Microsoft YaHei UI")
{
    return CreateFontW(-MulDiv(pointSize, 96, 72), 0, 0, 0,
        bold ? FW_BOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
        OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, face);
}

// Ownership of the allocated object transfers to the window via PostMessage.
inline void PostString(HWND hwnd, UINT msg, const std::wstring& text)
{
    if (!hwnd) return;
    auto* p = new std::wstring(text);
    if (!PostMessageW(hwnd, msg, 0, reinterpret_cast<LPARAM>(p))) delete p;
}

inline void PostPaths(HWND hwnd, UINT msg, std::vector<std::wstring>&& paths)
{
    if (!hwnd) return;
    auto* p = new std::vector<std::wstring>(std::move(paths));
    if (!PostMessageW(hwnd, msg, 0, reinterpret_cast<LPARAM>(p))) delete p;
}

// ------------------------------------------------------------ conversion job
struct ConvertOptions
{
    std::wstring pdfPath;
    std::wstring outputDir;
    std::wstring prefix = L"page";
    int dpi = 300;
    ImageFormat format = ImageFormat::Png;
    HWND notifyHwnd = nullptr;
};

struct ConversionJob
{
    ConvertOptions options;
    std::atomic<bool> cancel{false};
    HANDLE thread = nullptr;
    std::promise<int> completion;
};
