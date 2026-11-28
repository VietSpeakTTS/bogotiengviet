#include "speech.hpp"
#include "i18n.hpp"

#include <dpapi.h>
#include <mmsystem.h>
#include <sapi.h>
#include <winhttp.h>

#include "../common/bgtv_win.h"
#include "json.hpp"

namespace bgtv::app {
namespace {

std::string u8(const std::wstring& w) { return win::wide_to_utf8(w); }

std::uint32_t rd32(const std::vector<BYTE>& d, size_t o) { return d[o] | (d[o + 1] << 8) | (d[o + 2] << 16) | (static_cast<std::uint32_t>(d[o + 3]) << 24); }
std::uint16_t rd16(const std::vector<BYTE>& d, size_t o) { return static_cast<std::uint16_t>(d[o] | (d[o + 1] << 8)); }

std::wstring secrets_dir() { return win::user_data_dir(L"secrets"); }

}  // namespace

bool validate_wav_pcm16(const std::vector<BYTE>& d, std::wstring* why) {
    auto bad = [&](const wchar_t* m) {
        if (why) *why = m;
        return false;
    };
    if (d.size() < 44) return bad(TR(L"quá ngắn"));
    if (d.size() > 10u * 1024 * 1024) return bad(TR(L"quá 10 MiB"));
    if (memcmp(d.data(), "RIFF", 4) || memcmp(d.data() + 8, "WAVE", 4)) return bad(TR(L"không phải RIFF/WAVE"));
    size_t off = 12;
    bool fmt_ok = false, data_ok = false;
    while (off + 8 <= d.size()) {
        std::uint32_t len = rd32(d, off + 4);
        if (off + 8 + static_cast<size_t>(len) > d.size()) return bad(TR(L"chunk vượt kích thước"));
        if (!memcmp(d.data() + off, "fmt ", 4)) {
            if (len < 16) return bad(TR(L"fmt ngắn"));
            std::uint16_t fmt = rd16(d, off + 8), ch = rd16(d, off + 10), bits = rd16(d, off + 22);
            std::uint32_t rate = rd32(d, off + 12);
            if (fmt != 1 || bits != 16) return bad(TR(L"không phải PCM16"));
            if (ch < 1 || ch > 2) return bad(TR(L"số kênh không hỗ trợ"));
            if (rate < 8000 || rate > 48000) return bad(TR(L"tần số mẫu không hỗ trợ"));
            fmt_ok = true;
        } else if (!memcmp(d.data() + off, "data", 4)) {
            data_ok = len > 0;
        }
        off += 8 + len + (len & 1);
    }
    if (!fmt_ok || !data_ok) return bad(TR(L"thiếu fmt hoặc data"));
    return true;
}

GatewayResult call_gateway(const SpeechConfig& cfg, const std::wstring& key, const std::wstring& text, const std::string& request_id,
                           DWORD connect_ms, DWORD total_ms) {
    GatewayResult res;
    URL_COMPONENTS uc{sizeof uc};
    wchar_t host[256] = {}, path[2048] = {};
    uc.lpszHostName = host;
    uc.dwHostNameLength = ARRAYSIZE(host);
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = ARRAYSIZE(path);
    if (!WinHttpCrackUrl(cfg.endpoint.c_str(), 0, 0, &uc)) {
        res.error = "BAD_ENDPOINT";
        return res;
    }
    const bool https = uc.nScheme == INTERNET_SCHEME_HTTPS;
    const std::wstring h = host;
    const bool local = h == L"localhost" || h == L"127.0.0.1" || h == L"::1";
    if (!https && !(cfg.allow_local_http && local)) {
        res.error = "BAD_ENDPOINT";  // HTTPS required; plain HTTP only for an explicitly allowed local gateway
        return res;
    }
    json::Object body;
    body.emplace_back("request_id", request_id);
    body.emplace_back("text", u8(text));
    body.emplace_back("language", "vi-VN");
    if (!cfg.voice_id.empty()) body.emplace_back("voice", u8(cfg.voice_id));
    body.emplace_back("speed", cfg.speed);
    body.emplace_back("format", "wav_pcm16");
    const std::string payload = json::dump(json::Value(body), -1);

    for (int attempt = 0; attempt < 2; ++attempt) {
        res.attempts = attempt + 1;
        res.error.clear();
        res.wav.clear();
        HINTERNET s = WinHttpOpen(L"BoGoTiengViet/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!s) s = WinHttpOpen(L"BoGoTiengViet/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!s) {
            res.error = "NETWORK_ERROR";
            return res;
        }
        WinHttpSetTimeouts(s, static_cast<int>(connect_ms), static_cast<int>(connect_ms), static_cast<int>(total_ms), static_cast<int>(total_ms));
        HINTERNET c = WinHttpConnect(s, host, uc.nPort, 0);
        HINTERNET r = c ? WinHttpOpenRequest(c, L"POST", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                             https ? WINHTTP_FLAG_SECURE : 0)
                        : nullptr;
        bool transient = false;
        // Hard deadline for the whole request: synchronous WinHTTP does not reliably honour
        // per-phase timeouts, so a watchdog closes the request handle (cancels the call).
        std::mutex wm;
        std::condition_variable wcv;
        bool finished = false, fired = false;
        std::thread watchdog;
        if (r) {
            DWORD rr = total_ms;
            WinHttpSetOption(r, WINHTTP_OPTION_RECEIVE_RESPONSE_TIMEOUT, &rr, sizeof rr);
            watchdog = std::thread([&] {
                std::unique_lock<std::mutex> lk(wm);
                if (!wcv.wait_for(lk, std::chrono::milliseconds(total_ms), [&] { return finished; })) {
                    fired = true;
                    WinHttpCloseHandle(r);
                }
            });
        }
        if (!r) {
            res.error = "NETWORK_ERROR";
        } else {
            std::wstring hdr = L"Content-Type: application/json\r\nAccept: audio/wav\r\n";
            if (!key.empty()) hdr += L"Authorization: Bearer " + key + L"\r\n";
            BOOL ok = WinHttpSendRequest(r, hdr.c_str(), static_cast<DWORD>(-1L), const_cast<char*>(payload.data()),
                                         static_cast<DWORD>(payload.size()), static_cast<DWORD>(payload.size()), 0);
            ok = ok && WinHttpReceiveResponse(r, nullptr);
            if (!ok) {
                DWORD e = GetLastError();
                res.error = e == ERROR_WINHTTP_TIMEOUT ? "NETWORK_TIMEOUT" : (e == ERROR_WINHTTP_SECURE_FAILURE ? "TLS_ERROR" : "NETWORK_ERROR");
                transient = e == ERROR_WINHTTP_TIMEOUT || e == ERROR_WINHTTP_CANNOT_CONNECT || e == ERROR_WINHTTP_CONNECTION_ERROR;
            } else {
                DWORD status = 0, sz = sizeof status;
                WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz,
                                    WINHTTP_NO_HEADER_INDEX);
                res.http_status = static_cast<int>(status);
                std::vector<BYTE> buf;
                for (;;) {
                    DWORD avail = 0;
                    if (!WinHttpQueryDataAvailable(r, &avail)) {
                        res.error = GetLastError() == ERROR_WINHTTP_TIMEOUT ? "NETWORK_TIMEOUT" : "NETWORK_ERROR";
                        transient = true;
                        break;
                    }
                    if (!avail) break;
                    if (buf.size() + avail > 10u * 1024 * 1024 + 1) {
                        res.error = "INVALID_AUDIO";
                        break;
                    }
                    size_t old = buf.size();
                    buf.resize(old + avail);
                    DWORD got = 0;
                    WinHttpReadData(r, buf.data() + old, avail, &got);
                    buf.resize(old + got);
                }
                if (res.error.empty()) {
                    if (status == 200) {
                        if (validate_wav_pcm16(buf)) res.wav = std::move(buf);
                        else res.error = "INVALID_AUDIO";  // e.g. an HTML error page with HTTP 200
                    } else if (status == 401 || status == 403) res.error = "UNAUTHORIZED";
                    else if (status == 429) res.error = "RATE_LIMITED";
                    else if (status == 503) { res.error = "VOICE_UNAVAILABLE"; transient = true; }
                    else { res.error = "HTTP_" + std::to_string(status); transient = status >= 500; }
                }
            }
        }
        if (watchdog.joinable()) {
            {
                std::lock_guard<std::mutex> g(wm);
                finished = true;
            }
            wcv.notify_all();
            watchdog.join();
        }
        if (fired) {
            res.error = "NETWORK_TIMEOUT";
            res.wav.clear();
            transient = true;
        } else if (r) {
            WinHttpCloseHandle(r);
        }
        if (c) WinHttpCloseHandle(c);
        WinHttpCloseHandle(s);
        if (res.error.empty() || !transient) break;  // retry at most once, same request_id, never on 401
    }
    return res;
}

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

