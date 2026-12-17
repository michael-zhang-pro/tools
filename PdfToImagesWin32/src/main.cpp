#include "Common.h"
#include <objbase.h>
#include "AppWindow.h"

#include <commctrl.h>

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow)
{
    // IFileDialog / shell drag-drop / C++/WinRT activation all need COM on the UI thread.
    ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES | ICC_PROGRESS_CLASS;
    ::InitCommonControlsEx(&icc);

    if (!AppWindow::Register(hInst))
    {
        MessageBoxW(nullptr, L"窗口类注册失败。", L"PDF 转图片", MB_ICONERROR);
        ::CoUninitialize();
        return 1;
    }

    HWND hwnd = AppWindow::Create(hInst, nCmdShow);
    if (!hwnd)
    {
        MessageBoxW(nullptr, L"窗口创建失败。", L"PDF 转图片", MB_ICONERROR);
        ::CoUninitialize();
        return 1;
    }

    MSG msg{};
    while (::GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        ::TranslateMessage(&msg);
        ::DispatchMessageW(&msg);
    }

    ::CoUninitialize();
    return static_cast<int>(msg.wParam);
}
