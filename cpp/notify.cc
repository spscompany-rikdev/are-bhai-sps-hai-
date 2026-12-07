#include "notify.h"

#include "platform.h"
#include "sandbox.h"

namespace sps::notify {

std::string Clean(const std::string& s) {
  std::string o;
  for (unsigned char c : s) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '.' || c == ',' || c == ':' || c == ';' || c == '!' || c == '?' ||
        c == '-' || c == '(' || c == ')' || c == '+' || c == '\n')
      o += static_cast<char>(c);
  }
  return o;
}

std::vector<std::string> Argv(const std::string& os, const std::string& title, const std::string& text) {
  const std::string t = Clean(title), x = Clean(text);
  if (os == "linux") return {"notify-send", "-a", "SPS Browser", "-u", "critical", "-t", "20000", t, x};
  if (os == "macos") {
    std::string flat = x;
    for (char& c : flat) if (c == '\n') c = ' ';
    return {"osascript", "-e", "display notification \"" + flat + "\" with title \"" + t + "\""};
  }
  if (os == "windows") {
    std::string flat = x;
    for (char& c : flat) if (c == '\n') c = ' ';
    const std::string ps =
        "[Windows.UI.Notifications.ToastNotificationManager, Windows.UI.Notifications, ContentType = WindowsRuntime] | Out-Null;"
        "$x=[Windows.UI.Notifications.ToastNotificationManager]::GetTemplateContent('ToastText02');"
        "$t=$x.GetElementsByTagName('text');$t.Item(0).AppendChild($x.CreateTextNode('" + t + "'))|Out-Null;"
        "$t.Item(1).AppendChild($x.CreateTextNode('" + flat + "'))|Out-Null;"
        "[Windows.UI.Notifications.ToastNotificationManager]::CreateToastNotifier('SPS Browser').Show([Windows.UI.Notifications.ToastNotification]::new($x))";
    return {"powershell", "-NoProfile", "-NonInteractive", "-Command", ps};
  }
  return {};
}

bool Show(const std::string& title, const std::string& text) {
  const std::vector<std::string> argv = Argv(sandbox::OsName(), title, text);
  if (argv.empty()) return false;
  std::string out;
  return platform::RunProcess(argv, false, &out, 10000) == 0;
}

}  // namespace sps::notify
