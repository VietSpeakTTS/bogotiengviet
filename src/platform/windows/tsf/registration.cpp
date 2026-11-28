#include "registration.h"

#include <msctf.h>

#include "../common/bgtv_win.h"

namespace bgtv::win::reg {
namespace {

std::wstring clsid_key() { return L"Software\\Classes\\CLSID\\" + guid_string(CLSID_TextService); }

struct ComInit {
    HRESULT hr;
    ComInit() : hr(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)) {}
    ~ComInit() {
        if (SUCCEEDED(hr)) CoUninitialize();
    }
};

const GUID kCategories[] = {GUID_TFCAT_TIP_KEYBOARD, GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT};

}  // namespace

WORD pe_machine(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return 0;
    WORD machine = 0;
    IMAGE_DOS_HEADER dos{};
    DWORD got = 0;
    if (ReadFile(h, &dos, sizeof dos, &got, nullptr) && got == sizeof dos && dos.e_magic == IMAGE_DOS_SIGNATURE) {
        SetFilePointer(h, dos.e_lfanew, nullptr, FILE_BEGIN);
        DWORD sig = 0;
        IMAGE_FILE_HEADER fh{};
        if (ReadFile(h, &sig, 4, &got, nullptr) && sig == IMAGE_NT_SIGNATURE && ReadFile(h, &fh, sizeof fh, &got, nullptr))
            machine = fh.Machine;
    }
    CloseHandle(h);
    return machine;
}

WORD this_process_machine() {
#if defined(_M_X64)
    return IMAGE_FILE_MACHINE_AMD64;
#elif defined(_M_IX86)
    return IMAGE_FILE_MACHINE_I386;
#elif defined(_M_ARM64)
    return IMAGE_FILE_MACHINE_ARM64;
#else
    return 0;
#endif
}

int register_all(const std::wstring& module) {
    if (GetFileAttributesW(module.c_str()) == INVALID_FILE_ATTRIBUTES) return kModuleMissing;
    if (pe_machine(module) != this_process_machine()) return kModuleWrongBitness;
    ComInit com;
    if (FAILED(com.hr)) return kComInitFailed;

    // 1. COM class (this process's registry view: 64-bit or WOW6432Node).
    HKEY key = nullptr;
    std::wstring inproc = clsid_key() + L"\\InprocServer32";
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, clsid_key().c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return kComWriteFailed;
    RegSetValueExW(key, nullptr, 0, REG_SZ, reinterpret_cast<const BYTE*>(kProductName), sizeof(kProductName));
    RegCloseKey(key);
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, inproc.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return kComWriteFailed;
    LONG r1 = RegSetValueExW(key, nullptr, 0, REG_SZ, reinterpret_cast<const BYTE*>(module.c_str()),
                             static_cast<DWORD>((module.size() + 1) * sizeof(wchar_t)));
    const wchar_t tm[] = L"Apartment";
    LONG r2 = RegSetValueExW(key, L"ThreadingModel", 0, REG_SZ, reinterpret_cast<const BYTE*>(tm), sizeof tm);
    RegCloseKey(key);
    if (r1 != ERROR_SUCCESS || r2 != ERROR_SUCCESS) {
        unregister_all();
        return kComWriteFailed;
    }

    // 2. TSF language profile.
    ITfInputProcessorProfileMgr* mgr = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&mgr));
    if (FAILED(hr)) {
        unregister_all();
        return kProfileFailed;
    }
    std::wstring desc = kProductName;
    hr = mgr->RegisterProfile(CLSID_TextService, kLangId, GUID_Profile, desc.c_str(), static_cast<ULONG>(desc.size()),
                              module.c_str(), static_cast<ULONG>(module.size()), 0,
                              LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL) /* US layout under the TIP */, 0, TRUE, 0);
    mgr->Release();
    if (FAILED(hr)) {
        unregister_all();
        return kProfileFailed;
    }

    // 3. Categories: keyboard TIP + system tray input-mode support (GUID_LBI_INPUTMODE item).
    ITfCategoryMgr* cat = nullptr;
    hr = CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER, IID_ITfCategoryMgr, reinterpret_cast<void**>(&cat));
    if (FAILED(hr)) {
        unregister_all();
        return kCategoryFailed;
    }
    for (const GUID& g : kCategories) {
        if (FAILED(cat->RegisterCategory(CLSID_TextService, g, CLSID_TextService))) {
            cat->Release();
            unregister_all();
            return kCategoryFailed;
        }
    }
    cat->Release();
    return verify();
}

int unregister_all() {
    ComInit com;
    ITfCategoryMgr* cat = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER, IID_ITfCategoryMgr,
                                   reinterpret_cast<void**>(&cat)))) {
        for (const GUID& g : kCategories) cat->UnregisterCategory(CLSID_TextService, g, CLSID_TextService);
        cat->Release();
    }
    ITfInputProcessorProfileMgr* mgr = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&mgr)))) {
        mgr->UnregisterProfile(CLSID_TextService, kLangId, GUID_Profile, 0);
        mgr->Release();
    }
    ITfInputProcessorProfiles* pp = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER, IID_ITfInputProcessorProfiles,
                                   reinterpret_cast<void**>(&pp)))) {
        pp->Unregister(CLSID_TextService);  // removes the TIP's whole CTF entry (profiles + categories)
        pp->Release();
    }
    // Only our own CLSID keys are removed; other IMEs' registrations are never touched.
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, (L"Software\\Microsoft\\CTF\\TIP\\" + guid_string(CLSID_TextService)).c_str());
    RegDeleteKeyW(HKEY_LOCAL_MACHINE, (L"Software\\Microsoft\\CTF\\TIP\\" + guid_string(CLSID_TextService)).c_str());
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, clsid_key().c_str());
    RegDeleteKeyW(HKEY_LOCAL_MACHINE, clsid_key().c_str());
    return kOk;
}

int verify(std::wstring* registered_path) {
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD cb = sizeof buf;
    std::wstring inproc = clsid_key() + L"\\InprocServer32";
    if (RegGetValueW(HKEY_LOCAL_MACHINE, inproc.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, buf, &cb) != ERROR_SUCCESS)
        return kNotRegistered;
    std::wstring path = buf;
    if (registered_path) *registered_path = path;
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return kModuleMissing;
    if (pe_machine(path) != this_process_machine()) return kModuleWrongBitness;
    std::wstring tip = L"Software\\Microsoft\\CTF\\TIP\\" + guid_string(CLSID_TextService);
    HKEY k = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, tip.c_str(), 0, KEY_READ, &k) != ERROR_SUCCESS) return kNotRegistered;
    RegCloseKey(k);
    return kOk;
}

}  // namespace bgtv::win::reg
