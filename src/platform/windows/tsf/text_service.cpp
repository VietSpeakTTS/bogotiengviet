#include "text_service.h"

#include <imm.h>
#include <inputscope.h>

#include <functional>

#include "../common/bgtv_win.h"
#include "langbar.h"
#include "overlay.h"

namespace bgtv::win {
namespace {

// GUID_PROP_INPUTSCOPE (msctf.h declares it but uuid.lib does not define it).
constexpr GUID kPropInputScope = {0x1713dd5a, 0x68e7, 0x4a5b, {0x9a, 0xf6, 0x59, 0x2a, 0x59, 0x5c, 0x77, 0x8d}};

class FnEditSession final : public ITfEditSession {
public:
    explicit FnEditSession(std::function<HRESULT(TfEditCookie)> fn) : fn_(std::move(fn)) {}
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_INVALIDARG;
        if (riid == IID_IUnknown || riid == IID_ITfEditSession) {
            *ppv = static_cast<ITfEditSession*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return ++ref_; }
    STDMETHODIMP_(ULONG) Release() override {
        ULONG r = --ref_;
        if (!r) delete this;
        return r;
    }
    STDMETHODIMP DoEditSession(TfEditCookie ec) override { return fn_(ec); }

private:
    std::atomic<ULONG> ref_{1};
    std::function<HRESULT(TfEditCookie)> fn_;
};

template <class T>
void safe_release(T*& p) {
    if (p) {
        p->Release();
        p = nullptr;
    }
}

std::wstring to_w(const std::u32string& s) {
    auto u16 = text::u32_to_u16(s);
    return std::wstring(u16.begin(), u16.end());
}
std::u32string to_u32(const std::wstring& w) { return text::u16_to_u32(std::u16string(w.begin(), w.end())); }

std::wstring range_text(TfEditCookie ec, ITfRange* r) {
    std::wstring out;
    ITfRange* c = nullptr;
    if (FAILED(r->Clone(&c))) return out;
    WCHAR buf[128];
    for (int guard = 0; guard < 256; ++guard) {
        ULONG got = 0;
        if (FAILED(c->GetText(ec, TF_TF_MOVESTART, buf, ARRAYSIZE(buf), &got)) || got == 0) break;
        out.append(buf, got);
    }
    c->Release();
    return out;
}

bool same_nfc(const std::wstring& a, const std::wstring& b) {
    return text::to_nfc_vietnamese(to_u32(a)) == text::to_nfc_vietnamese(to_u32(b));
}

bool selection_at_end(TfEditCookie ec, ITfContext* pic, ITfRange* range) {
    TF_SELECTION sel{};
    ULONG n = 0;
    if (FAILED(pic->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel, &n)) || n != 1) return false;
    BOOL empty = FALSE;
    LONG cmp = 1;
    sel.range->IsEmpty(ec, &empty);
    sel.range->CompareEnd(ec, range, TF_ANCHOR_END, &cmp);
    sel.range->Release();
    return empty && cmp == 0;
}

void set_selection_end(TfEditCookie ec, ITfContext* pic, ITfRange* range) {
    ITfRange* c = nullptr;
    if (FAILED(range->Clone(&c))) return;
    c->Collapse(ec, TF_ANCHOR_END);
    TF_SELECTION s{};
    s.range = c;
    s.style.ase = TF_AE_NONE;
    s.style.fInterimChar = FALSE;
    pic->SetSelection(ec, 1, &s);
    c->Release();
}

bool is_modifier(WPARAM vk) {
    switch (vk) {
        case VK_SHIFT: case VK_CONTROL: case VK_MENU: case VK_LSHIFT: case VK_RSHIFT: case VK_LCONTROL:
        case VK_RCONTROL: case VK_LMENU: case VK_RMENU: case VK_LWIN: case VK_RWIN: case VK_CAPITAL:
        case VK_NUMLOCK: case VK_SCROLL: case VK_APPS:
            return true;
        default:
            return false;
    }
}

bool down(int vk) { return (GetKeyState(vk) & 0x8000) != 0; }

}  // namespace

// ---------------------------------------------------------------------------------------------
IpcClient::~IpcClient() { stop(); }

void IpcClient::stop() {
    {
        std::lock_guard<std::mutex> g(m_);
        stop_ = true;
    }
    cv_.notify_all();
    if (th_.joinable()) th_.join();
    std::lock_guard<std::mutex> g(m_);
    stop_ = false;
    q_.clear();
}

void IpcClient::send_speech(std::uint64_t id, const std::u32string& t) {
    if (t.empty() || t.size() > kMaxIpcChars) return;
    std::lock_guard<std::mutex> g(m_);
    if (q_.size() >= 12) q_.pop_front();  // bounded: drop the oldest pending item
    q_.emplace_back((static_cast<std::uint64_t>(GetCurrentProcessId()) << 32) | (id & 0xFFFFFFFFull), to_w(t));
    if (!th_.joinable()) th_ = std::thread([this] { run(); });
    cv_.notify_one();
}

void IpcClient::run() {
    for (;;) {
        std::pair<std::uint64_t, std::wstring> item;
        {
            std::unique_lock<std::mutex> lk(m_);
            cv_.wait(lk, [&] { return stop_ || !q_.empty(); });
            if (stop_) return;
            item = std::move(q_.front());
            q_.pop_front();
        }
        HWND broker = FindWindowW(kBrokerWindowClass, nullptr);
        if (!broker) continue;
        std::vector<BYTE> buf(sizeof(IpcHeader) + item.second.size() * sizeof(wchar_t));
        IpcHeader h;
        h.kind = static_cast<DWORD>(IpcKind::SpeechCommit);
        h.length_chars = static_cast<DWORD>(item.second.size());
        h.commit_id = item.first;
        memcpy(buf.data(), &h, sizeof h);
        memcpy(buf.data() + sizeof h, item.second.data(), item.second.size() * sizeof(wchar_t));
        COPYDATASTRUCT cds{static_cast<ULONG_PTR>(IpcKind::SpeechCommit), static_cast<DWORD>(buf.size()), buf.data()};
        DWORD_PTR res = 0;
        SendMessageTimeoutW(broker, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&cds), SMTO_ABORTIFHUNG | SMTO_BLOCK, 500, &res);
    }
}

