#include "AppWindow.h"
#include "Converter.h"

#include <commctrl.h>
#include <objbase.h>
#include <shellapi.h>
#include <shobjidl_core.h>

#include <algorithm>
#include <cstdlib>

namespace
{

bool PickFile(HWND owner, bool folder, const wchar_t* title, std::wstring& result)
{
    IFileDialog* dialog = nullptr;
    HRESULT hr = ::CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL,
        IID_PPV_ARGS(&dialog));
    if (FAILED(hr) || !dialog) return false;

    bool picked = false;
    do
    {
        dialog->SetTitle(title);
        if (folder)
        {
            DWORD options = 0;
            dialog->GetOptions(&options);
            dialog->SetOptions(options | FOS_PICKFOLDERS);
        }
        else
        {
            const COMDLG_FILTERSPEC filters[] =
            {
                {L"PDF 文件 (*.pdf)", L"*.pdf"},
                {L"所有文件 (*.*)", L"*.*"}
            };
            dialog->SetFileTypes(2, filters);
            dialog->SetFileTypeIndex(0);
        }
        if (FAILED(dialog->Show(owner))) break;

        IShellItem* item = nullptr;
        if (FAILED(dialog->GetResult(&item))) break;
        PWSTR path = nullptr;
        hr = item->GetDisplayName(SIGDN_FILESYSPATH, &path);
        if (SUCCEEDED(hr) && path)
        {
            result = path;
            ::CoTaskMemFree(path);
            picked = true;
        }
        item->Release();
    } while (false);

    dialog->Release();
    return picked;
}

void Move(HWND window, int x, int y, int w, int h)
{
    ::SetWindowPos(window, nullptr, x, y, w, h,
        SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

void DrawOutline(HDC hdc, const RECT& rect, COLORREF color)
{
    HBRUSH previous = static_cast<HBRUSH>(::SelectObject(hdc, ::GetStockObject(NULL_BRUSH)));
    HPEN pen = ::CreatePen(PS_SOLID, 1, color);
    HPEN oldPen = static_cast<HPEN>(::SelectObject(hdc, pen));
    ::Rectangle(hdc, rect.left, rect.top, rect.right, rect.bottom);
    ::SelectObject(hdc, oldPen);
    ::SelectObject(hdc, previous);
    ::DeleteObject(pen);
}

} // namespace

bool AppWindow::Register(HINSTANCE hInst)
{
    WNDCLASSW wc{};
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hIcon = ::LoadIconW(nullptr, IDI_APPLICATION);
    wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = L"PdfToImagesWin32";
    if (::RegisterClassW(&wc) == 0) return false;
    return DropZone::Register(hInst);
}

HWND AppWindow::Create(HINSTANCE hInst, int nCmdShow)
{
    RECT nonClient{0, 0, 0, 0};
    ::AdjustWindowRectEx(&nonClient, WS_OVERLAPPEDWINDOW, FALSE, 0);
    const int clientWidth = 1000 - (nonClient.right - nonClient.left);
    const int clientHeight = 640 - (nonClient.bottom - nonClient.top);

    HWND hwnd = ::CreateWindowExW(0, L"PdfToImagesWin32", L"PDF 逐页导出",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
        clientWidth, clientHeight, nullptr, nullptr, hInst, nullptr);
    if (!hwnd) return nullptr;

    ::ShowWindow(hwnd, nCmdShow);
    ::UpdateWindow(hwnd);
    return hwnd;
}

LRESULT CALLBACK AppWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_GETMINMAXINFO)
    {
        auto* limits = reinterpret_cast<MINMAXINFO*>(lParam);
        limits->ptMinTrackSize.x = 900;
        limits->ptMinTrackSize.y = 700;
        return 0;
    }

    AppWindow* self = nullptr;
    if (msg == WM_NCCREATE)
    {
        self = new AppWindow(hwnd);
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    else
    {
        self = reinterpret_cast<AppWindow*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self) return ::DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg)
    {
    case WM_CREATE:
        self->OnCreate(reinterpret_cast<HINSTANCE>(
            reinterpret_cast<CREATESTRUCTW*>(lParam)->hInstance));
        return 0;
    case WM_SIZE:
        self->OnSize(LOWORD(lParam), HIWORD(lParam));
        return 0;
    case WM_PAINT:
        self->OnPaint();
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_COMMAND:
        self->OnCommand(wParam, lParam);
        return 0;
    case WM_DRAWITEM:
        self->OnDrawItem(reinterpret_cast<DRAWITEMSTRUCT*>(lParam));
        return TRUE;
    case WM_CTLCOLORSTATIC:
    {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        ::SetTextColor(hdc, CLR_TEXT);
        ::SetBkMode(hdc, TRANSPARENT);
        return reinterpret_cast<LRESULT>(::GetStockObject(NULL_BRUSH));
    }
    case WM_APP_PROGRESS:
        self->OnProgress(static_cast<int>(wParam));
        return 0;
    case WM_APP_STATUS:
    {
        auto* text = reinterpret_cast<std::wstring*>(lParam);
        if (text) { self->OnStatus(*text); delete text; }
        return 0;
    }
    case WM_APP_LOG:
    {
        auto* text = reinterpret_cast<std::wstring*>(lParam);
        if (text) { self->OnLog(*text); delete text; }
        return 0;
    }
    case WM_APP_DROPFILES:
    {
        auto* paths = reinterpret_cast<std::vector<std::wstring>*>(lParam);
        if (paths) { self->OnDroppedFiles(*paths); delete paths; }
        return 0;
    }
    case WM_APP_DONE:
        self->OnDone(static_cast<int>(wParam));
        return 0;
    case WM_CLOSE:
        ::DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        self->Shutdown();
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        delete self;
        ::PostQuitMessage(0);
        return 0;
    }
    return ::DefWindowProcW(hwnd, msg, wParam, lParam);
}

