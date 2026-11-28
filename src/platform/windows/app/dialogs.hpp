#pragma once
#include <windows.h>

#include <string>
#include <vector>

#include "db.hpp"

namespace bgtv::app {
void translate_dialog(HWND d);  // app.rc templates are Vietnamese; switch them to the UI language

// Each returns true when the user saved (and the row was persisted successfully).
bool edit_macro_dialog(HWND parent, MacroRow& row);
bool edit_profile_dialog(HWND parent, ProfileRow& row);
int import_dialog(HWND parent, const ImportPreview& pv);  // 0 cancel, 1 skip duplicates, 2 replace
bool pick_running_app(HWND parent, std::wstring& path);
bool pick_file(HWND parent, bool save, const wchar_t* filter, const wchar_t* def_ext, std::wstring& path);
std::vector<std::wstring> running_app_paths();

}  // namespace bgtv::app