// ---------------------------------------------------------------------------------------------
TextService::TextService() { ++g_dll_refs; }
TextService::~TextService() { --g_dll_refs; }

STDMETHODIMP TextService::QueryInterface(REFIID riid, void** ppv) {
    if (!ppv) return E_INVALIDARG;
    *ppv = nullptr;
    if (riid == IID_IUnknown || riid == IID_ITfTextInputProcessor || riid == IID_ITfTextInputProcessorEx)
        *ppv = static_cast<ITfTextInputProcessorEx*>(this);
    else if (riid == IID_ITfThreadMgrEventSink) *ppv = static_cast<ITfThreadMgrEventSink*>(this);
    else if (riid == IID_ITfKeyEventSink) *ppv = static_cast<ITfKeyEventSink*>(this);
    else if (riid == IID_ITfCompositionSink) *ppv = static_cast<ITfCompositionSink*>(this);
    else if (riid == IID_ITfTextEditSink) *ppv = static_cast<ITfTextEditSink*>(this);
    else if (riid == IID_ITfCompartmentEventSink) *ppv = static_cast<ITfCompartmentEventSink*>(this);
    if (!*ppv) return E_NOINTERFACE;
    AddRef();
    return S_OK;
}
STDMETHODIMP_(ULONG) TextService::AddRef() { return static_cast<ULONG>(++ref_); }
STDMETHODIMP_(ULONG) TextService::Release() {
    long r = --ref_;
    if (r == 0) delete this;
    return static_cast<ULONG>(r);
}

STDMETHODIMP TextService::Activate(ITfThreadMgr* ptim, TfClientId tid) { return ActivateEx(ptim, tid, 0); }

STDMETHODIMP TextService::ActivateEx(ITfThreadMgr* ptim, TfClientId tid, DWORD) {
    thread_mgr_ = ptim;
    thread_mgr_->AddRef();
    client_id_ = tid;

    wchar_t path[MAX_PATH * 2] = {};
    GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    app_.full_path = path;
    const wchar_t* slash = wcsrchr(path, L'\\');
    app_.exe_name = slash ? slash + 1 : path;
    using GetPkgFn = LONG(WINAPI*)(UINT32*, PWSTR);
    if (auto fn = reinterpret_cast<GetPkgFn>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetCurrentPackageFamilyName"))) {
        wchar_t fam[256] = {};
        UINT32 len = ARRAYSIZE(fam);
        if (fn(&len, fam) == ERROR_SUCCESS) app_.package_family = fam;
    }

    ITfSource* src = nullptr;
    if (SUCCEEDED(thread_mgr_->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&src)))) {
        src->AdviseSink(IID_ITfThreadMgrEventSink, static_cast<ITfThreadMgrEventSink*>(this), &thread_mgr_cookie_);
        src->Release();
    }
    ITfKeystrokeMgr* km = nullptr;
    if (SUCCEEDED(thread_mgr_->QueryInterface(IID_ITfKeystrokeMgr, reinterpret_cast<void**>(&km)))) {
        km->AdviseKeyEventSink(client_id_, static_cast<ITfKeyEventSink*>(this), TRUE);
        km->Release();
    }
    ITfCompartmentMgr* gm = nullptr;
    if (SUCCEEDED(thread_mgr_->GetGlobalCompartment(&gm))) {
        ITfCompartment* comp = nullptr;
        if (SUCCEEDED(gm->GetCompartment(GUID_Compartment_State, &comp))) {
            ITfSource* cs = nullptr;
            if (SUCCEEDED(comp->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&cs)))) {
                cs->AdviseSink(IID_ITfCompartmentEventSink, static_cast<ITfCompartmentEventSink*>(this), &global_comp_cookie_);
                cs->Release();
            }
            comp->Release();
        }
        gm->Release();
    }
    overlay_ = std::make_unique<TeacherOverlay>();
    read_global_state();
    load_snapshot_if_needed(true);
    langbar_ = LangBarButton::create(this, thread_mgr_);
    install_mouse_hook();

    ITfDocumentMgr* dm = nullptr;
    if (SUCCEEDED(thread_mgr_->GetFocus(&dm)) && dm) {
        OnSetFocus(dm, nullptr);
        dm->Release();
    }
    return S_OK;
}

STDMETHODIMP TextService::Deactivate() {
    remove_mouse_hook();
    ipc_.stop();
    if (overlay_) overlay_->hide();
    overlay_.reset();
    if (langbar_) {
        langbar_->remove(thread_mgr_);
        langbar_->Release();
        langbar_ = nullptr;
    }
    set_focus_context(nullptr);
    safe_release(composition_);
    safe_release(last_commit_range_);
    engine_.reset();
    if (thread_mgr_) {
        ITfSource* src = nullptr;
        if (thread_mgr_cookie_ != TF_INVALID_COOKIE &&
            SUCCEEDED(thread_mgr_->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&src)))) {
            src->UnadviseSink(thread_mgr_cookie_);
            src->Release();
        }
        thread_mgr_cookie_ = TF_INVALID_COOKIE;
        ITfKeystrokeMgr* km = nullptr;
        if (SUCCEEDED(thread_mgr_->QueryInterface(IID_ITfKeystrokeMgr, reinterpret_cast<void**>(&km)))) {
            km->UnadviseKeyEventSink(client_id_);
            km->Release();
        }
        ITfCompartmentMgr* gm = nullptr;
        if (global_comp_cookie_ != TF_INVALID_COOKIE && SUCCEEDED(thread_mgr_->GetGlobalCompartment(&gm))) {
            ITfCompartment* comp = nullptr;
            if (SUCCEEDED(gm->GetCompartment(GUID_Compartment_State, &comp))) {
                ITfSource* cs = nullptr;
                if (SUCCEEDED(comp->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&cs)))) {
                    cs->UnadviseSink(global_comp_cookie_);
                    cs->Release();
                }
                comp->Release();
            }
            gm->Release();
        }
        global_comp_cookie_ = TF_INVALID_COOKIE;
    }
    safe_release(thread_mgr_);
    client_id_ = TF_CLIENTID_NULL;
    return S_OK;
}

