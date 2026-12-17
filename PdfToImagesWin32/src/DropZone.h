#pragma once

#include "Common.h"

// Custom-drawn drop target: the single visual focus of the workspace.
class DropZone
{
public:
    static bool Register(HINSTANCE hInst);
    static HWND Create(HWND parent, int x, int y, int w, int h);
    static void SetSelectedPath(HWND hwnd, const std::wstring& path);
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
};
