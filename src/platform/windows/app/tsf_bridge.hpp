#pragma once
#include <windows.h>
#include <msctf.h>

#include <cstdint>
#include <functional>
#include <string>

namespace bgtv::app {

struct TipStatus {
    int x64_code = -1;        // bgtv::win::reg codes from verify(); 0 = OK
    std::wstring x64_path;
    bool x86_registered = false;
    bool enabled_for_user = false;   // profile present & enabled in the user's input list
    bool active_in_this_app = false; // our TIP is the active keyboard TIP on the UI thread
};

// Broker side of the TSF global compartment: publishes (generation << 2) | running << 1 | vn
// and receives toggles made inside apps by the TIP.
class TsfBridge final : public ITfCompartmentEventSink {
public:
    bool init(std::function<void(bool vn)> on_toggle);
    void shutdown();
    void publish(bool vn, bool running, std::uint64_t generation);
    TipStatus status();
    bool add_to_user_keyboards();      // InstallLayoutOrTip (adds to list; never makes it default)
    static void open_language_settings();

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override;
    STDMETHODIMP_(ULONG) AddRef() override { return 2; }
    STDMETHODIMP_(ULONG) Release() override { return 1; }
    STDMETHODIMP OnChange(REFGUID guid) override;

private:
    ITfCompartment* compartment();
    ITfThreadMgr* tm_ = nullptr;
    TfClientId tid_ = TF_CLIENTID_NULL;
    DWORD cookie_ = TF_INVALID_COOKIE;
    std::function<void(bool)> on_toggle_;
    bool last_vn_ = true;
    bool publishing_ = false;
};

}  // namespace bgtv::app
