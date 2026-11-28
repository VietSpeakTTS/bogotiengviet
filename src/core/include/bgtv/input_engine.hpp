#pragma once
// Production surface of contracts/input_engine.hpp. Extensions over the handoff header are
// listed in docs/DECISIONS.md (D-ENG-*). No HWND, SQLite, network or COM crosses this interface.
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "bgtv/composer.hpp"

namespace bgtv {
using InputMethod = Method;
enum class TonePlacement { Traditional, Modern };
enum class EventKind { Text, Backspace, DeleteForward, Boundary, Navigation, SelectionChanged, FocusLost,
                       CompositionLost, Paste, ToggleMode, ExternalEdit, ReopenOwnedRange };
enum class BoundaryKind { None, Space, Enter, Tab, Punctuation };
enum class Disposition { PassThrough, Consume, CancelAndPassThrough };
enum class EditKind { None, ReplaceOwnedRange, CommitOwnedRange, ReleaseOwnedRange };
enum class ApplyStatus { Applied, StateOnly, RejectedStaleContext, SubmittedUnverified, Failed };
enum class Synchronization { None, VerifiedOwnedRange, UnverifiedShadow };
enum class MacroCasePolicy { PreserveValue, SmartCase };

struct EngineOptions {
    InputMethod method = InputMethod::Telex;
    TonePlacement tone_placement = TonePlacement::Traditional;
    bool vietnamese_enabled = true;
    bool repeated_modifier_escape = true;
    bool spell_filter = true;             // spelling_check
    bool restore_invalid_on_commit = true;
    bool free_typing = true;              // free_mark_order
    bool teacher_enabled = true;
    bool macro_enabled = true;
    bool macro_with_digits = false;
    bool macro_in_english = false;        // macro_when_vietnamese_off
    MacroCasePolicy macro_case_policy = MacroCasePolicy::PreserveValue;
    bool macro_trigger_space = true;
    bool macro_trigger_enter = false;
    bool macro_trigger_tab = false;
    bool macro_trigger_punctuation = false;
    bool undo_macro = false;
    bool w_as_u = false;                  // standalone_w_to_u
    bool bracket_shortcuts = false;
    bool quick_telex = false;
    bool auto_capitalize = false;
    bool preserve_uppercase = true;       // always honoured by the composer
    bool protect_uppercase_tokens = false;
    bool allow_final_k = false;
    bool caps_abbreviations = true;       // HDDND -> HĐND, UBDD -> UBĐ, BCHTUW -> BCHTƯ
    bool speech_enabled = false;
    bool reopen_previous_owned_token = false;
};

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
    std::u32string result;
    std::u32string full_formula;
    std::u32string keys_to_press_now;
    std::u32string explanation;
};

struct CommitCandidate {
    std::uint64_t event_id = 0;
    std::u32string final_text;   // committed token text (no boundary)
    std::u32string speech_text;  // text the speech subsystem may read; empty = none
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
    bool adapter_inserts_boundary = false;
    bool targets_last_commit = false;  // undo-macro: replace the last verified committed range
    std::vector<Suggestion> suggestions;
    std::optional<CommitCandidate> commit;
};

struct ApplyReceipt {
    std::uint64_t plan_id = 0;
    ContextStamp observed;
    ApplyStatus status = ApplyStatus::Failed;
};

struct ResolveResult {
    bool accepted = false;
    Synchronization synchronization = Synchronization::None;
    std::optional<CommitCandidate> confirmed_commit;
};

// ---- Macros ---------------------------------------------------------------------------------
enum TriggerBits : unsigned { kTrigSpace = 1, kTrigEnter = 2, kTrigTab = 4, kTrigPunct = 8 };
unsigned trigger_bit(BoundaryKind b);

struct MacroValue {
    std::u32string expansion;
    bool adapt_case = false;
};

struct MacroEntry {
    std::u32string alias;
    std::u32string expansion;
    std::string app_id;  // empty = global; otherwise lowercase exe name / path / package family
    bool enabled = true;
    bool case_sensitive = false;
    bool adapt_case = false;
    unsigned trigger_mask = kTrigSpace;
};

class IMacroSnapshot {
public:
    virtual ~IMacroSnapshot() = default;
    virtual std::optional<MacroValue> lookup(const std::u32string& raw_alias, BoundaryKind boundary) const = 0;
};

// Immutable, built once and shared. Lookups are O(alias length) hashing; no SQL.
class MacroTable {
public:
    struct Hit {
        const MacroEntry* entry = nullptr;
    };
    MacroTable() = default;
    explicit MacroTable(std::vector<MacroEntry> entries, std::uint64_t generation = 0);
    const MacroEntry* find(const std::u32string& alias, const std::string& app_id) const;
    std::uint64_t generation() const { return generation_; }
    std::size_t size() const { return entries_.size(); }
    const std::vector<MacroEntry>& entries() const { return entries_; }

private:
    std::vector<MacroEntry> entries_;
    std::unordered_map<std::u32string, std::size_t> global_;
    std::unordered_map<std::string, std::unordered_map<std::u32string, std::size_t>> scoped_;
    std::uint64_t generation_ = 0;
};

