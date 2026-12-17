#include "Converter.h"

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Data.Pdf.h>
#include <winrt/Windows.Graphics.Imaging.h>

#include <roapi.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <stdexcept>

using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Storage;
using namespace winrt::Windows::Storage::Streams;
using namespace winrt::Windows::Data::Pdf;
using namespace winrt::Windows::Graphics::Imaging;

namespace
{

// C++/WinRT activation needs both COM and WinRT initialized on this STA.
// Using the C APIs directly keeps this valid across all SDK versions.
struct ApartmentScope
{
    ApartmentScope()
    {
        check_hresult(::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
        check_hresult(::RoInitialize(RO_INIT_SINGLETHREADED));
    }

    ~ApartmentScope()
    {
        ::RoUninitialize();
        ::CoUninitialize();
    }
};

guid EncoderId(ImageFormat format)
{
    switch (format)
    {
    case ImageFormat::Jpeg: return BitmapEncoder::JpegEncoderId();
    case ImageFormat::Bmp:  return BitmapEncoder::BmpEncoderId();
    case ImageFormat::Tiff: return BitmapEncoder::TiffEncoderId();
    case ImageFormat::Gif:  return BitmapEncoder::GifEncoderId();
    default:                return BitmapEncoder::PngEncoderId();
    }
}

std::wstring OutputPath(const ConvertOptions& options, uint32_t page)
{
    std::wstring dir = options.outputDir;
    if (!dir.empty() && dir.back() != L'\\' && dir.back() != L'/') dir += L'\\';
    return dir + options.prefix + L"_" + std::to_wstring(page) + L"." + FormatExt(options.format);
}

bool WriteBytesToFile(const std::wstring& path, const std::vector<uint8_t>& bytes)
{
    // CREATE_ALWAYS implements the "overwrite same-name files" contract.
    HANDLE file = ::CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;

    DWORD written = 0;
    BOOL ok = TRUE;
    if (!bytes.empty())
    {
        ok = ::WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
    }
    ::CloseHandle(file);
    return ok && written == bytes.size();
}

IAsyncAction ConvertAsync(ConversionJob* job)
{
    const ConvertOptions& options = job->options;
    const HWND target = options.notifyHwnd;

    PostString(target, WM_APP_STATUS, L"正在打开 PDF...");
    StorageFile file = co_await StorageFile::GetFileFromPathAsync(options.pdfPath);
    PdfDocument document = co_await PdfDocument::LoadFromFileAsync(file);
    const uint32_t pageCount = document.PageCount();

    if (pageCount == 0)
    {
        PostString(target, WM_APP_STATUS, L"PDF 没有页面。");
        co_return;
    }

    // PdfPage::Dimensions is in device-independent pixels (96 DPI).
    const double scale = static_cast<double>(options.dpi) / 96.0;

    for (uint32_t i = 0; i < pageCount; ++i)
    {
        if (job->cancel.load()) co_return;

        PostString(target, WM_APP_STATUS,
            L"正在处理第 " + std::to_wstring(i + 1) + L" / " +
            std::to_wstring(pageCount) + L" 页...");

        PdfPage page = document.GetPage(i);
        const auto dims = page.Dimensions().MediaBox();
        const uint32_t width = std::max<uint32_t>(1U,
            static_cast<uint32_t>(std::lround(dims.Width * scale)));
        const uint32_t height = std::max<uint32_t>(1U,
            static_cast<uint32_t>(std::lround(dims.Height * scale)));

        PdfPageRenderOptions renderOptions;
        renderOptions.DestinationWidth(width);
        renderOptions.DestinationHeight(height);

        InMemoryRandomAccessStream rendered;
        co_await page.RenderToStreamAsync(rendered, renderOptions);

        // Rendered output is decoded and re-encoded into the requested format.
        rendered.Seek(0);
        BitmapDecoder decoder = co_await BitmapDecoder::CreateAsync(rendered);
        BitmapFrame frame = co_await decoder.GetFrameAsync(0);
        SoftwareBitmap bitmap = co_await frame.GetSoftwareBitmapAsync();
        if (bitmap.BitmapPixelFormat() != BitmapPixelFormat::Bgra8)
        {
            bitmap = SoftwareBitmap::Convert(bitmap, BitmapPixelFormat::Bgra8);
        }

        InMemoryRandomAccessStream encoded;
        BitmapEncoder encoder = co_await BitmapEncoder::CreateAsync(EncoderId(options.format), encoded);
        encoder.SetSoftwareBitmap(bitmap);
        co_await encoder.FlushAsync();

        // DataReader pulls the encoded bytes out of the WinRT stream for disk IO.
        encoded.Seek(0);
        const uint64_t size = encoded.Size();
        DataReader reader(encoded.GetInputStreamAt(0));
        co_await reader.LoadAsync(static_cast<uint32_t>(size));
        std::vector<uint8_t> bytes(static_cast<size_t>(size));
        reader.ReadBytes(bytes);
        reader.Close();

        const std::wstring outPath = OutputPath(options, i + 1);
        if (!WriteBytesToFile(outPath, bytes))
        {
            throw std::runtime_error("Unable to write output image.");
        }

        PostString(target, WM_APP_LOG, L"已导出: " + outPath);
        PostMessageW(target, WM_APP_PROGRESS,
            static_cast<WPARAM>((i + 1) * 100 / pageCount), 0);
    }
}

winrt::fire_and_forget RunAsync(ConversionJob* job, DWORD threadId)
{
    int result = 1; // success
    try
    {
        co_await ConvertAsync(job);
    }
    catch (const hresult_error& error)
    {
        result = -1;
        PostString(job->options.notifyHwnd, WM_APP_LOG,
            L"转换失败: " + std::wstring(error.message().c_str()));
    }
    catch (...)
    {
        result = -1;
        PostString(job->options.notifyHwnd, WM_APP_LOG, L"转换失败: 未知错误。");
    }

    if (result == 1 && job->cancel.load()) result = 0;
    if (job->options.notifyHwnd)
    {
        PostMessageW(job->options.notifyHwnd, WM_APP_DONE, static_cast<WPARAM>(result), 0);
    }
    job->completion.set_value(result);

    // Unblock the STA message pump once the coroutine has fully finished.
    ::PostThreadMessageW(threadId, WM_QUIT, 0, 0);
}

} // namespace

namespace Converter
{

DWORD WINAPI ThreadProc(LPVOID parameter)
{
    auto* job = static_cast<ConversionJob*>(parameter);
    ApartmentScope apartment;

    const DWORD threadId = ::GetCurrentThreadId();
    RunAsync(job, threadId);

    MSG msg{};
    while (::GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        ::TranslateMessage(&msg);
        ::DispatchMessageW(&msg);
    }
    return 0;
}

int RunCli(const ConvertOptions& options)
{
    auto job = std::make_unique<ConversionJob>();
    job->options = options;
    job->options.notifyHwnd = nullptr;
    auto completion = job->completion.get_future();

    ApartmentScope apartment;
    const DWORD threadId = ::GetCurrentThreadId();
    RunAsync(job.get(), threadId);

    MSG msg{};
    while (completion.wait_for(std::chrono::seconds(0)) != std::future_status::ready &&
           ::GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        ::TranslateMessage(&msg);
        ::DispatchMessageW(&msg);
    }
    return completion.get();
}

} // namespace Converter