bool save_secret(const std::wstring& file, const std::wstring& secret) {
    CreateDirectoryW(win::user_data_dir().c_str(), nullptr);
    CreateDirectoryW(secrets_dir().c_str(), nullptr);
    DATA_BLOB in{static_cast<DWORD>(secret.size() * sizeof(wchar_t)), reinterpret_cast<BYTE*>(const_cast<wchar_t*>(secret.data()))};
    DATA_BLOB out{};
    // Current-user scope (no CRYPTPROTECT_LOCAL_MACHINE).
    if (!CryptProtectData(&in, L"bgtv-speech", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return false;
    bool ok = win::write_file_atomic(secrets_dir() + L"\\" + file, std::string(reinterpret_cast<char*>(out.pbData), out.cbData));
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return ok;
}

bool load_secret(const std::wstring& file, std::wstring& secret) {
    std::string blob;
    if (file.empty() || !win::read_file_utf8(secrets_dir() + L"\\" + file, blob, 64 * 1024)) return false;
    DATA_BLOB in{static_cast<DWORD>(blob.size()), reinterpret_cast<BYTE*>(blob.data())};
    DATA_BLOB out{};
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return false;
    secret.assign(reinterpret_cast<wchar_t*>(out.pbData), out.cbData / sizeof(wchar_t));
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return true;
}

void delete_secret(const std::wstring& file) {
    if (!file.empty()) DeleteFileW((secrets_dir() + L"\\" + file).c_str());
}

// ---------------------------------------------------------------------------------------------
SpeechService::~SpeechService() { stop(); }

void SpeechService::start(Notify n) {
    notify_ = std::move(n);
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    nonce_ = std::to_string(GetCurrentProcessId()) + "-" + std::to_string(t.QuadPart & 0xFFFFFF);
    th_ = std::thread([this] { run(); });
}

void SpeechService::stop() {
    {
        std::lock_guard<std::mutex> g(m_);
        stop_ = true;
        q_.clear();
    }
    ++gen_;
    PlaySoundW(nullptr, nullptr, 0);
    cv_.notify_all();
    if (th_.joinable()) th_.join();
}

bool SpeechService::configured() const {
    if (cfg_.kind == "sapi") return true;  // availability of a Vietnamese voice is checked per use
    return !cfg_.endpoint.empty();
}

void SpeechService::configure(const SpeechConfig& cfg, const std::wstring& key) {
    cancel_all();
    std::lock_guard<std::mutex> g(m_);
    cfg_ = cfg;
    key_ = key;
    cache_.clear();
    cache_bytes_ = 0;
}

void SpeechService::cancel_all() {
    {
        std::lock_guard<std::mutex> g(m_);
        q_.clear();
    }
    ++gen_;  // late callbacks/audio of older generations are dropped
    PlaySoundW(nullptr, nullptr, 0);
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
    q_.push_back({id, text, 0});
    cv_.notify_one();
}

void SpeechService::speak_sample(const std::wstring& text) {
    std::lock_guard<std::mutex> g(m_);
    q_.clear();
    q_.push_back({0, text, 0});
    cv_.notify_one();
}

void SpeechService::test_connection() {
    std::lock_guard<std::mutex> g(m_);
    q_.push_back({0, TR(L"Xin chào. Đây là câu thử của Én Key, bộ gõ tiếng Việt."), 1});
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
        speak_now(j, g);
    }
    CoUninitialize();
}

bool SpeechService::play_wav(std::vector<BYTE> wav, std::uint64_t g) {
    if (g != gen_) return false;
    // Apply volume by scaling PCM16 samples of the data chunk (PlaySound has no volume control).
    int vol;
    {
        std::lock_guard<std::mutex> lk(m_);
        vol = cfg_.volume;
    }
    if (vol < 100) {
        size_t off = 12;
        while (off + 8 <= wav.size()) {
            std::uint32_t len = rd32(wav, off + 4);
            if (!memcmp(wav.data() + off, "data", 4)) {
                auto* s = reinterpret_cast<std::int16_t*>(wav.data() + off + 8);
                for (size_t i = 0; i < len / 2; ++i) s[i] = static_cast<std::int16_t>(s[i] * vol / 100);
                break;
            }
            off += 8 + len + (len & 1);
        }
    }
    if (notify_) notify_(SpeechState::Speaking, TR(L"Đang đọc"));
    BOOL ok = PlaySoundW(reinterpret_cast<LPCWSTR>(wav.data()), nullptr, SND_MEMORY | SND_SYNC | SND_NODEFAULT);
    return ok != FALSE;
}

bool SpeechService::speak_now(const Job& j, std::uint64_t g) {
    SpeechConfig cfg;
    std::wstring key;
    {
        std::lock_guard<std::mutex> lk(m_);
        cfg = cfg_;
        key = key_;
    }
    if (cfg.kind == "sapi") {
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
        if (notify_) notify_(SpeechState::Speaking, j.kind == 1 ? TR(L"Đang thử giọng SAPI") : TR(L"Đang đọc"));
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
    // HTTP gateway v1
    const std::wstring ck = cfg.endpoint + L"|" + cfg.voice_id + L"|" + std::to_wstring(static_cast<int>(cfg.speed * 100)) + L"|" + j.text;
    std::vector<BYTE> wav;
    {
        std::lock_guard<std::mutex> lk(m_);
        for (auto it = cache_.begin(); it != cache_.end(); ++it)
            if (it->first == ck) {
                wav = it->second;
                cache_.splice(cache_.begin(), cache_, it);
                break;
            }
    }
    if (wav.empty()) {
        const std::string rid = nonce_ + ":commit-" + std::to_string(j.id ? j.id : GetTickCount64());
        auto r = call_gateway(cfg, key, j.text, rid);
        if (g != gen_) return false;
        if (!r.error.empty()) {
            std::wstring msg = win::utf8_to_wide(r.error);
            if (r.error == "UNAUTHORIZED") msg += TR(L": khóa API không hợp lệ.");
            else if (r.error == "RATE_LIMITED") msg += TR(L": dịch vụ giới hạn tần suất.");
            else if (r.error == "NETWORK_TIMEOUT") msg += TR(L": quá thời gian chờ mạng.");
            else if (r.error == "INVALID_AUDIO") msg += TR(L": phản hồi không phải WAV PCM16 hợp lệ.");
            else if (r.error == "BAD_ENDPOINT") msg += TR(L": endpoint phải là https:// (hoặc http://localhost khi đã cho phép).");
            if (notify_) notify_(SpeechState::Error, msg);
            return false;
        }
        wav = std::move(r.wav);
        std::lock_guard<std::mutex> lk(m_);
        cache_.emplace_front(ck, wav);
        cache_bytes_ += wav.size();
        while (cache_bytes_ > 32u * 1024 * 1024 && !cache_.empty()) {
            cache_bytes_ -= cache_.back().second.size();
            cache_.pop_back();
        }
    }
    if (j.kind == 1) {
        if (notify_) notify_(SpeechState::Ready, TR(L"Kết nối thành công, nhận WAV hợp lệ."));
    }
    bool ok = play_wav(std::move(wav), g);
    if (notify_) notify_(SpeechState::Ready, TR(L"Sẵn sàng (gateway)"));
    return ok;
}

}  // namespace bgtv::app
