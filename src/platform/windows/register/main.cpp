// bgtv_register.exe — registers/unregisters/verifies the product's own TIP for this bitness.
//   bgtv_register --register   --scope machine --module <absolute path to bgtv_tsf.dll>
//   bgtv_register --unregister --scope machine
//   bgtv_register --verify     --scope machine
// Output: step names and numeric codes only. Only accepts a module that lives in the helper's
// own directory (the install directory), so it cannot be used as a generic elevated DLL loader.
#include <windows.h>

#include <cstdio>
#include <string>

#include "../tsf/registration.h"

using namespace bgtv::win;

namespace {
std::wstring dir_of(const std::wstring& p) {
    auto pos = p.find_last_of(L"\\/");
    return pos == std::wstring::npos ? L"" : p.substr(0, pos);
}
std::wstring full(const std::wstring& p) {
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD n = GetFullPathNameW(p.c_str(), ARRAYSIZE(buf), buf, nullptr);
    return n ? std::wstring(buf) : p;
}
bool ieq(const std::wstring& a, const std::wstring& b) { return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL; }
}  // namespace

int wmain(int argc, wchar_t** argv) {
    std::wstring action, scope = L"machine", module;
    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if (a == L"--register" || a == L"--unregister" || a == L"--verify") action = a;
        else if (a == L"--scope" && i + 1 < argc) scope = argv[++i];
        else if (a == L"--module" && i + 1 < argc) module = argv[++i];
        else {
            std::printf("bad argument\n");
            return reg::kBadArgs;
        }
    }
    if (action.empty() || scope != L"machine") {
        std::printf("usage: bgtv_register --register|--unregister|--verify --scope machine [--module path]\n");
        return reg::kBadArgs;
    }
    int code = reg::kOk;
    if (action == L"--register") {
        if (module.empty()) return reg::kBadArgs;
        wchar_t self[MAX_PATH * 2] = {};
        GetModuleFileNameW(nullptr, self, ARRAYSIZE(self));
        std::wstring m = full(module);
        const std::wstring name = m.substr(m.find_last_of(L"\\/") + 1);
        if (!ieq(dir_of(m), dir_of(self)) || !ieq(name, L"bgtv_tsf.dll")) {
            std::printf("step=validate code=%d\n", reg::kModuleNotOwned);
            return reg::kModuleNotOwned;
        }
        code = reg::register_all(m);
        std::printf("step=register code=%d\n", code);
    } else if (action == L"--unregister") {
        code = reg::unregister_all();
        std::printf("step=unregister code=%d\n", code);
    } else {
        code = reg::verify();
        std::printf("step=verify code=%d\n", code);
    }
    return code;
}
