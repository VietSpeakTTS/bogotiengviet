#include "tsf_bridge.hpp"

#include <shellapi.h>

#include "../common/bgtv_win.h"
#include "../tsf/registration.h"

namespace bgtv::app {
using namespace bgtv::win;

STDMETHODIMP TsfBridge::QueryInterface(REFIID riid, void** ppv) {
    if (!ppv) return E_INVALIDARG;
    if (riid == IID_IUnknown || riid == IID_ITfCompartmentEventSink) {
        *ppv = static_cast<ITfCompartmentEventSink*>(this);
        return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
}

ITfCompartment* TsfBridge::compartment() {
    if (!tm_) return nullptr;
    ITfCompartmentMgr* gm = nullptr;
    if (FAILED(tm_->GetGlobalCompartment(&gm))) return nullptr;
    ITfCompartment* c = nullptr;
    gm->GetCompartment(GUID_Compartment_State, &c);
    gm->Release();
    return c;
}

bool TsfBridge::init(std::function<void(bool)> on_toggle) {
    on_toggle_ = std::move(on_toggle);
    if (FAILED(CoCreateInstance(CLSID_TF_ThreadMgr, nullptr, CLSCTX_INPROC_SERVER, IID_ITfThreadMgr, reinterpret_cast<void**>(&tm_))))
        return false;
    if (FAILED(tm_->Activate(&tid_))) {
        tm_->Release();
        tm_ = nullptr;
        return false;
    }
    if (ITfCompartment* c = compartment()) {
        ITfSource* s = nullptr;
        if (SUCCEEDED(c->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&s)))) {
            s->AdviseSink(IID_ITfCompartmentEventSink, static_cast<ITfCompartmentEventSink*>(this), &cookie_);
            s->Release();
        }
        c->Release();
    }
    return true;
}

void TsfBridge::shutdown() {
    if (!tm_) return;
    if (ITfCompartment* c = compartment()) {
        ITfSource* s = nullptr;
        if (cookie_ != TF_INVALID_COOKIE && SUCCEEDED(c->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&s)))) {
            s->UnadviseSink(cookie_);
            s->Release();
        }
        c->Release();
    }
    cookie_ = TF_INVALID_COOKIE;
    tm_->Deactivate();
    tm_->Release();
    tm_ = nullptr;
}

void TsfBridge::publish(bool vn, bool running, std::uint64_t gen) {
    last_vn_ = vn;
    ITfCompartment* c = compartment();
    if (!c) return;
    VARIANT v;
    VariantInit(&v);
    v.vt = VT_I4;
    v.lVal = static_cast<LONG>((static_cast<std::uint32_t>(gen & 0x3FFFFFFF) << 2) | (running ? 2u : 0u) | (vn ? 1u : 0u));
    publishing_ = true;
    c->SetValue(tid_, &v);
    publishing_ = false;
    c->Release();
}

STDMETHODIMP TsfBridge::OnChange(REFGUID guid) {
    if (guid != GUID_Compartment_State || publishing_) return S_OK;
    ITfCompartment* c = compartment();
    if (!c) return S_OK;
    VARIANT v;
    VariantInit(&v);
    if (SUCCEEDED(c->GetValue(&v)) && v.vt == VT_I4) {
        const bool vn = (v.lVal & 1) != 0;
        if (vn != last_vn_) {
            last_vn_ = vn;
            if (on_toggle_) on_toggle_(vn);  // toggled inside an app (Ctrl+Shift / language bar)
        }
    }
    VariantClear(&v);
    c->Release();
    return S_OK;
}

TipStatus TsfBridge::status() {
    TipStatus s;
    s.x64_code = reg::verify(&s.x64_path);
    HKEY k = nullptr;
    std::wstring key = L"Software\\Classes\\CLSID\\" + guid_string(CLSID_TextService) + L"\\InprocServer32";
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, key.c_str(), 0, KEY_READ | KEY_WOW64_32KEY, &k) == ERROR_SUCCESS) {
        s.x86_registered = true;
        RegCloseKey(k);
    }
    ITfInputProcessorProfiles* pp = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER, IID_ITfInputProcessorProfiles,
                                   reinterpret_cast<void**>(&pp)))) {
        BOOL en = FALSE;
        if (SUCCEEDED(pp->IsEnabledLanguageProfile(CLSID_TextService, kLangId, GUID_Profile, &en))) s.enabled_for_user = en != FALSE;
        pp->Release();
    }
    ITfInputProcessorProfileMgr* mgr = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER, IID_ITfInputProcessorProfileMgr,
                                   reinterpret_cast<void**>(&mgr)))) {
        TF_INPUTPROCESSORPROFILE p{};
        if (SUCCEEDED(mgr->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &p))) s.active_in_this_app = p.clsid == CLSID_TextService;
        mgr->Release();
    }
    return s;
}

bool TsfBridge::add_to_user_keyboards() {
    using Fn = BOOL(WINAPI*)(LPCWSTR, DWORD);
    HMODULE m = LoadLibraryExW(L"input.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!m) return false;
    auto fn = reinterpret_cast<Fn>(GetProcAddress(m, "InstallLayoutOrTip"));
    bool ok = false;
    if (fn) {
        std::wstring spec = L"042A:" + guid_string(CLSID_TextService) + guid_string(GUID_Profile);
        ok = fn(spec.c_str(), 0) != FALSE;
    }
    FreeLibrary(m);
    return ok;
}

void TsfBridge::open_language_settings() { ShellExecuteW(nullptr, L"open", L"ms-settings:regionlanguage", nullptr, nullptr, SW_SHOWNORMAL); }

}  // namespace bgtv::app
