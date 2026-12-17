#include "DropZone.h"

#include <objbase.h>
#include <ole2.h>
#include <oleidl.h>
#include <shellapi.h>
#include <shobjidl_core.h>

#include <algorithm>

namespace
{

struct DropZoneData
{
    HWND parent = nullptr;
    std::wstring selectedPath;
    bool dragHover = false;
    HFONT titleFont = nullptr;
    HFONT subFont = nullptr;
    HFONT pathFont = nullptr;
};

DropZoneData* GetData(HWND hwnd)
{
    return reinterpret_cast<DropZoneData*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
}

void SetHover(HWND hwnd, bool hover)
{
    auto* data = GetData(hwnd);
    if (data && data->dragHover != hover)
    {
        data->dragHover = hover;
        ::InvalidateRect(hwnd, nullptr, FALSE);
    }
}

void DrawDashedRect(HDC hdc, const RECT& r, COLORREF color, int thickness, int dash, int gap)
{
    HBRUSH brush = ::CreateSolidBrush(color);
    for (int x = r.left; x < r.right; x += dash + gap)
    {
        const long x2 = (std::min)<long>(x + dash, r.right);
        RECT top{x, r.top, x2, r.top + thickness};
        RECT bottom{x, r.bottom - thickness, x2, r.bottom};
        ::FillRect(hdc, &top, brush);
        ::FillRect(hdc, &bottom, brush);
    }
    for (int y = r.top + thickness; y < r.bottom - thickness; y += dash + gap)
    {
        const long y2 = (std::min)<long>(y + dash, r.bottom - thickness);
        RECT left{r.left, y, r.left + thickness, y2};
        RECT right{r.right - thickness, y, r.right, y2};
        ::FillRect(hdc, &left, brush);
        ::FillRect(hdc, &right, brush);
    }
    ::DeleteObject(brush);
}

void CollectPaths(IDataObject* object, std::vector<std::wstring>& out)
{
    FORMATETC format{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    STGMEDIUM medium{};
    if (FAILED(object->GetData(&format, &medium))) return;

    auto* drop = static_cast<HDROP>(::GlobalLock(medium.hGlobal));
    if (drop)
    {
        const UINT count = ::DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
        for (UINT i = 0; i < count; ++i)
        {
            const UINT len = ::DragQueryFileW(drop, i, nullptr, 0);
            std::wstring path(len + 1, L'\0');
            ::DragQueryFileW(drop, i, path.data(), len + 1);
            path.resize(len);
            out.push_back(std::move(path));
        }
        ::GlobalUnlock(medium.hGlobal);
    }
    ::ReleaseStgMedium(&medium);
}

// IDropTarget gives us proper drag-over hover feedback in addition to WM_DROPFILES.
class DropTargetImpl final : public IDropTarget
{
    LONG refs_ = 1;
    HWND hwnd_ = nullptr;

public:
    explicit DropTargetImpl(HWND hwnd) : hwnd_(hwnd) {}

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override
    {
        if (riid == IID_IUnknown || riid == IID_IDropTarget)
        {
            *ppv = static_cast<IDropTarget*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }

    STDMETHODIMP_(ULONG) AddRef() override { return ::InterlockedIncrement(&refs_); }

    STDMETHODIMP_(ULONG) Release() override
    {
        const ULONG remaining = ::InterlockedDecrement(&refs_);
        if (remaining == 0) delete this;
        return remaining;
    }

    STDMETHODIMP DragEnter(IDataObject* object, DWORD, POINTL, DWORD* effect) override
    {
        *effect = DROPEFFECT_NONE;
        FORMATETC format{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        if (SUCCEEDED(object->QueryGetData(&format)))
        {
            *effect = DROPEFFECT_COPY;
            SetHover(hwnd_, true);
        }
        return S_OK;
    }

    STDMETHODIMP DragOver(DWORD, POINTL, DWORD* effect) override
    {
        *effect = DROPEFFECT_COPY;
        SetHover(hwnd_, true);
        return S_OK;
    }

    STDMETHODIMP DragLeave() override
    {
        SetHover(hwnd_, false);
        return S_OK;
    }

    STDMETHODIMP Drop(IDataObject* object, DWORD, POINTL, DWORD* effect) override
    {
        SetHover(hwnd_, false);
        *effect = DROPEFFECT_COPY;
        std::vector<std::wstring> paths;
        CollectPaths(object, paths);
        if (!paths.empty())
        {
            PostPaths(::GetParent(hwnd_), WM_APP_DROPFILES, std::move(paths));
        }
        return S_OK;
    }
};

void Paint(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC hdc = ::BeginPaint(hwnd, &ps);
    RECT rc;
    ::GetClientRect(hwnd, &rc);
    const auto* data = GetData(hwnd);
    const bool hover = data && data->dragHover;

    HBRUSH bg = ::CreateSolidBrush(hover ? CLR_DROP_HOVER : CLR_DROP_BG);
    ::FillRect(hdc, &rc, bg);
    ::DeleteObject(bg);

    const RECT box{rc.left + 6, rc.top + 6, rc.right - 6, rc.bottom - 6};
    DrawDashedRect(hdc, box, hover ? CLR_ACCENT : CLR_BORDER, 2, 10, 7);

    const int midY = (rc.top + rc.bottom) / 2;
    HFONT original = static_cast<HFONT>(::SelectObject(hdc, ::GetStockObject(DEFAULT_GUI_FONT)));
    ::SetBkMode(hdc, TRANSPARENT);

    if (data)
    {
        ::SelectObject(hdc, data->titleFont);
        ::SetTextColor(hdc, hover ? CLR_ACCENT : CLR_TEXT);
        RECT title{rc.left, midY - 82, rc.right, midY - 34};
        ::DrawTextW(hdc, L"把 PDF 拖到这里", -1, &title,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        ::SelectObject(hdc, data->subFont);
        ::SetTextColor(hdc, CLR_MUTED);
        RECT sub{rc.left, midY - 32, rc.right, midY - 6};
        ::DrawTextW(hdc, L"也可拖入文件夹", -1, &sub,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        if (!data->selectedPath.empty())
        {
            ::SelectObject(hdc, data->pathFont);
            ::SetTextColor(hdc, CLR_SUCCESS);
            RECT path{rc.left + 20, midY + 50, rc.right - 20, midY + 84};
            ::DrawTextW(hdc, data->selectedPath.c_str(), -1, &path,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
    }

    ::SelectObject(hdc, original);
    ::EndPaint(hwnd, &ps);
}

} // namespace

bool DropZone::Register(HINSTANCE hInst)
{
    WNDCLASSW wc{};
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = L"PdfDropZone";
    return ::RegisterClassW(&wc) != 0;
}

HWND DropZone::Create(HWND parent, int x, int y, int w, int h)
{
    auto* data = new DropZoneData();
    data->parent = parent;
    data->titleFont = MakeFont(20, true);
    data->subFont = MakeFont(10, false);
    data->pathFont = MakeFont(9, false);

    auto instance = reinterpret_cast<HINSTANCE>(::GetWindowLongPtrW(parent, GWLP_HINSTANCE));
    HWND hwnd = ::CreateWindowExW(WS_EX_ACCEPTFILES, L"PdfDropZone", nullptr,
        WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
        x, y, w, h, parent, nullptr, instance, data);
    if (!hwnd)
    {
        ::DeleteObject(data->titleFont);
        ::DeleteObject(data->subFont);
        ::DeleteObject(data->pathFont);
        delete data;
        return nullptr;
    }

    // WM_DROPFILES fallback in addition to the IDropTarget registered below.
    ::DragAcceptFiles(hwnd, TRUE);

    auto* target = new DropTargetImpl(hwnd);
    const HRESULT hr = ::RegisterDragDrop(hwnd, target);
    target->Release();
    // A failed registration is non-fatal: WM_DROPFILES still works.
    (void)hr;
    return hwnd;
}

void DropZone::SetSelectedPath(HWND hwnd, const std::wstring& path)
{
    if (auto* data = GetData(hwnd))
    {
        data->selectedPath = path;
        ::InvalidateRect(hwnd, nullptr, FALSE);
    }
}

LRESULT CALLBACK DropZone::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_NCCREATE)
    {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA,
            reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        return ::DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    switch (msg)
    {
    case WM_PAINT:
        Paint(hwnd);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_COMMAND:
        // The "选择 PDF" button lives inside this custom window.
        ::SendMessageW(::GetParent(hwnd), WM_COMMAND, wParam, lParam);
        return 0;

    case WM_DROPFILES:
    {
        SetHover(hwnd, false);
        auto drop = reinterpret_cast<HDROP>(wParam);
        const UINT count = ::DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
        std::vector<std::wstring> paths;
        for (UINT i = 0; i < count; ++i)
        {
            const UINT len = ::DragQueryFileW(drop, i, nullptr, 0);
            std::wstring path(len + 1, L'\0');
            ::DragQueryFileW(drop, i, path.data(), len + 1);
            path.resize(len);
            paths.push_back(std::move(path));
        }
        ::DragFinish(drop);
        if (!paths.empty())
        {
            PostPaths(::GetParent(hwnd), WM_APP_DROPFILES, std::move(paths));
        }
        return 0;
    }

    case WM_DESTROY:
    {
        ::RevokeDragDrop(hwnd);
        if (auto* data = GetData(hwnd))
        {
            ::DeleteObject(data->titleFont);
            ::DeleteObject(data->subFont);
            ::DeleteObject(data->pathFont);
            delete data;
        }
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        return 0;
    }
    }

    return ::DefWindowProcW(hwnd, msg, wParam, lParam);
}
