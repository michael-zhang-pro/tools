#pragma once

#include "Common.h"

namespace Converter
{
    // Worker entry point; the caller owns the ConversionJob until WM_APP_DONE.
    DWORD WINAPI ThreadProc(LPVOID parameter);
}
