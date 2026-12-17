cmake_minimum_required(VERSION 3.20)

project(PdfToImagesWin32 LANGUAGES CXX)

if(NOT MSVC)
    message(FATAL_ERROR "This project requires MSVC and the Windows SDK (C++/WinRT).")
endif()

if(CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "Configure as x64, e.g.: cmake -S . -B build -A x64")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Generate the resource script so the manifest path is absolute.
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/resources.rc.in"
    "${CMAKE_CURRENT_BINARY_DIR}/resources.rc"
    @ONLY
)

add_executable(PdfToImagesWin32 WIN32
    src/main.cpp
    src/AppWindow.cpp
    src/DropZone.cpp
    src/Converter.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/resources.rc"
)

target_include_directories(PdfToImagesWin32 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")

target_compile_definitions(PdfToImagesWin32 PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _WIN32_WINNT=0x0A00
    NTDDI_VERSION=0x0A000000
)

target_compile_options(PdfToImagesWin32 PRIVATE /utf-8 /W4 /permissive-)

# The manifest is embedded through the .rc file; suppress the linker-generated one.
target_link_options(PdfToImagesWin32 PRIVATE /MANIFEST:NO)

# C++/WinRT activation functions live in one of these SDK import libraries.
find_library(WINRT_IMPORT_LIB NAMES windowsapp runtimeobject)
if(WINRT_IMPORT_LIB)
    target_link_libraries(PdfToImagesWin32 PRIVATE "${WINRT_IMPORT_LIB}")
endif()

# comctl32 v6 progress bar; ole32/shell32/uuid are in CMake's default MSVC libs.
target_link_libraries(PdfToImagesWin32 PRIVATE comctl32)
