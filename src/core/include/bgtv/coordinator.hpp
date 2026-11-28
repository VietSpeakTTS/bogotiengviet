#pragma once
// InputCoordinator: one owner (TSF, Hook, Floating or None) per focus context.
// Pure logic so it can be tested without Windows. Thread-safety is the caller's concern
// (each adapter calls it from its own key path with a short critical section).
#include <cstdint>
#include <mutex>

namespace bgtv {

enum class AdapterId { None, Tsf, Hook, Floating };

class InputCoordinator {
public:
    // Claim the lease for a focus context. A new owner invalidates the previous one by
    // bumping the lease generation, so the old owner's session must reset.
    std::uint64_t claim(std::uint64_t context_id, AdapterId owner) {
        std::lock_guard<std::mutex> g(m_);
        if (context_id_ != context_id || owner_ != owner) {
            context_id_ = context_id;
            owner_ = owner;
            ++generation_;
        }
        return generation_;
    }
    void release(std::uint64_t context_id, AdapterId owner) {
        std::lock_guard<std::mutex> g(m_);
        if (context_id_ == context_id && owner_ == owner) {
            owner_ = AdapterId::None;
            ++generation_;
        }
    }
    // A key observed by `observer` may only reach an engine if observer owns the context.
    bool should_handle(std::uint64_t context_id, AdapterId observer) const {
        std::lock_guard<std::mutex> g(m_);
        return owner_ != AdapterId::None && context_id_ == context_id && owner_ == observer;
    }
    AdapterId owner() const {
        std::lock_guard<std::mutex> g(m_);
        return owner_;
    }
    std::uint64_t generation() const {
        std::lock_guard<std::mutex> g(m_);
        return generation_;
    }

private:
    mutable std::mutex m_;
    std::uint64_t context_id_ = 0;
    AdapterId owner_ = AdapterId::None;
    std::uint64_t generation_ = 1;
};

}  // namespace bgtv
