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

void DrawOutline(HDC hdc, const RECT& r, COLORREF color)
{
    HBRUSH previous = static_cast<HBRUSH>(::SelectObject(hdc, ::GetStockObject(NULL_BRUSH)));
    HPEN pen = ::CreatePen(PS_SOLID, 1, color);
    HPEN oldPen = static_cast<HPEN>(::SelectObject(hdc, pen));
    ::Rectangle(hdc, r.left, r.top, r.right, r.bottom);
    ::SelectObject(hdc, oldPen);
    ::SelectObject(hdc, previous);
    ::DeleteObject(pen);
}

void DrawDashedRect(HDC hdc, const RECT& r, COLORREF color, int thickness, int dash, int gap)
{
    HBRUSH brush = ::CreateSolidBrush(color);
    for (int x = r.left; x < r.right; x += dash + gap)
    {
        const long x2 = std::min<long>(x + dash, r.right);
        RECT top{x, r.top, x2, r.top + thickness};
        RECT bottom{x, r.bottom - thickness, x2, r.bottom};
        ::FillRect(hdc, &top, brush);
        ::FillRect(hdc, &bottom, brush);
    }
    for (int y = r.top + thickness; y < r.bottom - thickness; y += dash + gap)
    {
        const long y2 = std::min<long>(y + dash, r.bottom - thickness);
        RECT left{r.left, y, r.left + thickness, y2};
        RECT right{r.right - thickness, y, r.right, y2};
        ::FillRect(hdc, &left, brush);
        ::FillRect(hdc, &right, brush);
    }
    ::DeleteObject(brush);
}

void DrawBlueprint(HDC hdc, const RECT& rc)
{
    HPEN pen = ::CreatePen(PS_SOLID, 1, CLR_FAINT);
    HPEN old = static_cast<HPEN>(::SelectObject(hdc, pen));

    const int step = 56;
    for (int x = rc.left + step; x < rc.right - 20; x += step)
    {
        ::MoveToEx(hdc, x, rc.top + 18, nullptr);
        ::LineTo(hdc, x, rc.bottom - 18);
    }
    for (int y = rc.top + step; y < rc.bottom - 20; y += step)
    {
        ::MoveToEx(hdc, rc.left + 18, y, nullptr);
        ::LineTo(hdc, rc.right - 18, y);
    }

    const RECT room{rc.left + 46, rc.top + 52, rc.right - 46, rc.bottom - 128};
    ::Rectangle(hdc, room.left, room.top, room.right, room.bottom);
    ::MoveToEx(hdc, room.left, room.top + (room.bottom - room.top) * 2 / 5, nullptr);
    ::LineTo(hdc, room.left + (room.right - room.left) * 2 / 5, room.top + (room.bottom - room.top) * 2 / 5);
    ::LineTo(hdc, room.left + (room.right - room.left) * 2 / 5, room.bottom);
    ::MoveToEx(hdc, room.left + (room.right - room.left) * 2 / 5, room.top, nullptr);
    ::LineTo(hdc, room.left + (room.right - room.left) * 2 / 5, room.top + (room.bottom - room.top) * 2 / 5);

    ::SelectObject(hdc, old);
    ::DeleteObject(pen);
}

void DrawFileGlyph(HDC hdc, int cx, int cy, COLORREF color)
{
    HPEN pen = ::CreatePen(PS_SOLID, 2, color);
    HPEN old = static_cast<HPEN>(::SelectObject(hdc, pen));
    HBRUSH oldBrush = static_cast<HBRUSH>(::SelectObject(hdc, ::GetStockObject(NULL_BRUSH)));

    RECT page{cx - 30, cy - 34, cx + 30, cy + 24};
    ::RoundRect(hdc, page.left, page.top, page.right, page.bottom, 6, 6);
    ::MoveToEx(hdc, cx + 14, page.top, nullptr);
    ::LineTo(hdc, cx + 14, page.top + 14);
    ::LineTo(hdc, page.right, page.top + 14);

    ::MoveToEx(hdc, cx, cy + 32, nullptr);
    ::LineTo(hdc, cx, cy + 56);
    ::MoveToEx(hdc, cx - 10, cy + 46, nullptr);
    ::LineTo(hdc, cx, cy + 56);
    ::LineTo(hdc, cx + 10, cy + 46);

    ::SelectObject(hdc, oldBrush);
    ::SelectObject(hdc, old);
    ::DeleteObject(pen);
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
            PostPaths(::GetParent(hwnd_), WM_APP_DROPFILES, std::move(paths));
        return S_OK;
    }
};