// ---- state / snapshot -----------------------------------------------------------------------
bool TextService::broker_alive() const {
    HANDLE h = OpenMutexW(SYNCHRONIZE, FALSE, kBrokerMutex);
    if (!h) return false;
    CloseHandle(h);
    return true;
}

void TextService::read_global_state() {
    if (!thread_mgr_) return;
    ITfCompartmentMgr* gm = nullptr;
    if (FAILED(thread_mgr_->GetGlobalCompartment(&gm))) return;
    ITfCompartment* comp = nullptr;
    if (SUCCEEDED(gm->GetCompartment(GUID_Compartment_State, &comp))) {
        VARIANT v;
        VariantInit(&v);
        if (SUCCEEDED(comp->GetValue(&v)) && v.vt == VT_I4) {
            const auto val = static_cast<std::uint32_t>(v.lVal);
            vn_enabled_ = (val & 1u) != 0;
            broker_running_bit_ = (val & 2u) != 0;
            global_generation_ = val >> 2;
        } else {
            broker_running_bit_ = false;
        }
        VariantClear(&v);
        comp->Release();
    }
    gm->Release();
}

void TextService::write_global_state(bool vn) {
    if (!thread_mgr_) return;
    ITfCompartmentMgr* gm = nullptr;
    if (FAILED(thread_mgr_->GetGlobalCompartment(&gm))) return;
    ITfCompartment* comp = nullptr;
    if (SUCCEEDED(gm->GetCompartment(GUID_Compartment_State, &comp))) {
        VARIANT v;
        VariantInit(&v);
        v.vt = VT_I4;
        v.lVal = static_cast<LONG>((static_cast<std::uint32_t>(global_generation_) << 2) | (broker_running_bit_ ? 2u : 0u) |
                                   (vn ? 1u : 0u));
        comp->SetValue(client_id_, &v);
        comp->Release();
    }
    gm->Release();
}

void TextService::load_snapshot_if_needed(bool force) {
    if (!force && snap_ && loaded_generation_ == global_generation_) return;
    std::string data;
    if (!read_file_utf8(snapshot_path(), data, 8u << 20)) return;  // keep previous snapshot if any
    auto s = snapshot_from_json(data);
    if (!s) return;
    macros_ = std::make_shared<const MacroTable>(s->macros, s->generation);
    loaded_generation_ = s->generation;
    snap_ = std::move(s);
    options_dirty_ = true;
    if (!composition_) apply_effective_options();
}

void TextService::apply_effective_options() {
    if (!snap_) return;
    EngineOptions o = snap_->options;
    o.vietnamese_enabled = vn_enabled_;
    auto rp = resolve_profile(snap_->profiles, app_);
    excluded_ = rp.excluded;
    o = apply_profile(o, rp.profile);
    profile_id_ = rp.profile ? rp.profile->id : std::string();
    effective_ = o;
    engine_.set_options(o);
    options_dirty_ = false;
    update_langbar();
}

void TextService::update_langbar() {
    if (langbar_) langbar_->refresh(vn_enabled_);
}

void TextService::toggle_vietnamese() {
    const bool vn = !vn_enabled_;
    vn_enabled_ = vn;
    write_global_state(vn);
    if (edit_sink_ctx_ && composition_) release_token(edit_sink_ctx_);
    apply_effective_options();
    if (overlay_) overlay_->hide();
}

STDMETHODIMP TextService::OnChange(REFGUID guid) {
    if (guid != GUID_Compartment_State) return S_OK;
    const bool prev_vn = vn_enabled_;
    read_global_state();
    load_snapshot_if_needed(false);
    if (prev_vn != vn_enabled_) {
        if (edit_sink_ctx_ && composition_) release_token(edit_sink_ctx_);
        options_dirty_ = true;
    }
    if (options_dirty_ && !composition_) apply_effective_options();
    update_langbar();
    return S_OK;
}

ContextStamp TextService::stamp() const {
    ContextStamp c;
    c.focus_epoch = focus_epoch_;
    c.document_revision = doc_revision_;
    c.config_generation = loaded_generation_;
    c.sensitive_field = sensitive_;
    c.can_verify_owned_range = true;
    return c;
}

void TextService::reset_engine() {
    engine_.reset();
    engine_.set_sentence_start(SentenceStart::Unknown);
    if (overlay_) overlay_->hide();
}

// ---- focus / context ------------------------------------------------------------------------
void TextService::set_focus_context(ITfContext* ctx) {
    if (edit_sink_ctx_) {
        ITfSource* s = nullptr;
        if (text_edit_cookie_ != TF_INVALID_COOKIE &&
            SUCCEEDED(edit_sink_ctx_->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&s)))) {
            s->UnadviseSink(text_edit_cookie_);
            s->Release();
        }
        text_edit_cookie_ = TF_INVALID_COOKIE;
        safe_release(edit_sink_ctx_);
    }
    if (!ctx) return;
    edit_sink_ctx_ = ctx;
    edit_sink_ctx_->AddRef();
    ITfSource* s = nullptr;
    if (SUCCEEDED(ctx->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&s)))) {
        s->AdviseSink(IID_ITfTextEditSink, static_cast<ITfTextEditSink*>(this), &text_edit_cookie_);
        s->Release();
    }
}

