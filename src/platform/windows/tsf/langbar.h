#pragma once
#include <windows.h>
#include <msctf.h>

#include <atomic>

namespace bgtv::win {

class TextService;

// GUID_LBI_INPUTMODE button: shows "VI"/"EN" in the taskbar input indicator; click toggles.
class LangBarButton final : public ITfLangBarItemButton, public ITfSource {
public:
    static LangBarButton* create(TextService* ts, ITfThreadMgr* tm);
    void remove(ITfThreadMgr* tm);
    void refresh(bool vietnamese);

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;
    // ITfLangBarItem
    STDMETHODIMP GetInfo(TF_LANGBARITEMINFO* info) override;
    STDMETHODIMP GetStatus(DWORD* status) override;
    STDMETHODIMP Show(BOOL) override { return E_NOTIMPL; }
    STDMETHODIMP GetTooltipString(BSTR* tip) override;
    // ITfLangBarItemButton
    STDMETHODIMP OnClick(TfLBIClick click, POINT pt, const RECT* area) override;
    STDMETHODIMP InitMenu(ITfMenu*) override { return S_OK; }
    STDMETHODIMP OnMenuSelect(UINT) override { return S_OK; }
    STDMETHODIMP GetIcon(HICON* icon) override;
    STDMETHODIMP GetText(BSTR* text) override;
    // ITfSource
    STDMETHODIMP AdviseSink(REFIID riid, IUnknown* punk, DWORD* cookie) override;
    STDMETHODIMP UnadviseSink(DWORD cookie) override;

private:
    explicit LangBarButton(TextService* ts) : ts_(ts) {}
    ~LangBarButton();
    std::atomic<long> ref_{1};
    TextService* ts_;
    ITfLangBarItemSink* sink_ = nullptr;
    bool vn_ = true;
    bool added_ = false;
};

}  // namespace bgtv::win