void AppWindow::OnCreate(HINSTANCE hInst)
{
    m_font = MakeFont(10, false);
    m_titleFont = MakeFont(27, true);
    m_kickerFont = MakeFont(9, false);
    m_dropTitleFont = MakeFont(23, true);
    m_dropSubFont = MakeFont(11, false);
    m_smallFont = MakeFont(9, false);

    m_dropZone = DropZone::Create(m_hwnd, 0, 0, 0, 0);
    m_selectBtn = ::CreateWindowExW(0, L"BUTTON", L"选择 PDF",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP,
        0, 0, 136, 34, m_dropZone,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SELECT_PDF_BTN)),
        hInst, nullptr);

    auto newEdit = [&](const wchar_t* text, DWORD extraStyle, int id) -> HWND
    {
        return ::CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", text,
            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_TABSTOP | extraStyle,
            0, 0, 100, 28, m_hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), hInst, nullptr);
    };
    auto newButton = [&](const wchar_t* text, int id) -> HWND
    {
        return ::CreateWindowExW(0, L"BUTTON", text,
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP,
            0, 0, 80, 30, m_hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), hInst, nullptr);
    };

    m_prefixEdit = newEdit(L"page", 0, IDC_PREFIX_EDIT);
    m_dpiEdit = newEdit(L"300", ES_NUMBER, IDC_DPI_EDIT);
    ::SendMessageW(m_dpiEdit, EM_LIMITTEXT, 4, 0);
    m_formatCombo = ::CreateWindowExW(0, L"COMBOBOX", nullptr,
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | CBS_HASSTRINGS | WS_VSCROLL,
        0, 0, 120, 180, m_hwnd,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_FORMAT_COMBO)), hInst, nullptr);
    for (ImageFormat format : {ImageFormat::Png, ImageFormat::Jpeg, ImageFormat::Bmp,
                               ImageFormat::Tiff, ImageFormat::Gif})
    {
        ::SendMessageW(m_formatCombo, CB_ADDSTRING, 0,
            reinterpret_cast<LPARAM>(FormatName(format)));
    }
    ::SendMessageW(m_formatCombo, CB_SETCURSEL, 0, 0);

    wchar_t currentDir[MAX_PATH]{};
    ::GetCurrentDirectoryW(MAX_PATH, currentDir);
    m_outDirEdit = newEdit(currentDir, ES_READONLY, IDC_OUTDIR_EDIT);
    m_browseBtn = newButton(L"选择目录", IDC_BROWSE_OUT_BTN);

    m_progress = ::CreateWindowExW(0, PROGRESS_CLASS, nullptr,
        WS_CHILD | WS_VISIBLE | PBS_SMOOTH, 0, 0, 200, 14, m_hwnd,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PROGRESS)), hInst, nullptr);
    m_status = ::CreateWindowExW(0, L"STATIC", L"等待拖入 PDF",
        WS_CHILD | WS_VISIBLE | SS_LEFTNOWORDWRAP | SS_ENDELLIPSIS, 0, 0, 200, 24, m_hwnd,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_STATUS_TEXT)), hInst, nullptr);
    m_log = ::CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", nullptr,
        WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL |
        WS_VSCROLL | WS_HSCROLL, 0, 0, 200, 60, m_hwnd,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_LOG_EDIT)), hInst, nullptr);
    m_cancelBtn = newButton(L"取消", IDC_CANCEL_BTN);
    ::EnableWindow(m_cancelBtn, FALSE);

    m_startBtn = ::CreateWindowExW(0, L"BUTTON", L"开始导出",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP,
        0, 0, 140, 40, m_hwnd,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_START_BTN)), hInst, nullptr);

    for (HWND control : {m_prefixEdit, m_dpiEdit, m_formatCombo, m_outDirEdit})
        ::SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(m_font), TRUE);
    ::SendMessageW(m_status, WM_SETFONT, reinterpret_cast<WPARAM>(m_font), TRUE);
    ::SendMessageW(m_log, WM_SETFONT, reinterpret_cast<WPARAM>(m_smallFont), TRUE);

    RECT client{};
    ::GetClientRect(m_hwnd, &client);
    OnSize(client.right, client.bottom);
    OnStatus(L"等待拖入 PDF");
}

