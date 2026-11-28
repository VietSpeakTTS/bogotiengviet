// COM entry points of bgtv_tsf.dll. Registration never runs from DllMain.
#include <windows.h>
#include <olectl.h>

#include <atomic>
#include <new>

#include "../common/bgtv_win.h"
#include "registration.h"
#include "text_service.h"

namespace bgtv::win {
HINSTANCE g_module = nullptr;
std::atomic<long> g_dll_refs{0};
}  // namespace bgtv::win

using namespace bgtv::win;

namespace {
class ClassFactory final : public IClassFactory {
public:
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_INVALIDARG;
        if (riid == IID_IUnknown || riid == IID_IClassFactory) {
            *ppv = static_cast<IClassFactory*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override {
        ++g_dll_refs;
        return 2;
    }
    STDMETHODIMP_(ULONG) Release() override {
        --g_dll_refs;
        return 1;
    }
    STDMETHODIMP CreateInstance(IUnknown* outer, REFIID riid, void** ppv) override {
        if (!ppv) return E_INVALIDARG;
        *ppv = nullptr;
        if (outer) return CLASS_E_NOAGGREGATION;
        auto* ts = new (std::nothrow) TextService();
        if (!ts) return E_OUTOFMEMORY;
        HRESULT hr = ts->QueryInterface(riid, ppv);
        ts->Release();
        return hr;
    }
    STDMETHODIMP LockServer(BOOL lock) override {
        if (lock) ++g_dll_refs;
        else --g_dll_refs;
        return S_OK;
    }
};
ClassFactory g_factory;

std::wstring module_path() {
    wchar_t p[MAX_PATH * 2] = {};
    GetModuleFileNameW(g_module, p, ARRAYSIZE(p));
    return p;
}
}  // namespace

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = inst;
        DisableThreadLibraryCalls(inst);
    }
    return TRUE;
}

STDAPI DllGetClassObject(REFCLSID clsid, REFIID riid, void** ppv) {
    if (!ppv) return E_INVALIDARG;
    *ppv = nullptr;
    if (clsid != CLSID_TextService) return CLASS_E_CLASSNOTAVAILABLE;
    return g_factory.QueryInterface(riid, ppv);
}

STDAPI DllCanUnloadNow() { return g_dll_refs.load() == 0 ? S_OK : S_FALSE; }

STDAPI DllRegisterServer() { return reg::register_all(module_path()) == reg::kOk ? S_OK : SELFREG_E_CLASS; }
STDAPI DllUnregisterServer() {
    reg::unregister_all();
    return S_OK;
}
