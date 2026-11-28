#pragma once
// Token-level composer: deterministic replay of the raw keys of the current append run
// on top of a semantic seed. No platform, storage or network dependencies.
#include <cstdint>
#include <string>
#include <vector>

#include "bgtv/vn_text.hpp"

namespace bgtv {

enum class Method { Telex, Vni, SimpleTelex, Viqr };
enum class Phase { Empty, Composing, LiteralEscaped, LiteralOverflow };
enum class Validity { Valid, ValidPrefix, Invalid, Unknown };

const char* phase_name(Phase p);
const char* validity_name(Validity v);

struct ComposerOptions {
    Method method = Method::Telex;
    bool modern_tone = false;          // false: hòa/thúy, true: hoà/thuý
    bool spelling_check = true;
    bool free_mark_order = true;
    bool repeated_escape = true;
    bool standalone_w_to_u = false;    // Telex only
    bool bracket_shortcuts = false;    // Telex only
    bool quick_telex = false;          // Telex only
    bool protect_uppercase = false;    // acronym protection (API, HTTP)
    bool allow_final_k = false;
    // As soon as a transformed token can no longer become a Vietnamese syllable, show the raw keys
    // (user request 2026-11-28; was: only at commit). Requires spelling_check.
    bool restore_invalid_live = false;
    // ALL-CAPS short tokens with marks but no tone are abbreviations (HDDND -> HĐND): not restored live.
    bool caps_abbreviations = false;
};

struct Letter {
    char32_t ch = 0;  // lowercase ASCII base for letters, otherwise the literal scalar
    bool upper = false;
    text::Mod mod = text::Mod::None;
    bool alpha = false;
    bool locked = false;  // VIQR backslash-escaped letter: never transformed
};

struct TeacherChip {
    std::u32string glyph;
    std::u32string formula;
    std::u32string remaining_keys;
    std::u32string explanation;
};

struct SyllableParts {
    std::size_t onset_end = 0;
    std::size_t nucleus_end = 0;
};

// Exposed for tests and the validator.
SyllableParts parse_syllable(const std::vector<Letter>& letters);
Validity classify_syllable(const std::vector<Letter>& letters, int tone, bool allow_final_k);
bool valid_prefix(const std::vector<Letter>& letters, bool allow_final_k);
int tone_target(const std::vector<Letter>& letters, bool modern);

class TokenComposer {
public:
    enum class KeyResult { Transformed, Appended, Rejected };

    static constexpr std::size_t kMaxRawEvents = 256;
    static constexpr std::size_t kMaxGraphemes = 64;

    void set_options(const ComposerOptions& o) { opt_ = o; }
    const ComposerOptions& options() const { return opt_; }

    void reset();
    // Semantic seed: displayed text established before the current raw run.
    void seed(const std::u32string& text, Phase phase = Phase::Composing);
    // Whether this scalar is consumed by the composer as a key of the current method
    // (letters, digits and method-specific symbols). Others are boundaries.
    bool accepts_key(char32_t key) const;
    KeyResult push(char32_t key);
    // Deletes the last displayed grapheme and rebases. Returns false if nothing to delete.
    bool backspace();

    bool empty() const { return seed_.empty() && raw_.empty(); }
    std::u32string rendered() const { return state_.rendered; }
    Phase phase() const { return empty() ? Phase::Empty : state_.phase; }
    bool any_transform() const { return state_.any_transform; }
    bool escape_next() const { return state_.escape_next; }
    // Raw alias candidate for macro lookup: seed text + raw keys of the current run.
    std::u32string raw_text() const { return seed_ + raw_; }
    Validity validate() const;
    std::vector<TeacherChip> teacher(bool w_as_u) const;

private:
    struct State {
        std::vector<Letter> letters;
        int tone = 0;
        Phase phase = Phase::Composing;
        std::u32string literal;
        char32_t last_key = 0;  // folded key of the last successful transform
        bool any_transform = false;
        bool escape_next = false;
        std::u32string rendered;
        KeyResult last_result = KeyResult::Appended;
    };

    State replay() const;
    void init_from_seed(State& st) const;
    KeyResult apply(State& st, char32_t key, std::size_t raw_index) const;
    KeyResult apply_telex(State& st, char32_t key, std::size_t raw_index) const;
    KeyResult apply_vni(State& st, char32_t key) const;
    KeyResult apply_viqr(State& st, char32_t key) const;
    std::u32string render(const State& st) const;

    ComposerOptions opt_;
    std::u32string seed_;
    Phase seed_phase_ = Phase::Composing;
    std::u32string raw_;
    State state_;
};

}  // namespace bgtv