void AppWindow::OnSize(int width, int height)
{
    constexpr int margin = 28;
    constexpr int gap = 26;
    constexpr int bottomHeight = 150;

    const int contentTop = m_headerH;
    int contentHeight = height - m_headerH - bottomHeight;
    if (contentHeight < 150) contentHeight = 150;

    const int availableWidth = width - margin * 2 - gap;
    const int dropWidth = static_cast<int>(availableWidth * 0.58);
    m_setX = margin + dropWidth + gap;
    m_setW = width - margin - m_setX;
    if (m_setW < 280) m_setW = 280;

    m_settingsRect = RECT{m_setX, contentTop, m_setX + m_setW, contentTop + contentHeight};
    m_bottomTop = height - bottomHeight;

    Move(m_dropZone, margin, contentTop, dropWidth, contentHeight);
    Move(m_selectBtn, (dropWidth - 136) / 2, contentHeight - 58, 136, 34);

    constexpr int labelWidth = 96;
    m_rowY[0] = contentTop + 66;
    m_rowY[1] = m_rowY[0] + 56;
    m_rowY[2] = m_rowY[1] + 56;
    m_rowY[3] = m_rowY[2] + 56;

    Move(m_prefixEdit, m_setX + labelWidth, m_rowY[0], m_setW - labelWidth - 20, 28);
    Move(m_dpiEdit, m_setX + labelWidth, m_rowY[1], 96, 28);
    Move(m_formatCombo, m_setX + labelWidth, m_rowY[2], m_setW - labelWidth - 20, 28);
    Move(m_outDirEdit, m_setX + labelWidth, m_rowY[3], m_setW - labelWidth - 100, 28);
    Move(m_browseBtn, m_setX + m_setW - 88, m_rowY[3], 88, 28);
    Move(m_startBtn, m_setX, contentTop + contentHeight - 48, m_setW, 38);

    Move(m_progress, margin, m_bottomTop + 14, width - margin * 2 - 112, 14);
    Move(m_cancelBtn, width - margin - 104, m_bottomTop + 8, 104, 30);
    Move(m_status, margin, m_bottomTop + 38, width - margin * 2, 26);
    Move(m_log, margin, m_bottomTop + 76, width - margin * 2, bottomHeight - 88);

    ::InvalidateRect(m_hwnd, nullptr, FALSE);
}

