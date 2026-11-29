#pragma once
// Text-to-speech subsystem: bounded queue over the Windows SAPI voices installed on this machine.
// Offline only: no network, no credentials. Runs entirely on its own worker; never touches the key path.
#include <windows.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace bgtv::app {

struct SpeechConfig {
    std::wstring voice_id;  // SAPI token id; empty = first Vietnamese voice
    double speed = 1.0;
    int volume = 100;
};

enum class SpeechState { NotConfigured, Ready, Speaking, Error };

std::vector<std::pair<std::wstring, std::wstring>> list_vietnamese_sapi_voices();  // (token id, name)

class SpeechService {
public:
    using Notify = std::function<void(SpeechState, const std::wstring& message)>;
    ~SpeechService();
    void start(Notify notify);  // notify is called on the worker; caller marshals to UI
    void configure(const SpeechConfig& cfg);
    // Confirmed commit only. Dedupe by commit id; queue max 12, drops the oldest pending.
    void enqueue(std::uint64_t commit_id, const std::wstring& text);
    void speak_sample(const std::wstring& text);
    void cancel_all();
    void stop();
    std::uint64_t dropped() const { return dropped_; }
    std::uint64_t spoken() const { return spoken_; }  // jobs taken off the queue (tests)

private:
    struct Job {
        std::uint64_t id;
        std::wstring text;
    };
    void run();
    bool speak_now(const Job& j, std::uint64_t gen);
    std::mutex m_;
    std::condition_variable cv_;
    std::deque<Job> q_;
    std::thread th_;
    bool stop_ = false;
    SpeechConfig cfg_;
    Notify notify_;
    std::atomic<std::uint64_t> gen_{1};
    std::atomic<std::uint64_t> dropped_{0};
    std::atomic<std::uint64_t> spoken_{0};
    std::set<std::uint64_t> seen_;
    std::deque<std::uint64_t> seen_order_;
};

}  // namespace bgtv::app
