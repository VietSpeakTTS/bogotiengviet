#pragma once
#include <windows.h>

#include <string>

namespace bgtv::win::reg {

// Exit / result codes shared by bgtv_register.exe and the installer.
enum Code : int {
    kOk = 0,
    kBadArgs = 2,
    kModuleMissing = 10,
    kModuleWrongBitness = 11,
    kModuleNotOwned = 12,
    kComWriteFailed = 20,
    kProfileFailed = 21,
    kCategoryFailed = 22,
    kNotRegistered = 30,
    kPathMismatch = 31,
    kComInitFailed = 40,
};

// Machine scope (HKLM in this process's registry view). Requires elevation.
int register_all(const std::wstring& module_path);
int unregister_all();
// Checks CLSID -> module path, file presence, PE bitness and TSF profile presence.
int verify(std::wstring* registered_path = nullptr);
// IMAGE_FILE_MACHINE_* of a PE file, 0 if unreadable.
WORD pe_machine(const std::wstring& path);
WORD this_process_machine();

}  // namespace bgtv::win::reg
