#pragma once
// API contract only. Definitions and Windows adapters are to be implemented by Claude Code.
// No HWND, SQLite, network, COM pointer, or platform allocation crosses this interface.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bgtv {
enum class InputMethod { Telex, Vni, SimpleTelex, Viqr };
enum class TonePlacement { Traditional, Modern };
enum class EventKind { Text, Backspace, DeleteForward, Boundary, Navigation,
                       SelectionChanged, FocusLost, CompositionLost, Paste, ToggleMode };
enum class BoundaryKind { None, Space, Enter, Tab, Punctuation };
enum class Disposition { PassThrough, Consume, CancelAndPassThrough };
enum class EditKind { None, ReplaceOwnedRange, CommitOwnedRange, ReleaseOwnedRange };
// Applied means a successful TSF edit under a valid lock, or equivalent verified
// adapter readback. A successful SendInput call alone is SubmittedUnverified.
// StateOnly resolves a reset/bypass/options transition with no claimed text write.
enum class ApplyStatus { Applied, StateOnly, RejectedStaleContext,
                         SubmittedUnverified, Failed };
enum class Synchronization { None, VerifiedOwnedRange, UnverifiedShadow };

struct EngineOptions {
    InputMethod method = InputMethod::Telex;
    TonePlacement tone_placement = TonePlacement::Traditional;
    bool vietnamese_enabled = true;
    bool repeated_modifier_escape = true;
    bool spell_filter = true;
    bool free_typing = true;
    bool teacher_enabled = true;
    bool macro_enabled = true;
    bool macro_with_digits = false;
    bool macro_in_english = false;
    bool w_as_u = false;
    bool bracket_shortcuts = false;
    bool quick_telex = false;
    bool auto_capitalize = false;
};

// These identifiers are opaque; adapter owns the actual TSF range and context lifetime.
struct ContextStamp {
    std::uint64_t focus_epoch = 0;
    std::uint64_t range_id = 0;
    std::uint64_t document_revision = 0;
    std::uint64_t config_generation = 0;
    bool selection_collapsed = true;
    bool at_owned_range_end = true;
    bool sensitive_field = false;
    bool can_verify_owned_range = false;
};

struct InputEvent {
    std::uint64_t event_id = 0;
    EventKind kind = EventKind::Text;
    std::u32string text;
    BoundaryKind boundary = BoundaryKind::None;
    bool ctrl = false;
    bool alt = false;
    bool shift = false;
    bool win = false;
    bool own_injected_event = false;
    ContextStamp context;
};

struct Suggestion {
    // UI actions must carry the enclosing EditPlan::plan_id and context stamp.
    // Never apply a click to a newer token by reusing only this label/result.
    std::u32string result;
    std::u32string full_formula;
    std::u32string keys_to_press_now;
};

struct CommitCandidate {
    std::uint64_t event_id = 0;
    std::u32string final_text; // after macro, tone placement, normalization and case policy
    BoundaryKind boundary = BoundaryKind::None;
    bool macro_expanded = false;
    bool speech_requested = false;
};

struct EditPlan {
    std::uint64_t plan_id = 0;
    ContextStamp expected;
    Disposition disposition = Disposition::PassThrough;
    EditKind edit = EditKind::None;
    std::u32string expected_owned_text;
    std::u32string replacement_nfc;
    bool adapter_inserts_boundary = false; // must never both insert and pass the same Space
    std::vector<Suggestion> suggestions;
    std::optional<CommitCandidate> commit;
};

struct ApplyReceipt {
    std::uint64_t plan_id = 0;
    // Adapter checks EditPlan::expected BEFORE writing; observed is POST-operation.
    // Its document_revision may legitimately advance after a successful write.
    ContextStamp observed;
    ApplyStatus status = ApplyStatus::Failed;
};

struct ResolveResult {
    bool accepted = false; // false for unknown, duplicate, superseded, or stale plan ids
    Synchronization synchronization = Synchronization::None;
    // Present at most once, and only after an accepted Applied receipt. Consumers
    // enqueue speech from this field, never from EditPlan::commit directly.
    std::optional<CommitCandidate> confirmed_commit;
};

// Immutable snapshot; implementation indexes entries in RAM. No SQL in lookup.
struct MacroValue {
    std::u32string expansion;
    bool adapt_case = false;
};
class IMacroSnapshot {
public:
    virtual ~IMacroSnapshot() = default;
    virtual std::optional<MacroValue> lookup(const std::u32string& raw_alias,
                                            BoundaryKind boundary) const = 0;
};

class IInputEngine {
public:
    virtual ~IInputEngine() = default;
    // One thread-affine engine per input session. Exactly one unresolved plan at a
    // time; caller serializes events. Preparation may stage a candidate but must
    // not advance confirmed document state. Never overwrite an unresolved plan.
    virtual EditPlan prepare(const InputEvent& event, const IMacroSnapshot& macros) = 0;
    // Applied advances confirmed state only if plan identity and context ownership
    // still match. StateOnly applies local invalidation/reset without pretending a
    // pass-through key changed the document; it never emits confirmed_commit.
    // SubmittedUnverified may advance a compatibility shadow token (including a
    // forwarded physical key), but must not label its document range as verified,
    // reopen prior words, or emit confirmed_commit. New focus/selection discards it.
    // Failed/stale edits invalidate ownership; do not blindly roll back host text.
    // Unknown/duplicate receipts are ignored and cannot clear a newer pending plan.
    virtual ResolveResult resolve(const ApplyReceipt& receipt) = 0;
    // Invalidate pending proposals; never reuse IDs so that a late receipt can match a new plan.
    virtual void reset() noexcept = 0;
    virtual void set_options(const EngineOptions& options) = 0; // token boundary, no pending plan
};
} // namespace bgtv