void AppWindow::OnPaint() const
{
    PAINTSTRUCT ps;
    HDC hdc = ::BeginPaint(m_hwnd, &ps);
    RECT client{};
    ::GetClientRect(m_hwnd, &client);

    HBRUSH background = ::CreateSolidBrush(CLR_BG);
    ::FillRect(hdc, &client, background);
    ::DeleteObject(background);

    HBRUSH strip = ::CreateSolidBrush(CLR_WHITE);
    RECT bottom{0, m_bottomTop, client.right, client.bottom};
    ::FillRect(hdc, &bottom, strip);
    ::DeleteObject(strip);

    RECT accent{28, 22, 32, 66};
    HBRUSH accentBrush = ::CreateSolidBrush(CLR_ACCENT);
    ::FillRect(hdc, &accent, accentBrush);
    ::DeleteObject(accentBrush);

    HFONT original = static_cast<HFONT>(::SelectObject(hdc, m_font));
    ::SetBkMode(hdc, TRANSPARENT);

    ::SelectObject(hdc, m_titleFont);
    ::SetTextColor(hdc, CLR_TEXT);
    RECT title{46, 12, client.right - 220, 50};
    ::DrawTextW(hdc, L"PDF 逐页导出", -1, &title,
        DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    ::SelectObject(hdc, m_kickerFont);
    ::SetTextColor(hdc, CLR_MUTED);
    RECT subtitle{48, 55, client.right - 220, 76};
    ::DrawTextW(hdc, L"逐页导出，文件名自动编号", -1, &subtitle,
        DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    RECT hint{client.right - 250, 34, client.right - 28, 58};
    ::DrawTextW(hdc, L"无需额外 PDF 引擎", -1, &hint,
        DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    HPEN line = ::CreatePen(PS_SOLID, 1, CLR_BORDER);
    HPEN oldPen = static_cast<HPEN>(::SelectObject(hdc, line));
    ::MoveToEx(hdc, 0, m_headerH - 1, nullptr);
    ::LineTo(hdc, client.right, m_headerH - 1);
    ::MoveToEx(hdc, 0, m_bottomTop, nullptr);
    ::LineTo(hdc, client.right, m_bottomTop);

    HBRUSH panel = ::CreateSolidBrush(CLR_PANEL_BG);
    ::FillRect(hdc, &m_settingsRect, panel);
    ::DeleteObject(panel);
    DrawOutline(hdc, m_settingsRect, CLR_BORDER);

    ::SelectObject(hdc, m_font);
    ::SetTextColor(hdc, CLR_TEXT);
    RECT panelTitle{m_settingsRect.left + 18, m_settingsRect.top + 16,
        m_settingsRect.right - 18, m_settingsRect.top + 40};
    ::DrawTextW(hdc, L"导出设置", -1, &panelTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    ::MoveToEx(hdc, m_settingsRect.left + 18, m_settingsRect.top + 50, nullptr);
    ::LineTo(hdc, m_settingsRect.right - 18, m_settingsRect.top + 50);
    ::SelectObject(hdc, oldPen);
    ::DeleteObject(line);

    ::SetTextColor(hdc, CLR_MUTED);
    ::SelectObject(hdc, m_smallFont);
    const wchar_t* labels[] = {L"文件名前缀", L"渲染 DPI", L"图片格式", L"输出目录"};
    for (int i = 0; i < 4; ++i)
    {
        RECT label{m_setX + 8, m_rowY[i] - 24, m_setX + 120, m_rowY[i] - 4};
        ::DrawTextW(hdc, labels[i], -1, &label, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    RECT note{m_setX + 8, m_rowY[3] + 36, m_setX + 120, m_rowY[3] + 54};
    ::DrawTextW(hdc, L"同名文件会被覆盖", -1, &note,
        DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    ::SelectObject(hdc, original);
    ::EndPaint(m_hwnd, &ps);
}

void AppWindow::OnDrawItem(const DRAWITEMSTRUCT* item) const
{
    if (!item || item->CtlType != ODT_BUTTON) return;
    HDC hdc = item->hDC;
    RECT rc = item->rcItem;
    const bool disabled = (item->itemState & ODS_DISABLED) != 0;
    const bool primary = item->CtlID == IDC_START_BTN;
    const bool selectButton = item->CtlID == IDC_SELECT_PDF_BTN;

    COLORREF fill = disabled ? CLR_FAINT : primary ? CLR_ACCENT : CLR_WHITE;
    COLORREF border = disabled ? CLR_FAINT : primary ? CLR_ACCENT_DARK : CLR_BORDER;
    COLORREF text = disabled ? CLR_MUTED : primary ? CLR_WHITE : CLR_TEXT;

    LOGBRUSH brush{BS_SOLID, fill, 0};
    HBRUSH oldBrush = static_cast<HBRUSH>(::SelectObject(hdc, ::CreateBrushIndirect(&brush)));
    HPEN pen = ::CreatePen(PS_SOLID, selectButton ? 2 : 1, border);
    HPEN oldPen = static_cast<HPEN>(::SelectObject(hdc, pen));
    ::RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 10, 10);
    ::SelectObject(hdc, oldBrush);
    ::DeleteObject(pen);

    wchar_t label[80]{};
    ::GetWindowTextW(item->hwndItem, label, 80);
    ::SetBkMode(hdc, TRANSPARENT);
    ::SetTextColor(hdc, text);
    HFONT oldFont = static_cast<HFONT>(::SelectObject(hdc, m_font));
    ::DrawTextW(hdc, label, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    ::SelectObject(hdc, oldFont);

    if (item->itemState & ODS_FOCUS)
        ::DrawFocusRect(hdc, &rc);

    ::SelectObject(hdc, oldPen);
}

std::wstring AppWindow::TextOf(HWND control) const
{
    const int length = ::GetWindowTextLengthW(control);
    if (length <= 0) return {};
    std::wstring text(static_cast<size_t>(length) + 1, L'\0');
    ::GetWindowTextW(control, text.data(), length + 1);
    text.resize(static_cast<size_t>(length));
    return text;
}

void AppWindow::OnCommand(WPARAM wParam, LPARAM)
{
    switch (LOWORD(wParam))
    {
    case IDC_SELECT_PDF_BTN: ChoosePdf(); break;
    case IDC_BROWSE_OUT_BTN: ChooseOutputDir(); break;
    case IDC_START_BTN: StartConvert(); break;
    case IDC_CANCEL_BTN: CancelConvert(); break;
    default: break;
    }
}

void AppWindow::OnProgress(int percent) const
{
    ::SendMessageW(m_progress, PBM_SETPOS, static_cast<WPARAM>(
        (std::max)(0, (std::min)(percent, 100))), 0);
}

void AppWindow::OnStatus(const std::wstring& text) const
{
    ::SetWindowTextW(m_status, text.c_str());
}

void AppWindow::OnLog(const std::wstring& text) const
{
    const int length = ::GetWindowTextLengthW(m_log);
    if (length > 8000) ::SetWindowTextW(m_log, L"");
    const int current = ::GetWindowTextLengthW(m_log);
    ::SendMessageW(m_log, EM_SETSEL, static_cast<WPARAM>(current), static_cast<LPARAM>(current));
    std::wstring line = text + L"\r\n";
    ::SendMessageW(m_log, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(line.c_str()));
    ::SendMessageW(m_log, EM_SCROLLCARET, 0, 0);
}

void AppWindow::SetPdf(const std::wstring& path)
{
    m_pdfPath = path;
    DropZone::SetSelectedPath(m_dropZone, path);
    OnLog(L"已选择文件: " + path);
    OnStatus(L"已就绪，点击“开始导出”");
}

void AppWindow::ChoosePdf()
{
    std::wstring path;
    if (PickFile(m_hwnd, false, L"选择 PDF 文件", path)) SetPdf(path);
}

void AppWindow::ChooseOutputDir()
{
    std::wstring path;
    if (PickFile(m_hwnd, true, L"选择输出目录", path))
        ::SetWindowTextW(m_outDirEdit, path.c_str());
}

void AppWindow::OnDroppedFiles(const std::vector<std::wstring>& paths)
{
    for (const auto& path : paths)
    {
        const DWORD attributes = ::GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES) continue;
        if (attributes & FILE_ATTRIBUTE_DIRECTORY)
        {
            std::wstring pattern = path;
            if (!pattern.empty() && pattern.back() != L'\\' && pattern.back() != L'/')
                pattern += L'\\';
            pattern += L"*.pdf";
            WIN32_FIND_DATAW found{};
            HANDLE search = ::FindFirstFileW(pattern.c_str(), &found);
            if (search != INVALID_HANDLE_VALUE)
            {
                std::wstring pdf = pattern.substr(0, pattern.size() - 5) + found.cFileName;
                ::FindClose(search);
                SetPdf(pdf);
                return;
            }
        }
        else if (IsPdfPath(path))
        {
            SetPdf(path);
            return;
        }
    }
    MessageBoxW(m_hwnd, L"未找到 PDF 文件。请拖入 PDF 文件，或拖入包含 PDF 的文件夹。",
        L"PDF 转图片", MB_ICONWARNING | MB_OK);
}

void AppWindow::StartConvert()
{
    if (m_job) return;

    if (m_pdfPath.empty() || !IsPdfPath(m_pdfPath) ||
        ::GetFileAttributesW(m_pdfPath.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        MessageBoxW(m_hwnd, L"请先选择一个有效的 PDF 文件。", L"PDF 转图片",
            MB_ICONWARNING | MB_OK);
        return;
    }

    std::wstring prefix = TextOf(m_prefixEdit);
    if (prefix.empty()) prefix = L"page";

    const int dpi = _wtoi(TextOf(m_dpiEdit).c_str());
    if (dpi < 50 || dpi > 2000)
    {
        MessageBoxW(m_hwnd, L"DPI 需在 50 到 2000 之间。", L"PDF 转图片",
            MB_ICONWARNING | MB_OK);
        return;
    }

    int selection = static_cast<int>(::SendMessageW(m_formatCombo, CB_GETCURSEL, 0, 0));
    if (selection < 0) selection = 0;

    std::wstring outputDir = TextOf(m_outDirEdit);
    if (outputDir.empty())
    {
        wchar_t currentDir[MAX_PATH]{};
        ::GetCurrentDirectoryW(MAX_PATH, currentDir);
        outputDir = currentDir;
        ::SetWindowTextW(m_outDirEdit, outputDir.c_str());
    }
    ::CreateDirectoryW(outputDir.c_str(), nullptr);

    auto job = std::make_unique<ConversionJob>();
    job->options.pdfPath = m_pdfPath;
    job->options.outputDir = outputDir;
    job->options.prefix = prefix;
    job->options.dpi = dpi;
    job->options.format = static_cast<ImageFormat>(selection);
    job->options.notifyHwnd = m_hwnd;

    job->thread = ::CreateThread(nullptr, 0, Converter::ThreadProc, job.get(), 0, nullptr);
    if (!job->thread)
    {
        MessageBoxW(m_hwnd, L"无法启动转换线程。", L"PDF 转图片", MB_ICONERROR | MB_OK);
        return;
    }

    m_job = std::move(job);
    ::SendMessageW(m_progress, PBM_SETPOS, 0, 0);
    ::EnableWindow(m_cancelBtn, TRUE);
    ::EnableWindow(m_startBtn, FALSE);
    ::EnableWindow(m_selectBtn, FALSE);
    ::EnableWindow(m_browseBtn, FALSE);
    OnStatus(L"准备转换...");
    OnLog(L"开始转换: " + m_pdfPath);
}

void AppWindow::CancelConvert()
{
    if (!m_job) return;
    m_job->cancel.store(true);
    ::EnableWindow(m_cancelBtn, FALSE);
    OnStatus(L"正在取消...");
    OnLog(L"已请求取消，将在当前页完成后停止。");
}

void AppWindow::OnDone(int result)
{
    if (m_job)
    {
        if (m_job->thread)
        {
            ::WaitForSingleObject(m_job->thread, 5000);
            ::CloseHandle(m_job->thread);
            m_job->thread = nullptr;
        }
        m_job.reset();
    }
    ::EnableWindow(m_cancelBtn, FALSE);
    ::EnableWindow(m_startBtn, TRUE);
    ::EnableWindow(m_selectBtn, TRUE);
    ::EnableWindow(m_browseBtn, TRUE);

    if (result == 1)
    {
        OnStatus(L"完成");
        OnLog(L"转换完成。");
    }
    else if (result == 0)
    {
        OnStatus(L"已取消");
        ::SendMessageW(m_progress, PBM_SETPOS, 0, 0);
    }
    else
    {
        OnStatus(L"转换失败");
    }
}

void AppWindow::Shutdown()
{
    if (m_job)
    {
        m_job->cancel.store(true);
        if (m_job->thread)
        {
            ::WaitForSingleObject(m_job->thread, 5000);
            ::CloseHandle(m_job->thread);
            m_job->thread = nullptr;
        }
        m_job.reset();
    }
    for (HFONT font : {m_font, m_titleFont, m_kickerFont,
                       m_dropTitleFont, m_dropSubFont, m_smallFont})
    {
        if (font) ::DeleteObject(font);
    }
}
