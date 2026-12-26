#pragma once
// Commands for the plugin: "spawn", "follow" and "despawn", from the keys F6, F7 and F8 or from a text file.

#include <string>

namespace input {

// The command file: one command per line, read twice a second and deleted, so a script can drive the plugin.
void set_command_file(const std::wstring& path);

// The next command, or an empty string. Call it once a frame. A key wins over a line of the file, which is dropped.
std::string next_command();

} // namespace input
