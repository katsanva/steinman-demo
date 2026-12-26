#pragma once
// SteinmanDemo.log: one timestamped line per event, flushed at once so that a crash keeps it.

#include <string>

void log_open(const std::wstring& path);
void log_line(const char* format, ...);
