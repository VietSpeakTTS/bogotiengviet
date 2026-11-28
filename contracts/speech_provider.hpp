#pragma once
// API contract only: speech is outside input hooks and outside TSF DLLs.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace bgtv {
struct SpeechRequest {
    std::uint64_t commit_id = 0; // unique job id allocated by the broker, not per-TIP event id
    std::string text_utf8_nfc; // valid UTF-8, 1..4096 Unicode code points, reject embedded NUL
    std::string locale = "vi-VN";
    std::string voice_id;
    float speed = 1.0f; // finite, 0.5..2.0
    unsigned volume = 100; // 0..100; playback setting, not sent as part of the gateway contract
};
struct VoiceInfo { std::string id, name, locale; };
enum class SpeechStatus { Idle, Queued, Synthesizing, Playing, Done, Cancelled, Error };
struct SpeechResult {
    std::uint64_t commit_id = 0;
    SpeechStatus status = SpeechStatus::Error;
    std::string error_code; // stable non-secret error, e.g. NETWORK_TIMEOUT, VOICE_UNAVAILABLE
};
class ISpeechProvider {
public:
    // Exactly one terminal callback per enqueue: Done, Cancelled, or Error.
    // Callback runs on a worker, never while holding the provider queue mutex.
    // Marshal UI updates to the UI thread; callbacks must not throw.
    using Completion = std::function<void(SpeechResult)>;
    virtual ~ISpeechProvider() = default;
    virtual std::vector<VoiceInfo> enumerate_voices() = 0; // worker only
    // Nonblocking, bounded queue; reject/expire overflow with a terminal result.
    // Never invoke completion inline before enqueue returns. The broker deduplicates
    // commit ids and adds a per-launch nonce to HTTP request_id; retry preserves it.
    virtual void enqueue(SpeechRequest request, Completion completion) = 0;
    // Includes active synthesis/playback. Callback completion may follow cancellation;
    // generation checks prevent late audio from playing. Destructor joins workers and
    // guarantees no callbacks after it returns. No detached callbacks capturing UI raw pointers.
    virtual void cancel_all() noexcept = 0;
};
} // namespace bgtv
