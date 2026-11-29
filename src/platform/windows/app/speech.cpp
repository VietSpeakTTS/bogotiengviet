#include "speech.hpp"
#include "i18n.hpp"

#include <sapi.h>

namespace bgtv::app {

std::vector<std::pair<std::wstring, std::wstring>> list_vietnamese_sapi_voices() {
    std::vector<std::pair<std::wstring, std::wstring>> out;
    for (const wchar_t* cat : {SPCAT_VOICES, L"HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech_OneCore\\Voices"}) {
        ISpObjectTokenCategory* c = nullptr;
        if (FAILED(CoCreateInstance(CLSID_SpObjectTokenCategory, nullptr, CLSCTX_ALL, IID_ISpObjectTokenCategory, reinterpret_cast<void**>(&c))))
            continue;
        IEnumSpObjectTokens* e = nullptr;
        if (SUCCEEDED(c->SetId(cat, FALSE)) && SUCCEEDED(c->EnumTokens(L"Language=42A", nullptr, &e)) && e) {
            ISpObjectToken* t = nullptr;
            ULONG f = 0;
            while (e->Next(1, &t, &f) == S_OK && f) {
                LPWSTR id = nullptr, name = nullptr;
                t->GetId(&id);
                t->GetStringValue(nullptr, &name);
                if (id) out.emplace_back(id, name ? name : id);
                CoTaskMemFree(id);
                CoTaskMemFree(name);
                t->Release();
            }
            e->Release();
        }
        c->Release();
    }
    return out;
}

// ---------------------------------------------------------------------------------------------
SpeechService::~SpeechService() { stop(); }

void SpeechService::start(Notify n) {
    notify_ = std::move(n);
    th_ = std::thread([this] { run(); });
}

void SpeechService::stop() {
    {
        std::lock_guard<std::mutex> g(m_);
        stop_ = true;
        q_.clear();
    }
    ++gen_;
    cv_.notify_all();
    if (th_.joinable()) th_.join();
}

void SpeechService::configure(const SpeechConfig& cfg) {
    cancel_all();
    std::lock_guard<std::mutex> g(m_);
    cfg_ = cfg;
}

void SpeechService::cancel_all() {
    {
        std::lock_guard<std::mutex> g(m_);
        q_.clear();
    }
    ++gen_;  // the voice speaking an older generation is purged by its wait loop
}

void SpeechService::enqueue(std::uint64_t id, const std::wstring& text) {
    if (text.empty() || text.size() > 4096) return;
    std::lock_guard<std::mutex> g(m_);
    if (id && seen_.count(id)) return;  // duplicate callback of the same confirmed commit
    if (id) {
        seen_.insert(id);
        seen_order_.push_back(id);
        if (seen_order_.size() > 512) {
            seen_.erase(seen_order_.front());
            seen_order_.pop_front();
        }
    }
    if (q_.size() >= 12) {
        q_.pop_front();
        ++dropped_;
    }
    q_.push_back({id, text});
    cv_.notify_one();
}

void SpeechService::speak_sample(const std::wstring& text) {
    std::lock_guard<std::mutex> g(m_);
    q_.clear();
    q_.push_back({0, text});
    cv_.notify_one();
}

void SpeechService::run() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    for (;;) {
        Job j;
        std::uint64_t g;
        {
            std::unique_lock<std::mutex> lk(m_);
            cv_.wait(lk, [&] { return stop_ || !q_.empty(); });
            if (stop_) break;
            j = q_.front();
            q_.pop_front();
            g = gen_;
        }
        ++spoken_;
        speak_now(j, g);
    }
    CoUninitialize();
}

bool SpeechService::speak_now(const Job& j, std::uint64_t g) {
    SpeechConfig cfg;
    {
        std::lock_guard<std::mutex> lk(m_);
        cfg = cfg_;
    }
    auto voices = list_vietnamese_sapi_voices();
    if (voices.empty()) {
        if (notify_) notify_(SpeechState::Error, TR(L"VOICE_UNAVAILABLE: Chưa có giọng tiếng Việt phù hợp trên máy."));
        return false;
    }
    std::wstring token_id = voices.front().first;
    for (auto& v : voices)
        if (v.first == cfg.voice_id) token_id = v.first;
    ISpVoice* voice = nullptr;
    if (FAILED(CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_ALL, IID_ISpVoice, reinterpret_cast<void**>(&voice)))) {
        if (notify_) notify_(SpeechState::Error, TR(L"VOICE_UNAVAILABLE: Không khởi tạo được SAPI."));
        return false;
    }
    ISpObjectToken* tok = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_SpObjectToken, nullptr, CLSCTX_ALL, IID_ISpObjectToken, reinterpret_cast<void**>(&tok)))) {
        if (SUCCEEDED(tok->SetId(nullptr, token_id.c_str(), FALSE))) voice->SetVoice(tok);
        tok->Release();
    }
    voice->SetRate(static_cast<long>((cfg.speed - 1.0) * 10.0));
    voice->SetVolume(static_cast<USHORT>(cfg.volume));
    if (notify_) notify_(SpeechState::Speaking, TR(L"Đang đọc"));
    HRESULT hr = voice->Speak(j.text.c_str(), SPF_ASYNC | SPF_IS_NOT_XML, nullptr);
    while (SUCCEEDED(hr) && voice->WaitUntilDone(100) == S_FALSE) {
        if (g != gen_) {
            voice->Speak(nullptr, SPF_PURGEBEFORESPEAK, nullptr);
            break;
        }
    }
    voice->Release();
    if (notify_) notify_(FAILED(hr) ? SpeechState::Error : SpeechState::Ready, FAILED(hr) ? TR(L"Lỗi SAPI khi đọc") : TR(L"Sẵn sàng (SAPI)"));
    return SUCCEEDED(hr);
}

}  // namespace bgtv::app
