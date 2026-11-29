#pragma once
#include <windows.h>
#include <msctf.h>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "bgtv/input_engine.hpp"
#include "bgtv/snapshot.hpp"

namespace bgtv::win {

extern HINSTANCE g_module;
extern std::atomic<long> g_dll_refs;

class TeacherOverlay;
class LangBarButton;

// Bounded background sender for confirmed speech commits (never blocks the key path).
class IpcClient {
public:
    ~IpcClient();
    void send_speech(std::uint64_t commit_id, const std::u32string& text);
    void stop();

private:
    void run();
    std::mutex m_;
    std::condition_variable cv_;
    std::deque<std::pair<std::uint64_t, std::wstring>> q_;
    std::thread th_;
    bool stop_ = false;
};

class TextService final : public ITfTextInputProcessorEx,
                          public ITfThreadMgrEventSink,
                          public ITfKeyEventSink,
                          public ITfCompositionSink,
                          public ITfTextEditSink,
                          public ITfCompartmentEventSink {
public:
    TextService();
    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;
    // ITfTextInputProcessor(Ex)
    STDMETHODIMP Activate(ITfThreadMgr* ptim, TfClientId tid) override;
    STDMETHODIMP ActivateEx(ITfThreadMgr* ptim, TfClientId tid, DWORD flags) override;
    STDMETHODIMP Deactivate() override;
    // ITfThreadMgrEventSink
    STDMETHODIMP OnInitDocumentMgr(ITfDocumentMgr*) override { return S_OK; }
    STDMETHODIMP OnUninitDocumentMgr(ITfDocumentMgr*) override { return S_OK; }
    STDMETHODIMP OnSetFocus(ITfDocumentMgr* focus, ITfDocumentMgr* prev) override;
    STDMETHODIMP OnPushContext(ITfContext*) override { return S_OK; }
    STDMETHODIMP OnPopContext(ITfContext*) override { return S_OK; }
    // ITfKeyEventSink
    STDMETHODIMP OnSetFocus(BOOL) override { return S_OK; }
    STDMETHODIMP OnTestKeyDown(ITfContext* pic, WPARAM w, LPARAM l, BOOL* eaten) override;
    STDMETHODIMP OnKeyDown(ITfContext* pic, WPARAM w, LPARAM l, BOOL* eaten) override;
    STDMETHODIMP OnTestKeyUp(ITfContext* pic, WPARAM w, LPARAM l, BOOL* eaten) override;
    STDMETHODIMP OnKeyUp(ITfContext* pic, WPARAM w, LPARAM l, BOOL* eaten) override;
    STDMETHODIMP OnPreservedKey(ITfContext*, REFGUID, BOOL* eaten) override {
        *eaten = FALSE;
        return S_OK;
    }
    // ITfCompositionSink
    STDMETHODIMP OnCompositionTerminated(TfEditCookie ec, ITfComposition* comp) override;
    // ITfTextEditSink
    STDMETHODIMP OnEndEdit(ITfContext* pic, TfEditCookie ec, ITfEditRecord* rec) override;
    // ITfCompartmentEventSink
    STDMETHODIMP OnChange(REFGUID guid) override;

    // Used by the language bar button.
    bool vietnamese_on() const { return vn_enabled_; }
    void toggle_vietnamese();
    TfClientId client_id() const { return client_id_; }
    bool commit_before_mouse(HWND hwnd, bool client, UINT msg, POINT pt);  // true: click swallowed and replayed later

private:
    ~TextService();
    enum class KeyClass { Ignore, Text, Backspace, Space, Enter, Tab, Foreign };
    struct KeyInfo {
        KeyClass cls = KeyClass::Ignore;
        char32_t ch = 0;
    };
    KeyInfo classify(WPARAM vk, LPARAM lp) const;
    bool decide(ITfContext* pic, const KeyInfo& k);
    InputEvent make_event(const KeyInfo& k, ITfContext* pic);
    HRESULT run_plan(ITfContext* pic, EditPlan plan, bool strip_boundary);
    HRESULT apply_plan(TfEditCookie ec, ITfContext* pic, const EditPlan& plan, RECT* caret_rect);
    void release_token(ITfContext* pic);
    void insert_char(ITfContext* pic, char32_t ch);
    void install_mouse_hook();
    void remove_mouse_hook();
    void reset_engine();
    void reinject(WPARAM vk, LPARAM lp);
    void set_focus_context(ITfContext* ctx);
    void check_context_sensitivity(ITfContext* ctx);
    void load_snapshot_if_needed(bool force);
    void apply_effective_options();
    void read_global_state();
    void write_global_state(bool vn);
    bool broker_alive() const;
    ContextStamp stamp() const;
    void update_langbar();

    std::atomic<long> ref_{1};
    ITfThreadMgr* thread_mgr_ = nullptr;
    TfClientId client_id_ = TF_CLIENTID_NULL;
    DWORD thread_mgr_cookie_ = TF_INVALID_COOKIE;
    DWORD global_comp_cookie_ = TF_INVALID_COOKIE;
    ITfContext* edit_sink_ctx_ = nullptr;
    DWORD text_edit_cookie_ = TF_INVALID_COOKIE;
    ITfComposition* composition_ = nullptr;
    ITfRange* last_commit_range_ = nullptr;

    InputEngine engine_;
    std::shared_ptr<const MacroTable> macros_;
    std::optional<RuntimeSnapshot> snap_;
    std::uint64_t loaded_generation_ = 0;
    std::uint64_t global_generation_ = 0;
    bool broker_running_bit_ = false;
    bool vn_enabled_ = true;
    bool excluded_ = false;
    bool sensitive_ = false;
    std::string profile_id_;
    AppIdentity app_;
    EngineOptions effective_;
    std::uint64_t focus_epoch_ = 1;
    std::uint64_t doc_revision_ = 1;
    bool in_own_session_ = false;
    bool commit_echo_ = false;  // a word was just committed: the next text change is our own echo
    bool options_dirty_ = false;

    // Modifier-only toggle (Ctrl+Shift): toggles on release if no third key was pressed.
    bool ctrl_down_ = false, shift_down_ = false, chord_armed_ = false, chord_broken_ = false;
    bool alt_down_ = false;

    std::unique_ptr<TeacherOverlay> overlay_;
    LangBarButton* langbar_ = nullptr;
    IpcClient ipc_;
};

}  // namespace bgtv::win
