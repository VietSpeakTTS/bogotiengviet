#pragma once
#include <windows.h>

namespace bgtv::app {
// Opens "Giới thiệu Én Key" (or brings the existing one to the front). Never exits the app.
void show_about_window(HINSTANCE inst, HWND owner);
HWND about_window_handle();
}  // namespace bgtv::app
