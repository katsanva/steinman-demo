#define _CRT_SECURE_NO_WARNINGS
#include "input.h"

#include <windows.h>

#include <cstdio>

namespace input {
namespace {

constexpr ULONGLONG kFilePollMs = 500;
constexpr const char* kWhitespace = " \t\r\n";

std::wstring g_commandFile;

// True on the frame the key goes down.
bool pressed(int key) {
    static bool s_down[256] = {};
    const bool down = (GetAsyncKeyState(key) & 0x8000) != 0;
    const bool justPressed = down && !s_down[key];
    s_down[key] = down;
    return justPressed;
}

bool game_in_front() {
    DWORD process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    return process == GetCurrentProcessId();
}

std::string take_command_file() {
    FILE* file = _wfopen(g_commandFile.c_str(), L"rb");
    if (!file) return {};
    char text[256] = {};
    fread(text, 1, sizeof text - 1, file);
    fclose(file);
    DeleteFileW(g_commandFile.c_str());
    return text;
}

std::string next_file_command() {
    static ULONGLONG s_readAt = 0;
    static std::string s_queued;
    if (s_queued.empty() && GetTickCount64() - s_readAt > kFilePollMs) {
        s_readAt = GetTickCount64();
        s_queued = take_command_file();
    }
    const size_t start = s_queued.find_first_not_of(kWhitespace);
    if (start == std::string::npos) {
        s_queued.clear();
        return {};
    }
    const size_t end = s_queued.find_first_of(kWhitespace, start);
    const std::string command = s_queued.substr(start, end - start);
    s_queued.erase(0, end);
    return command;
}

} // namespace

void set_command_file(const std::wstring& path) { g_commandFile = path; }

std::string next_command() {
    std::string command = next_file_command();
    if (game_in_front()) {
        if (pressed(VK_F6)) command = "spawn";
        if (pressed(VK_F7)) command = "follow";
        if (pressed(VK_F8)) command = "despawn";
    }
    return command;
}

} // namespace input
