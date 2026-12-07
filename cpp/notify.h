// Desktop notification for the vault's one-time code. The code is shown ONLY here, never in a page.
// Linux: notify-send.  macOS: osascript.  Windows: a PowerShell toast.  Pure C++ apart from `Show`, so the command lines are unit-tested.
#pragma once
#include <string>
#include <vector>

namespace sps::notify {

// Keeps letters, digits, spaces and . , : ; ! ? - ( ) + newline; everything else (quotes, $, backticks, ...) is removed, so no text can break out
// of the command line or script we build.
std::string Clean(const std::string& s);

// The program and arguments for `os` ("windows" | "linux" | "macos"). Empty for any other value.
std::vector<std::string> Argv(const std::string& os, const std::string& title, const std::string& text);

// Shows a notification on this computer. False when no notifier is installed or it failed (the caller must then void the code).
bool Show(const std::string& title, const std::string& text);

}  // namespace sps::notify
