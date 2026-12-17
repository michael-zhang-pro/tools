#pragma once

#include "Common.h"
#include "DropZone.h"

#include <memory>

// Native Win32 workspace: a large architectural drop zone on the left,
// a quiet settings column on the right, and one status strip at the bottom.
class AppWindow
{
public:
    static bool Register(HINSTANCE hInst);
    static HWND Create(HINSTANCE hInst, int nCmdShow);
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

private:
    explicit AppWindow(HWND hwnd) : m_hwnd(hwnd) {}

    void OnCreate(HINSTANCE hInst);
    void OnSize(int width, int height);
    void OnPaint() const;
    void OnCommand(WPARAM wParam, LPARAM lParam);
    void OnDrawItem(const DRAWITEMSTRUCT* item) const;
    void OnProgress(int percent) const;
    void OnStatus(const std::wstring& text) const;
    void OnLog(const std::wstring& text) const;
    void OnDone(int result);
    void OnDroppedFiles(const std::vector<std::wstring>& paths);

    void SetPdf(const std::wstring& path);
    void ChoosePdf();
    void ChooseOutputDir();
    void StartConvert();
    void CancelConvert();
    void Shutdown();

    std::wstring TextOf(HWND control) const;

    HWND m_hwnd = nullptr;
    HWND m_dropZone = nullptr;
    HWND m_selectBtn = nullptr;
    HWND m_prefixEdit = nullptr;
    HWND m_dpiEdit = nullptr;
    HWND m_formatCombo = nullptr;
    HWND m_outDirEdit = nullptr;
    HWND m_browseBtn = nullptr;
    HWND m_progress = nullptr;
    HWND m_status = nullptr;
    HWND m_log = nullptr;
    HWND m_cancelBtn = nullptr;
    HWND m_startBtn = nullptr;

    HFONT m_font = nullptr;
    HFONT m_titleFont = nullptr;
    HFONT m_kickerFont = nullptr;
    HFONT m_dropTitleFont = nullptr;
    HFONT m_dropSubFont = nullptr;
    HFONT m_smallFont = nullptr;

    std::wstring m_pdfPath;
    std::unique_ptr<ConversionJob> m_job;

    int m_headerH = 104;
    int m_bottomTop = 0;
    int m_setX = 0;
    int m_setW = 0;
    int m_rowY[4]{};
    RECT m_settingsRect{};
};
