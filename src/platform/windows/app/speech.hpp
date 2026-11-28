#pragma once
// Text-to-speech subsystem: bounded queue, SAPI + HTTP gateway v1 providers, WAV validation,
// DPAPI-protected credentials. Runs entirely on its own worker; never touches the key path.
#include <windows.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <list>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace bgtv::app {

struct SpeechConfig {
    std::string kind = "sapi";  // sapi | http_gateway_v1
    std::wstring endpoint;      // full URL for the gateway
    std::wstring voice_id;
    double speed = 1.0;
    int volume = 100;
    bool allow_local_http = false;
};

enum class SpeechState { NotConfigured, Ready, Speaking, Error };

struct GatewayResult {
    std::string error;  // empty = ok; NETWORK_TIMEOUT, UNAUTHORIZED, RATE_LIMITED, INVALID_AUDIO, VOICE_UNAVAILABLE, BAD_ENDPOINT, HTTP_<n>
    std::vector<BYTE> wav;
    int http_status = 0;
    int attempts = 0;
};

// Exposed for tests.
bool validate_wav_pcm16(const std::vector<BYTE>& data, std::wstring* why = nullptr);
GatewayResult call_gateway(const SpeechConfig& cfg, const std::wstring& key, const std::wstring& text, const std::string& request_id,
                           DWORD connect_ms = 3000, DWORD total_ms = 10000);
std::vector<std::pair<std::wstring, std::wstring>> list_vietnamese_sapi_voices();  // (token id, name)

bool save_secret(const std::wstring& file, const std::wstring& secret);
bool load_secret(const std::wstring& file, std::wstring& secret);
void delete_secret(const std::wstring& file);

class SpeechService {
public:
    using Notify = std::function<void(SpeechState, const std::wstring& message)>;
    ~SpeechService();
    void start(Notify notify);  // notify is called on the worker; caller marshals to UI
    void configure(const SpeechConfig& cfg, const std::wstring& key);
    // Confirmed commit only. Dedupe by commit id; queue max 12, drops the oldest pending.
    void enqueue(std::uint64_t commit_id, const std::wstring& text);
    void speak_sample(const std::wstring& text);
    void test_connection();
    void cancel_all();
    void stop();
    std::uint64_t dropped() const { return dropped_; }
    bool configured() const;

private:
    struct Job {
        std::uint64_t id;
        std::wstring text;
        int kind;  // 0 speak, 1 test
    };
    void run();
    bool speak_now(const Job& j, std::uint64_t gen);
    bool play_wav(std::vector<BYTE> wav, std::uint64_t gen);
    std::mutex m_;
    std::condition_variable cv_;
    std::deque<Job> q_;
    std::thread th_;
    bool stop_ = false;
    SpeechConfig cfg_;
    std::wstring key_;
    Notify notify_;
    std::atomic<std::uint64_t> gen_{1};
    std::atomic<std::uint64_t> dropped_{0};
    std::set<std::uint64_t> seen_;
    std::deque<std::uint64_t> seen_order_;
    std::string nonce_;
    // RAM cache (<= 32 MiB) keyed by provider+voice+speed+text.
    std::list<std::pair<std::wstring, std::vector<BYTE>>> cache_;
    size_t cache_bytes_ = 0;
};

}  // namespace bgtv::app