// Per-context view: app scope first, then global. Trigger policy is applied by the engine.
class ScopedMacros final : public IMacroSnapshot {
public:
    ScopedMacros(std::shared_ptr<const MacroTable> t, std::string app_id, const EngineOptions* opt)
        : table_(std::move(t)), app_(std::move(app_id)), opt_(opt) {}
    std::optional<MacroValue> lookup(const std::u32string& raw_alias, BoundaryKind boundary) const override;
    const MacroTable* table() const { return table_.get(); }

private:
    std::shared_ptr<const MacroTable> table_;
    std::string app_;
    const EngineOptions* opt_;
};

class EmptyMacros final : public IMacroSnapshot {
public:
    std::optional<MacroValue> lookup(const std::u32string&, BoundaryKind) const override { return std::nullopt; }
};

// ---- Engine ---------------------------------------------------------------------------------
class IInputEngine {
public:
    virtual ~IInputEngine() = default;
    virtual EditPlan prepare(const InputEvent& event, const IMacroSnapshot& macros) = 0;
    virtual ResolveResult resolve(const ApplyReceipt& receipt) = 0;
    virtual void reset() noexcept = 0;
    virtual void set_options(const EngineOptions& options) = 0;
};

enum class SentenceStart { Unknown, Yes, No };

class InputEngine final : public IInputEngine {
public:
    InputEngine();
    EditPlan prepare(const InputEvent& event, const IMacroSnapshot& macros) override;
    ResolveResult resolve(const ApplyReceipt& receipt) override;
    void reset() noexcept override;
    void set_options(const EngineOptions& options) override;
    const EngineOptions& options() const { return opt_; }

    // Introspection used by adapters, UI and tests.
    std::u32string active_text() const { return tok_.rendered(); }
    Phase phase() const { return tok_.phase(); }
    bool has_pending_plan() const { return pending_.has_value(); }
    bool suppress_expansion_once() const { return suppress_once_; }
    bool escape_next() const { return tok_.escape_next(); }
    bool english_context() const { return en_ctx_; }
    // Adapter saw a caret move / shortcut the engine is not told about (arrows, Home/End, Ctrl+…).
    void end_english_context() { en_ctx_ = false; }
    std::vector<Suggestion> suggestions() const;
    // Adapter knowledge about the document position (owned test box: Yes; unknown app: Unknown).
    void set_sentence_start(SentenceStart s) { sentence_ = s; }
    // Adapter verified the exact range [text] ending at the caret; reopen it as semantic seed.
    // Returns false if the option forbids it (unless force, used for owned test editors).
    bool reopen_owned(const std::u32string& text, bool force = false);
    std::uint64_t engine_invocations() const { return invocations_; }

private:
    struct Snapshot {
        TokenComposer tok;
        bool suppress_once = false;
        std::u32string pending_speech;
        bool after_terminal = false;
        SentenceStart sentence = SentenceStart::Unknown;
        bool en_ctx = false;  // the current sentence is clearly English (set at word boundaries)
        struct LastCommit {
            bool valid = false;
            bool macro = false;
            std::u32string replaced_with;  // expansion + boundary
            std::u32string raw_alias;
        } last_commit;
    };
    struct Pending {
        std::uint64_t plan_id = 0;
        Snapshot next;
        std::optional<CommitCandidate> commit;
        EditKind edit = EditKind::None;
    };

    Snapshot capture() const;
    void restore(Snapshot&& s);
    EditPlan make_plan(const InputEvent& ev, Disposition d, EditKind k);
    std::u32string finalize_token(Snapshot& s, BoundaryKind b, const IMacroSnapshot& macros, bool& macro_hit,
                                  bool& used_tok) const;
    ComposerOptions composer_options() const;
    void apply_options_now();

    EngineOptions opt_;
    TokenComposer tok_;
    bool suppress_once_ = false;
    std::u32string pending_speech_;
    bool after_terminal_ = false;
    SentenceStart sentence_ = SentenceStart::Unknown;
    bool en_ctx_ = false;
    Snapshot::LastCommit last_commit_;
    std::optional<Pending> pending_;
    std::uint64_t next_plan_id_ = 1;
    std::uint64_t next_commit_id_ = 1;
    std::uint64_t invocations_ = 0;
    bool shadow_ = false;
};

bool is_boundary_punctuation(char32_t c);

}  // namespace bgtv