void TextService::check_context_sensitivity(ITfContext* ctx) {
    sensitive_ = false;
    if (!ctx) return;
    ITfCompartmentMgr* cm = nullptr;
    if (SUCCEEDED(ctx->QueryInterface(IID_ITfCompartmentMgr, reinterpret_cast<void**>(&cm)))) {
        for (const GUID* g : {&GUID_COMPARTMENT_KEYBOARD_DISABLED, &GUID_COMPARTMENT_EMPTYCONTEXT}) {
            ITfCompartment* c = nullptr;
            if (SUCCEEDED(cm->GetCompartment(*g, &c))) {
                VARIANT v;
                VariantInit(&v);
                if (SUCCEEDED(c->GetValue(&v)) && v.vt == VT_I4 && v.lVal != 0) sensitive_ = true;
                VariantClear(&v);
                c->Release();
            }
        }
        cm->Release();
    }
    if (sensitive_) return;
    // InputScope (password) is a hint read in an async read-only session; it never sends text anywhere.
    ctx->AddRef();
    auto* sess = new FnEditSession([this, ctx](TfEditCookie ec) -> HRESULT {
        TF_SELECTION sel{};
        ULONG n = 0;
        if (SUCCEEDED(ctx->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel, &n)) && n == 1) {
            ITfProperty* prop = nullptr;
            if (SUCCEEDED(ctx->GetProperty(kPropInputScope, &prop))) {
                VARIANT v;
                VariantInit(&v);
                if (SUCCEEDED(prop->GetValue(ec, sel.range, &v)) && v.vt == VT_UNKNOWN && v.punkVal) {
                    ITfInputScope* is = nullptr;
                    if (SUCCEEDED(v.punkVal->QueryInterface(IID_ITfInputScope, reinterpret_cast<void**>(&is)))) {
                        InputScope* scopes = nullptr;
                        UINT count = 0;
                        if (SUCCEEDED(is->GetInputScopes(&scopes, &count)) && scopes) {
                            for (UINT i = 0; i < count; ++i)
                                if (scopes[i] == IS_PASSWORD || scopes[i] == IS_NUMERIC_PASSWORD || scopes[i] == IS_NUMERIC_PIN)
                                    sensitive_ = true;
                            CoTaskMemFree(scopes);
                        }
                        is->Release();
                    }
                }
                VariantClear(&v);
                prop->Release();
            }
            sel.range->Release();
        }
        ctx->Release();
        return S_OK;
    });
    HRESULT hrs = S_OK;
    if (FAILED(ctx->RequestEditSession(client_id_, sess, TF_ES_ASYNCDONTCARE | TF_ES_READ, &hrs))) ctx->Release();
    sess->Release();
}

STDMETHODIMP TextService::OnSetFocus(ITfDocumentMgr* focus, ITfDocumentMgr*) {
    ++focus_epoch_;
    safe_release(composition_);  // TSF terminates it for the old context
    safe_release(last_commit_range_);
    reset_engine();
    ITfContext* ctx = nullptr;
    if (focus) focus->GetTop(&ctx);
    set_focus_context(ctx);
    check_context_sensitivity(ctx);
    read_global_state();
    load_snapshot_if_needed(false);
    if (options_dirty_) apply_effective_options();
    if (ctx) ctx->Release();
    return S_OK;
}

// ---- keys -----------------------------------------------------------------------------------
TextService::KeyInfo TextService::classify(WPARAM vk, LPARAM lp) const {
    KeyInfo k;
    if (is_modifier(vk)) return k;
    const bool ctrl = down(VK_CONTROL), alt = down(VK_MENU), win = down(VK_LWIN) || down(VK_RWIN);
    switch (vk) {
        case VK_BACK: k.cls = (ctrl || alt) ? KeyClass::Foreign : KeyClass::Backspace; return k;
        case VK_RETURN: k.cls = (ctrl || alt || win) ? KeyClass::Foreign : KeyClass::Enter; return k;
        case VK_TAB: k.cls = (ctrl || alt || win) ? KeyClass::Foreign : KeyClass::Tab; return k;
        case VK_SPACE: k.cls = (ctrl || alt || win) ? KeyClass::Foreign : KeyClass::Space; return k;
        case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN: case VK_HOME: case VK_END: case VK_PRIOR:
        case VK_NEXT: case VK_DELETE: case VK_INSERT: case VK_ESCAPE:
            k.cls = KeyClass::Foreign;
            return k;
        default: break;
    }
    if (vk >= VK_F1 && vk <= VK_F24) {
        k.cls = KeyClass::Foreign;
        return k;
    }
    BYTE ks[256] = {};
    if (!GetKeyboardState(ks)) return k;
    WCHAR buf[8] = {};
    const UINT scan = (static_cast<UINT>(lp) >> 16) & 0xFF;
    // Windows pairs a vi-VN TIP with the "Vietnamese" layout whose number row yields ă â ê ô,
    // combining marks and đ. Telex/VNI are defined on the physical US keys, so translate with
    // the US layout whenever the active layout is Vietnamese; other layouts are respected.
    HKL hkl = GetKeyboardLayout(0);
    if (PRIMARYLANGID(LOWORD(reinterpret_cast<ULONG_PTR>(hkl))) == LANG_VIETNAMESE) {
        static HKL us = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);
        if (us) hkl = us;
    }
    int n = ToUnicodeEx(static_cast<UINT>(vk), scan, ks, buf, 8, 0x4 /* don't change kbd state */, hkl);
    const bool altgr = ctrl && alt && n == 1;
    if ((ctrl || alt || win) && !altgr) {
        k.cls = KeyClass::Foreign;
        return k;
    }
    if (n == 1 && buf[0] >= 0x20 && buf[0] != 0x7F && !(buf[0] >= 0xD800 && buf[0] <= 0xDFFF)) {
        k.cls = KeyClass::Text;
        k.ch = buf[0];
    }
    return k;
}