void Paint(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC hdc = ::BeginPaint(hwnd, &ps);
    RECT rc{};
    ::GetClientRect(hwnd, &rc);
    const auto* data = GetData(hwnd);
    const bool hover = data && data->dragHover;
    const int height = rc.bottom - rc.top;

    HBRUSH bg = ::CreateSolidBrush(hover ? CLR_DROP_HOVER : CLR_DROP_BG);
    ::FillRect(hdc, &rc, bg);
    ::DeleteObject(bg);

    DrawBlueprint(hdc, rc);

    const RECT box{rc.left + 8, rc.top + 8, rc.right - 8, rc.bottom - 8};
    DrawDashedRect(hdc, box, hover ? CLR_ACCENT : CLR_FAINT, 2, 12, 8);

    RECT textBand{rc.left + 18, rc.top + static_cast<int>(height * 0.38),
        rc.right - 18, rc.top + static_cast<int>(height * 0.63)};
    HBRUSH band = ::CreateSolidBrush(hover ? CLR_DROP_HOVER : CLR_DROP_BG);
    ::FillRect(hdc, &textBand, band);
    ::DeleteObject(band);

    HFONT original = static_cast<HFONT>(::SelectObject(hdc, ::GetStockObject(DEFAULT_GUI_FONT)));
    ::SetBkMode(hdc, TRANSPARENT);

    const int centerX = (rc.left + rc.right) / 2;
    DrawFileGlyph(hdc, centerX, rc.top + static_cast<int>(height * 0.24),
        hover ? CLR_ACCENT_DARK : CLR_ACCENT);

    if (data)
    {
        ::SelectObject(hdc, data->titleFont);
        ::SetTextColor(hdc, hover ? CLR_ACCENT_DARK : CLR_TEXT);
        RECT title{rc.left + 20, rc.top + static_cast<int>(height * 0.40),
            rc.right - 20, rc.top + static_cast<int>(height * 0.53)};
        ::DrawTextW(hdc, L"把 PDF 拖到这里", -1, &title,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        ::SelectObject(hdc, data->subFont);
        ::SetTextColor(hdc, CLR_MUTED);
        RECT sub{rc.left + 20, rc.top + static_cast<int>(height * 0.53),
            rc.right - 20, rc.top + static_cast<int>(height * 0.61)};
        ::DrawTextW(hdc, L"支持 PDF 文件，也支持包含 PDF 的文件夹", -1, &sub,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        RECT pathBox{rc.left + 26, rc.bottom - 104, rc.right - 26, rc.bottom - 70};
        HBRUSH pathBrush = ::CreateSolidBrush(hover ? CLR_WHITE : CLR_DROP_BG);
        ::FillRect(hdc, &pathBox, pathBrush);
        ::DeleteObject(pathBrush);
        DrawOutline(hdc, pathBox, hover ? CLR_ACCENT : CLR_BORDER);

        ::SelectObject(hdc, data->pathFont);
        ::SetTextColor(hdc, data->selectedPath.empty() ? CLR_MUTED : CLR_SUCCESS);
        RECT pathText{pathBox.left + 10, pathBox.top, pathBox.right - 10, pathBox.bottom};
        const wchar_t* pathLabel = data->selectedPath.empty()
            ? L"尚未选择文件" : data->selectedPath.c_str();
        ::DrawTextW(hdc, pathLabel, -1, &pathText,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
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
    data->titleFont = MakeFont(23, true);
    data->subFont = MakeFont(11, false);
    data->pathFont = MakeFont(10, false);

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

    ::DragAcceptFiles(hwnd, TRUE);
    auto* target = new DropTargetImpl(hwnd);
    const HRESULT hr = ::RegisterDragDrop(hwnd, target);
    target->Release();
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
        return TRUE;
    }

    switch (msg)
    {
    case WM_PAINT:
        Paint(hwnd);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_COMMAND:
    case WM_DRAWITEM:
        ::SendMessageW(::GetParent(hwnd), msg, wParam, lParam);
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
            PostPaths(::GetParent(hwnd), WM_APP_DROPFILES, std::move(paths));
        return 0;
    }
    case WM_DESTROY:
    {
        ::RevokeDragDrop(hwnd);
        auto* data = GetData(hwnd);
        if (data)
        {
            if (data->titleFont) ::DeleteObject(data->titleFont);
            if (data->subFont) ::DeleteObject(data->subFont);
            if (data->pathFont) ::DeleteObject(data->pathFont);
            delete data;
        }
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        return 0;
    }
    }
    return ::DefWindowProcW(hwnd, msg, wParam, lParam);
}
