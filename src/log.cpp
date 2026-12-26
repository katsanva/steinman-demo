#define _CRT_SECURE_NO_WARNINGS
#include "log.h"

#include <windows.h>

#include <cstdarg>
#include <cstdio>

namespace {
FILE* g_file = nullptr;
}

void log_open(const std::wstring& path) { g_file = _wfopen(path.c_str(), L"w"); }

void log_line(const char* format, ...) {
    if (!g_file) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    fprintf(g_file, "[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list args;
    va_start(args, format);
    vfprintf(g_file, format, args);
    va_end(args);
    fputc('\n', g_file);
    fflush(g_file);
}