InputEvent TextService::make_event(const KeyInfo& k, ITfContext*) {
    InputEvent ev;
    ev.context = stamp();
    ev.context.can_verify_owned_range = last_commit_range_ != nullptr || composition_ != nullptr;
    switch (k.cls) {
        case KeyClass::Text: ev.kind = EventKind::Text; ev.text = std::u32string(1, k.ch); break;
        case KeyClass::Backspace: ev.kind = EventKind::Backspace; break;
        case KeyClass::Space: ev.kind = EventKind::Boundary; ev.boundary = BoundaryKind::Space; break;
        case KeyClass::Enter: ev.kind = EventKind::Boundary; ev.boundary = BoundaryKind::Enter; break;
        case KeyClass::Tab: ev.kind = EventKind::Boundary; ev.boundary = BoundaryKind::Tab; break;
        default: ev.kind = EventKind::Navigation; break;
    }
    return ev;
}

namespace {
// True when Windows paired our TIP with the "Vietnamese" keyboard layout (number row = ă â ê ô…).
bool vietnamese_layout() { return PRIMARYLANGID(LOWORD(reinterpret_cast<ULONG_PTR>(GetKeyboardLayout(0)))) == LANG_VIETNAMESE; }
}  // namespace

// ---- mouse: commit the open word before the app moves the caret ----------------------------
namespace {
thread_local TextService* t_mouse_owner = nullptr;
thread_local HHOOK t_mouse_hook = nullptr;
LRESULT CALLBACK mouse_proc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && t_mouse_owner) {
        switch (wp) {
            case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN:
            case WM_LBUTTONDBLCLK: case WM_NCLBUTTONDOWN: case WM_NCRBUTTONDOWN: case WM_NCMBUTTONDOWN: {
                const auto* mh = reinterpret_cast<const MOUSEHOOKSTRUCT*>(lp);
                const bool client_click = wp == WM_LBUTTONDOWN || wp == WM_RBUTTONDOWN || wp == WM_MBUTTONDOWN || wp == WM_LBUTTONDBLCLK;
                if (mh && t_mouse_owner->commit_before_mouse(mh->hwnd, client_click, static_cast<UINT>(wp), mh->pt))
                    return 1;  // swallowed: replayed after the composition is committed
                break;
            }
            default: break;
        }
    }
    return CallNextHookEx(t_mouse_hook, code, wp, lp);
}
}  // namespace

void TextService::install_mouse_hook() {
    if (t_mouse_hook) return;
    t_mouse_owner = this;
    // Thread-local hook in the host's own UI thread only (not global): sees clicks before the app does.
    t_mouse_hook = SetWindowsHookExW(WH_MOUSE, mouse_proc, nullptr, GetCurrentThreadId());
}

void TextService::remove_mouse_hook() {
    if (t_mouse_hook) UnhookWindowsHookEx(t_mouse_hook);
    t_mouse_hook = nullptr;
    t_mouse_owner = nullptr;
}

// A plain EDIT control, including superclassed ones (WinForms TextBox "WindowsForms10.EDIT…",
// Delphi TEdit…): RealGetWindowClass reports the system base class.
static bool is_legacy_edit(HWND h) {
    wchar_t cls[64] = {};
    if (!h) return false;
    if (RealGetWindowClassW(h, cls, 64) && _wcsicmp(cls, L"Edit") == 0) return true;
    return GetClassNameW(h, cls, 64) && (_wcsicmp(cls, L"Edit") == 0 || wcsstr(cls, L".EDIT.") != nullptr);
}

