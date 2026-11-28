#pragma once
#include <windows.h>

namespace bgtv::app {
// The ONLY way the app opens the official website (About link, footer, Cài đặt, tray menu).
// Called only on an explicit user action; opens AppInfo::WebsiteUrl in the default browser via
// ShellExecuteW("open"), no elevation, no embedded browser, nothing sent. Shows an error on failure.
bool OpenOfficialWebsite(HWND owner);
}  // namespace bgtv::app
