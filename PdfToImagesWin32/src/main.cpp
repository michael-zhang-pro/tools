#include "AppWindow.h"
#include "Converter.h"

#include <objbase.h>
#include <shellapi.h>

namespace
{
int RunCli(int argc, LPWSTR* argv)
{
    // pdf_to_images --cli <pdf> <prefix> <dpi> <format> <outdir>
    if (argc < 7) return 2;

    ConvertOptions options;
    options.pdfPath = argv[2];
    options.prefix = argv[3];
    options.dpi = _wtoi(argv[4]);
    options.format = ParseFormat(argv[5]);
    options.outputDir = argv[6];

    if (options.pdfPath.empty() || !IsPdfPath(options.pdfPath) || options.dpi < 50 || options.dpi > 1200)
        return 2;
    if (options.prefix.empty()) options.prefix = L"page";

    if (!options.outputDir.empty())
        ::CreateDirectoryW(options.outputDir.c_str(), nullptr);

    return Converter::RunCli(options);
}
} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow)
{
    int argc = 0;
    LPWSTR* argv = ::CommandLineToArgvW(::GetCommandLineW(), &argc);
    if (!argv) return 2;

    int result = 0;
    bool cli = argc >= 2 && _wcsicmp(argv[1], L"--cli") == 0;
    if (cli)
    {
        result = RunCli(argc, argv);
    }
    else
    {
        ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

        if (!AppWindow::Register(hInstance)) result = 3;
        else if (!AppWindow::Create(hInstance, nCmdShow)) result = 4;
        else
        {
            MSG msg{};
            while (::GetMessageW(&msg, nullptr, 0, 0) > 0)
            {
                ::TranslateMessage(&msg);
                ::DispatchMessageW(&msg);
            }
        }

        ::CoUninitialize();
    }

    ::LocalFree(argv);
    return result;
}