bool TextService::commit_before_mouse(HWND hwnd, bool client, UINT msg, POINT pt) {
    if (!composition_ || !edit_sink_ctx_) return false;
    bool legacy = false;
    HWND focus = GetFocus();
    if (HIMC himc = focus ? ImmGetContext(focus) : nullptr) {
        legacy = ImmGetCompositionStringW(himc, GCS_COMPSTR, nullptr, 0) > 0;
        ImmReleaseContext(focus, himc);
    }
    const bool legacy_edit = legacy && is_legacy_edit(focus);
    // Left press on the EDIT itself, or on the composition window CUAS draws over it (same thread,
    // not the app frame) — the user clicked or started dragging on the word being typed.
    const bool on_edit = msg == WM_LBUTTONDOWN && hwnd == focus;
    const bool on_comp_window = (msg == WM_LBUTTONDOWN || msg == WM_NCLBUTTONDOWN) && hwnd && hwnd != focus &&
                                hwnd != GetAncestor(focus, GA_ROOT) &&
                                GetWindowThreadProcessId(hwnd, nullptr) == GetCurrentThreadId();
    if (legacy_edit && (on_edit || on_comp_window)) {
        {
            // Plain EDIT (Notepad via CUAS): swallow the press, commit the word through IMM (CUAS
            // completes it synchronously and hands the result string to the EDIT), then replay the
            // press so it lands on the committed text.
            if (HIMC himc = ImmGetContext(focus)) {
                ImmNotifyIME(himc, NI_COMPOSITIONSTR, CPS_COMPLETE, 0);
                ImmReleaseContext(focus, himc);
            }
            if (composition_) release_token(edit_sink_ctx_);
            engine_.reset();
            ++doc_revision_;
            INPUT in[2] = {};
            in[0].type = in[1].type = INPUT_MOUSE;
            in[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
            in[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
            in[0].mi.dwExtraInfo = in[1].mi.dwExtraInfo = kInjectedMarker;
            const bool still_down = (GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON) & 0x8000) != 0;
            SendInput(still_down ? 1 : 2, in, sizeof(INPUT));  // a quick click already released: replay its release too
            return true;
        }
    }
    if (legacy || !client || !hwnd) {
        // Other legacy IMM windows: ending the composition from a mouse hook was measured to lose
        // or misplace text there, so the click is left untouched.
        return false;
    }
    release_token(edit_sink_ctx_);  // TSF-native apps: end the composition where it is, as displayed
    engine_.reset();
    ++doc_revision_;
    return false;
}
void TextService::insert_char(ITfContext* pic, char32_t ch) {
    // Layout safety net: a printable key we do not transform is inserted as its US-layout
    // character, instead of letting the Vietnamese layout turn Shift+2 into "Â" or 1 into "ă".
    std::wstring t = to_w(std::u32string(1, ch));
    auto* sess = new FnEditSession([&](TfEditCookie ec) -> HRESULT {
        ITfInsertAtSelection* ins = nullptr;
        if (FAILED(pic->QueryInterface(IID_ITfInsertAtSelection, reinterpret_cast<void**>(&ins)))) return E_NOINTERFACE;
        ITfRange* r = nullptr;
        HRESULT hr = ins->InsertTextAtSelection(ec, 0, t.c_str(), static_cast<LONG>(t.size()), &r);
        ins->Release();
        if (SUCCEEDED(hr) && r) {
            set_selection_end(ec, pic, r);
            r->Release();
        }
        return hr;
    });
    HRESULT hrs = E_FAIL;
    in_own_session_ = true;
    pic->RequestEditSession(client_id_, sess, TF_ES_SYNC | TF_ES_READWRITE, &hrs);
    in_own_session_ = false;
    sess->Release();
    ++doc_revision_;
}

// Typing over a selection in a legacy EDIT control (Notepad via CUAS): CUAS keeps the selected text on
// screen in front of the composition until it is committed. Delete the selection first, as the app
// itself would for a typed character. Plain EDIT only; TSF-native controls replace the selection.
static void clear_legacy_edit_selection() {
    HWND f = GetFocus();
    if (!is_legacy_edit(f)) return;
    DWORD a = 0, b = 0;
    SendMessageW(f, EM_GETSEL, reinterpret_cast<WPARAM>(&a), reinterpret_cast<LPARAM>(&b));
    if (a != b) SendMessageW(f, WM_CLEAR, 0, 0);
}

bool TextService::decide(ITfContext* pic, const KeyInfo& k) {
    const bool active = snap_ && broker_running_bit_ && !excluded_ && !sensitive_;
    const bool fix_layout = k.cls == KeyClass::Text && !sensitive_ && vietnamese_layout();
    if (!active) return fix_layout || (composition_ != nullptr && k.cls != KeyClass::Ignore);  // finish what we own
    switch (k.cls) {
        case KeyClass::Ignore: return false;
        case KeyClass::Foreign:
        case KeyClass::Enter:
        case KeyClass::Tab: return composition_ != nullptr;
        default: break;
    }
    InputEngine probe = engine_;  // OnTestKeyDown must not mutate: decide on a copy
    ScopedMacros view(macros_, profile_id_, &effective_);
    EditPlan p = probe.prepare(make_event(k, pic), view);
    return p.disposition == Disposition::Consume || fix_layout;
}

STDMETHODIMP TextService::OnTestKeyDown(ITfContext* pic, WPARAM vk, LPARAM lp, BOOL* eaten) {
    *eaten = FALSE;
    if (GetMessageExtraInfo() == static_cast<LPARAM>(kInjectedMarker)) return S_OK;  // our own forwarded key
    // Modifier-only toggle tracking (state of the chord only, never token/text).
    if (vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL) {
        ctrl_down_ = true;
        if (shift_down_) chord_armed_ = true;
    } else if (vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT) {
        shift_down_ = true;
        if (ctrl_down_) chord_armed_ = true;
    } else if (vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU) {
        alt_down_ = true;
        chord_broken_ = true;
    } else {
        chord_broken_ = true;
    }
    if (snap_ && snap_->toggle == ToggleHotkey::AltZ && vk == 'Z' && down(VK_MENU) && !down(VK_CONTROL)) {
        *eaten = TRUE;
        return S_OK;
    }
    const KeyInfo ki = classify(vk, lp);
    // Navigation / shortcut keys reach only this callback when nothing is composing: they move the
    // caret elsewhere, so an English sentence context ends here (idempotent; no text effect).
    if (ki.cls == KeyClass::Foreign) {
        engine_.end_english_context();
        commit_echo_ = false;
    }
    *eaten = decide(pic, ki) ? TRUE : FALSE;
    return S_OK;
}

STDMETHODIMP TextService::OnKeyDown(ITfContext* pic, WPARAM vk, LPARAM lp, BOOL* eaten) {
    *eaten = FALSE;
    if (GetMessageExtraInfo() == static_cast<LPARAM>(kInjectedMarker)) return S_OK;
    commit_echo_ = false;  // a real key: later text changes are no longer the echo of our last commit
    if (snap_ && snap_->toggle == ToggleHotkey::AltZ && vk == 'Z' && down(VK_MENU) && !down(VK_CONTROL)) {
        toggle_vietnamese();
        *eaten = TRUE;
        return S_OK;
    }
    const KeyInfo k = classify(vk, lp);
    if (!decide(pic, k)) return S_OK;
    const bool active = snap_ && broker_running_bit_ && !excluded_ && !sensitive_;
    ScopedMacros view(macros_, profile_id_, &effective_);
    if (!active || k.cls == KeyClass::Foreign) {
        if (k.cls == KeyClass::Foreign) engine_.end_english_context();  // arrows, Home/End, Ctrl+… end an English sentence
        release_token(pic);
        if (k.cls == KeyClass::Text && vietnamese_layout()) insert_char(pic, k.ch);
        else reinject(vk, lp);
        *eaten = TRUE;
        return S_OK;
    }
    if (!composition_ && k.cls == KeyClass::Text) clear_legacy_edit_selection();  // before the engine sees the key
    EditPlan plan = engine_.prepare(make_event(k, pic), view);
    if (k.cls == KeyClass::Enter || k.cls == KeyClass::Tab) {
        if (plan.disposition == Disposition::Consume) run_plan(pic, std::move(plan), /*strip_boundary=*/true);
        else release_token(pic);
        reinject(vk, lp);  // the app handles Enter/Tab natively after the word is committed
        *eaten = TRUE;
        return S_OK;
    }
    if (plan.disposition != Disposition::Consume) {
        engine_.resolve({plan.plan_id, stamp(), ApplyStatus::StateOnly});
        if (k.cls == KeyClass::Text && vietnamese_layout()) {
            insert_char(pic, k.ch);
            *eaten = TRUE;
        }
        return S_OK;
    }
    run_plan(pic, std::move(plan), false);
    *eaten = TRUE;
    return S_OK;
}

STDMETHODIMP TextService::OnTestKeyUp(ITfContext*, WPARAM vk, LPARAM, BOOL* eaten) {
    *eaten = FALSE;
    const bool is_ctrl = vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL;
    const bool is_shift = vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT;
    if (is_ctrl || is_shift) {
        if (chord_armed_ && !chord_broken_ && !alt_down_ && snap_ && snap_->toggle == ToggleHotkey::CtrlShift &&
            broker_running_bit_) {
            toggle_vietnamese();
        }
        chord_armed_ = false;
        if (is_ctrl) ctrl_down_ = false;
        if (is_shift) shift_down_ = false;
    }
    if (vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU) alt_down_ = false;
    if (!ctrl_down_ && !shift_down_ && !alt_down_) chord_broken_ = false;
    return S_OK;
}

STDMETHODIMP TextService::OnKeyUp(ITfContext*, WPARAM, LPARAM, BOOL* eaten) {
    *eaten = FALSE;
    return S_OK;
}

void TextService::reinject(WPARAM vk, LPARAM lp) {
    INPUT in[2] = {};
    for (int i = 0; i < 2; ++i) {
        in[i].type = INPUT_KEYBOARD;
        in[i].ki.wVk = static_cast<WORD>(vk);
        in[i].ki.wScan = static_cast<WORD>((lp >> 16) & 0xFF);
        in[i].ki.dwFlags = ((lp >> 24) & 1) ? KEYEVENTF_EXTENDEDKEY : 0;
        in[i].ki.dwExtraInfo = kInjectedMarker;
    }
    in[1].ki.dwFlags |= KEYEVENTF_KEYUP;
    SendInput(2, in, sizeof(INPUT));  // forwarding a non-text key only; never used to write text
}

// ---- edits ----------------------------------------------------------------------------------
HRESULT TextService::apply_plan(TfEditCookie ec, ITfContext* pic, const EditPlan& plan, RECT* rect) {
    if (plan.edit == EditKind::ReleaseOwnedRange) {
        if (composition_) {
            composition_->EndComposition(ec);
            safe_release(composition_);
        }
        return S_OK;
    }
    const std::wstring expected = to_w(plan.expected_owned_text);
    const std::wstring repl = to_w(plan.replacement_nfc);
    ITfRange* range = nullptr;
    ITfContextComposition* cc = nullptr;
    if (FAILED(pic->QueryInterface(IID_ITfContextComposition, reinterpret_cast<void**>(&cc)))) return E_NOINTERFACE;
    HRESULT hr = S_OK;
    if (plan.targets_last_commit) {
        if (!last_commit_range_ || !same_nfc(range_text(ec, last_commit_range_), expected) ||
            !selection_at_end(ec, pic, last_commit_range_)) {
            cc->Release();
            return E_FAIL;
        }
        hr = cc->StartComposition(ec, last_commit_range_, static_cast<ITfCompositionSink*>(this), &composition_);
        safe_release(last_commit_range_);
        if (FAILED(hr) || !composition_) {
            cc->Release();
            return FAILED(hr) ? hr : E_FAIL;
        }
        composition_->GetRange(&range);
    } else if (composition_) {
        composition_->GetRange(&range);
        if (!range || !same_nfc(range_text(ec, range), expected) || !selection_at_end(ec, pic, range)) {
            safe_release(range);
            cc->Release();
            return E_FAIL;  // stale: never edit a range we cannot verify
        }
    } else {
        if (!expected.empty()) {
            cc->Release();
            return E_FAIL;
        }
        safe_release(last_commit_range_);
        ITfInsertAtSelection* ins = nullptr;
        if (SUCCEEDED(pic->QueryInterface(IID_ITfInsertAtSelection, reinterpret_cast<void**>(&ins)))) {
            hr = ins->InsertTextAtSelection(ec, TF_IAS_QUERYONLY, nullptr, 0, &range);
            ins->Release();
        } else {
            hr = E_NOINTERFACE;
        }
        if (SUCCEEDED(hr) && range) hr = cc->StartComposition(ec, range, static_cast<ITfCompositionSink*>(this), &composition_);
        safe_release(range);
        if (FAILED(hr) || !composition_) {
            cc->Release();
            return FAILED(hr) ? hr : E_FAIL;
        }
        composition_->GetRange(&range);
    }
    cc->Release();
    if (!range) return E_FAIL;
    hr = range->SetText(ec, 0, repl.c_str(), static_cast<LONG>(repl.size()));
    if (FAILED(hr)) {
        range->Release();
        return hr;
    }
    set_selection_end(ec, pic, range);
    if (plan.edit == EditKind::CommitOwnedRange || repl.empty()) {
        if (plan.edit == EditKind::CommitOwnedRange && !repl.empty()) range->Clone(&last_commit_range_);
        composition_->EndComposition(ec);
        safe_release(composition_);
    } else if (rect && !plan.suggestions.empty()) {
        ITfContextView* view = nullptr;
        if (SUCCEEDED(pic->GetActiveView(&view))) {
            BOOL clipped = FALSE;
            if (FAILED(view->GetTextExt(ec, range, rect, &clipped)) || clipped) SetRectEmpty(rect);
            view->Release();
        }
    }
    range->Release();
    return S_OK;
}

HRESULT TextService::run_plan(ITfContext* pic, EditPlan plan, bool strip_boundary) {
    if (plan.commit) commit_echo_ = true;
    if (strip_boundary && plan.adapter_inserts_boundary && !plan.replacement_nfc.empty()) {
        plan.replacement_nfc.pop_back();
        plan.adapter_inserts_boundary = false;
    }
    RECT rc{};
    const bool had_composition = composition_ != nullptr;
    auto* sess = new FnEditSession([&](TfEditCookie ec) { return apply_plan(ec, pic, plan, &rc); });
    HRESULT hrs = E_FAIL;
    in_own_session_ = true;
    HRESULT hr = pic->RequestEditSession(client_id_, sess, TF_ES_SYNC | TF_ES_READWRITE, &hrs);
    in_own_session_ = false;
    sess->Release();
    const bool ok = SUCCEEDED(hr) && SUCCEEDED(hrs);
    if (ok) ++doc_revision_;
    if (!had_composition && composition_ && t_mouse_hook && t_mouse_owner == this) {
        // A word starts composing: put our mouse hook first in the chain. Controls such as the WinForms
        // PropertyGrid install their own thread mouse hook when editing starts and commit the cell on
        // an outside click; without this they would read the field before the word is committed.
        remove_mouse_hook();
        install_mouse_hook();
    }
    ApplyReceipt rcpt{plan.plan_id, stamp(), ok ? ApplyStatus::Applied : ApplyStatus::Failed};
    ResolveResult res = engine_.resolve(rcpt);
    if (!ok) {
        safe_release(last_commit_range_);
        if (overlay_) overlay_->hide();
    } else {
        if (res.confirmed_commit && res.confirmed_commit->speech_requested && !res.confirmed_commit->speech_text.empty())
            ipc_.send_speech(res.confirmed_commit->event_id, res.confirmed_commit->speech_text);
        if (overlay_) {
            if (effective_.teacher_enabled && !plan.suggestions.empty() && !IsRectEmpty(&rc)) overlay_->show(rc, plan.suggestions, snap_ ? snap_->teacher_style : TeacherStyle{});
            else overlay_->hide();
        }
    }
    if (options_dirty_ && !composition_) apply_effective_options();
    return ok ? S_OK : E_FAIL;
}

void TextService::release_token(ITfContext* pic) {
    InputEvent ev;
    ev.kind = EventKind::Navigation;
    ev.context = stamp();
    EditPlan p = engine_.prepare(ev, EmptyMacros{});
    if (composition_ && pic) {
        EditPlan rel;
        rel.edit = EditKind::ReleaseOwnedRange;
        auto* sess = new FnEditSession([&](TfEditCookie ec) { return apply_plan(ec, pic, rel, nullptr); });
        HRESULT hrs = E_FAIL;
        in_own_session_ = true;
        HRESULT hr = pic->RequestEditSession(client_id_, sess, TF_ES_SYNC | TF_ES_READWRITE, &hrs);
        in_own_session_ = false;
        sess->Release();
        if (GetEnvironmentVariableW(L"BGTV_DEBUG", nullptr, 0)) {
            wchar_t tp[MAX_PATH];
            GetTempPathW(MAX_PATH, tp);
            if (FILE* fp = _wfopen((std::wstring(tp) + L"bgtv_tip_debug.txt").c_str(), L"a")) {
                fwprintf(fp, L"release_token hr=0x%08lX hrs=0x%08lX\n", static_cast<unsigned long>(hr), static_cast<unsigned long>(hrs));
                fclose(fp);
            }
        }
    }
    safe_release(composition_);
    safe_release(last_commit_range_);
    (void)p;
    if (overlay_) overlay_->hide();
}

STDMETHODIMP TextService::OnCompositionTerminated(TfEditCookie, ITfComposition* comp) {
    if (comp == composition_ || !comp) {
        safe_release(composition_);
        InputEvent ev;
        ev.kind = EventKind::CompositionLost;
        ev.context = stamp();
        engine_.prepare(ev, EmptyMacros{});
        if (overlay_) overlay_->hide();
    }
    return S_OK;
}

STDMETHODIMP TextService::OnEndEdit(ITfContext* pic, TfEditCookie ec, ITfEditRecord* rec) {
    if (in_own_session_ || !rec) return S_OK;
    BOOL sel_changed = FALSE;
    rec->GetSelectionStatus(&sel_changed);
    bool text_changed = false;
    IEnumTfRanges* e = nullptr;
    if (SUCCEEDED(rec->GetTextAndPropertyUpdates(TF_GTP_INCL_TEXT, nullptr, 0, &e)) && e) {
        ITfRange* r = nullptr;
        ULONG f = 0;
        if (e->Next(1, &r, &f) == S_OK && f) {
            text_changed = true;
            r->Release();
        }
        e->Release();
    }
    if (!sel_changed && !text_changed) return S_OK;
    if (composition_) {
        // Still consistent if the caret sits at the end of our composition (e.g. app re-layout).
        ITfRange* range = nullptr;
        composition_->GetRange(&range);
        const bool fine = range && !text_changed && selection_at_end(ec, pic, range);
        safe_release(range);
        if (fine) return S_OK;
    }
    ++doc_revision_;
    safe_release(last_commit_range_);
    InputEvent ev;
    // Right after our own commit the app's own boundary insertion / composition end is an echo,
    // not an external edit (keeps the English-sentence context alive).
    ev.kind = text_changed && !commit_echo_ ? EventKind::ExternalEdit : EventKind::SelectionChanged;
    ev.context = stamp();
    engine_.prepare(ev, EmptyMacros{});
    if (overlay_) overlay_->hide();
    if (composition_ && pic) {
        // End our composition asynchronously: the range can no longer be trusted.
        ITfComposition* comp = composition_;
        composition_ = nullptr;
        auto* sess = new FnEditSession([comp](TfEditCookie wec) {
            comp->EndComposition(wec);
            comp->Release();
            return S_OK;
        });
        HRESULT hrs = S_OK;
        if (FAILED(pic->RequestEditSession(client_id_, sess, TF_ES_ASYNCDONTCARE | TF_ES_READWRITE, &hrs))) comp->Release();
        sess->Release();
    }
    return S_OK;
}

}  // namespace bgtv::win
