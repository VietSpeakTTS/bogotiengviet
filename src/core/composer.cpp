#include "bgtv/composer.hpp"

#include <algorithm>
#include <array>

namespace bgtv {
using text::Mod;

namespace {

// ---- Syllable data tables (rule_version 1). Sources: Vietnamese orthography; see docs/DECISIONS.md.
const std::array<const char*, 27> kOnsets = {"",  "b",  "c",  "ch", "d",  "\xC4\x91" /*đ*/, "g", "gh", "gi",
                                             "h", "k",  "kh", "l",  "m",  "n",  "ng", "ngh", "nh",
                                             "p", "ph", "qu", "r",  "s",  "t",  "th", "tr", "v"};
const char* const kOnsetX = "x";

// Nuclei with modifiers (toneless precomposed spelling).
const char* const kNuclei[] = {
    "a", "ă", "â", "e", "ê", "i", "o", "ô", "ơ", "u", "ư", "y",
    "ai", "ao", "au", "ay", "âu", "ây", "eo", "êu", "ia", "iê", "iu", "oa", "oă", "oe", "oi", "ôi", "ơi",
    "oo", "ua", "uâ", "uê", "ui", "uô", "uơ", "uy", "ưa", "ưi", "ươ", "ưu", "yê", "ya",
    "iêu", "oai", "oay", "oao", "oeo", "uây", "uôi", "ươi", "ươu", "uya", "uyê", "uyu", "yêu"};

const char* const kCodas[] = {"c", "ch", "m", "n", "ng", "nh", "p", "t"};
// Open nuclei: never followed by a final consonant (coín, aim, oin… cannot be Vietnamese).
const char* const kOpenNuclei[] = {"ai", "ao", "au", "ay", "âu", "ây", "eo", "êu", "ia", "iu", "oi", "ôi", "ơi", "ui", "ưi", "ưu", "ua", "ưa", "uơ",
                                   "ya", "iêu", "oai", "oay", "oao", "oeo", "uây", "uôi", "ươi", "ươu", "uya", "uyu", "yêu"};
// Base-letter sequences whose every spelling is open (used while marks may still be added).
const char* const kOpenBases[] = {"ai", "ao", "au", "ay", "eo", "eu", "ia", "iu", "oi", "ui", "uu", "ya",
                                  "ieu", "oai", "oay", "oao", "oeo", "uay", "uoi", "uou", "uya", "uyu", "yeu"};

struct NucleusKey {
    std::u32string bases;
    std::vector<Mod> mods;
};

const std::vector<NucleusKey>& nuclei() {
    static const std::vector<NucleusKey> v = [] {
        std::vector<NucleusKey> out;
        for (const char* n : kNuclei) {
            NucleusKey k;
            for (char32_t c : text::utf8_to_u32(n)) {
                auto d = text::decompose(c);
                k.bases.push_back(d.base);
                k.mods.push_back(d.mod);
            }
            out.push_back(std::move(k));
        }
        return out;
    }();
    return v;
}

std::u32string onset_string(const std::vector<Letter>& L, std::size_t end) {
    std::u32string s;
    for (std::size_t i = 0; i < end; ++i) s.push_back(L[i].ch == U'd' && L[i].mod == Mod::Stroke ? U'đ' : L[i].ch);
    return s;
}

bool onset_full(const std::u32string& s) {
    if (s == U"x") return true;
    for (const char* o : kOnsets)
        if (text::utf8_to_u32(o) == s) return true;
    return false;
}
bool onset_prefix(const std::u32string& s) {
    if (s.empty() || s == U"x") return true;
    for (const char* o : kOnsets) {
        auto u = text::utf8_to_u32(o);
        if (u.size() >= s.size() && u.compare(0, s.size(), s) == 0) return true;
    }
    return false;
}
bool coda_full(const std::u32string& s, bool allow_k) {
    if (s.empty()) return true;
    if (allow_k && s == U"k") return true;
    for (const char* c : kCodas)
        if (text::utf8_to_u32(c) == s) return true;
    return false;
}
bool coda_prefix(const std::u32string& s, bool allow_k) {
    if (s.empty()) return true;
    if (allow_k && s == U"k") return true;
    for (const char* c : kCodas) {
        auto u = text::utf8_to_u32(c);
        if (u.size() >= s.size() && u.compare(0, s.size(), s) == 0) return true;
    }
    return false;
}
bool in_list(const std::u32string& s, const char* const* list, std::size_t n) {
    for (std::size_t i = 0; i < n; ++i)
        if (text::utf8_to_u32(list[i]) == s) return true;
    return false;
}
// A typed nucleus is a prefix of a table nucleus when the bases match and every mark already
// typed matches too (an unmarked letter may still receive its mark later: "uo" -> "ươ").
bool nucleus_prefix_of(const NucleusKey& k, const std::u32string& nb, const std::vector<Mod>& nm) {
    if (k.bases.size() < nb.size() || k.bases.compare(0, nb.size(), nb) != 0) return false;
    for (std::size_t i = 0; i < nm.size(); ++i)
        if (nm[i] != Mod::None && nm[i] != k.mods[i]) return false;
    return true;
}
std::u32string nucleus_text(const std::u32string& nb, const std::vector<Mod>& nm) {
    std::u32string s;
    for (std::size_t i = 0; i < nb.size(); ++i) s.push_back(text::compose(nb[i], nm[i], 0, false));
    return s;
}
// Nuclei that only exist with a final consonant (ăn, ân, tiên, muôn, người, xoong…).
const char* const kNeedCoda[] = {"ă", "â", "iê", "yê", "uô", "ươ", "oă", "uâ", "uyê", "oo"};
// Final-consonant / nucleus spelling rules: "ng"/"c" never follow i/y (inh, ích), and "nh"/"ch"
// only follow a, ê, i, y (anh, ênh, inh, uynh, oanh, ách, ếch, ích).
bool coda_fits(const std::u32string& nb, const std::vector<Mod>& nm, const std::u32string& coda) {
    if (coda.empty() || nb.empty()) return true;
    const char32_t last = nb.back();
    const Mod lm = nm.back();
    if ((coda == U"ng" || coda == U"c") && (last == U'i' || last == U'y')) return false;
    if (coda == U"nh" || coda == U"ch")
        return (last == U'a' && lm == Mod::None) || (last == U'e' && lm == Mod::Hat) || last == U'i' || last == U'y';
    return true;
}
bool is_stop_coda(const std::u32string& s) { return s == U"c" || s == U"ch" || s == U"p" || s == U"t" || s == U"k"; }

bool is_vowel_letter(const Letter& l) { return l.alpha && text::is_vowel_base(l.ch); }
bool all_alpha(const std::vector<Letter>& L) {
    return std::all_of(L.begin(), L.end(), [](const Letter& l) { return l.alpha; });
}
bool has_vowel(const std::vector<Letter>& L) { return std::any_of(L.begin(), L.end(), is_vowel_letter); }

int telex_tone(char32_t kl) {
    switch (kl) {
        case U's': return 1;
        case U'f': return 2;
        case U'r': return 3;
        case U'x': return 4;
        case U'j': return 5;
        default: return -1;
    }
}
int viqr_tone(char32_t k) {
    switch (k) {
        case U'\'': return 1;
        case U'`': return 2;
        case U'?': return 3;
        case U'~': return 4;
        case U'.': return 5;
        default: return -1;
    }
}
bool is_viqr_symbol(char32_t k) { return viqr_tone(k) > 0 || k == U'^' || k == U'(' || k == U'+' || k == U'\\'; }

char32_t fold_key(char32_t k) { return text::ascii_lower(k); }

}  // namespace

const char* phase_name(Phase p) {
    switch (p) {
        case Phase::Empty: return "Empty";
        case Phase::Composing: return "Composing";
        case Phase::LiteralEscaped: return "LiteralEscaped";
        case Phase::LiteralOverflow: return "LiteralOverflow";
    }
    return "?";
}
const char* validity_name(Validity v) {
    switch (v) {
        case Validity::Valid: return "VALID";
        case Validity::ValidPrefix: return "VALID_PREFIX";
        case Validity::Invalid: return "INVALID";
        case Validity::Unknown: return "UNKNOWN";
    }
    return "?";
}

SyllableParts parse_syllable(const std::vector<Letter>& L) {
    SyllableParts p;
    std::size_t n = L.size(), i = 0;
    while (i < n && L[i].alpha && !is_vowel_letter(L[i])) ++i;
    if (i == 1 && L[0].ch == U'q' && i < n && L[i].alpha && L[i].ch == U'u') i = 2;
    else if (i == 1 && L[0].ch == U'g' && i + 1 < n && L[i].ch == U'i' && L[i].mod == Mod::None &&
             is_vowel_letter(L[i + 1]))
        i = 2;
    p.onset_end = i;
    std::size_t j = i;
    while (j < n && is_vowel_letter(L[j])) ++j;
    p.nucleus_end = j;
    return p;
}

bool valid_prefix(const std::vector<Letter>& L, bool allow_k) {
    if (!all_alpha(L)) return false;
    auto p = parse_syllable(L);
    auto onset = onset_string(L, p.onset_end);
    if (p.nucleus_end == p.onset_end) {
        // No nucleus yet: onset must be a prefix (rest would be consonants too).
        return p.onset_end == L.size() && onset_prefix(onset);
    }
    if (!onset_full(onset)) return false;
    std::u32string nb;
    std::vector<Mod> nm;
    for (std::size_t i = p.onset_end; i < p.nucleus_end; ++i) {
        nb.push_back(L[i].ch);
        nm.push_back(L[i].mod);
    }
    bool nuc_ok = false;
    for (const auto& k : nuclei())
        if (nucleus_prefix_of(k, nb, nm)) { nuc_ok = true; break; }
    if (!nuc_ok) return false;
    std::u32string coda;
    for (std::size_t i = p.nucleus_end; i < L.size(); ++i) {
        if (is_vowel_letter(L[i])) return false;
        coda.push_back(L[i].ch);
    }
    if (!coda.empty() && (in_list(nb, kOpenBases, std::size(kOpenBases)) || in_list(nucleus_text(nb, nm), kOpenNuclei, std::size(kOpenNuclei))))
        return false;  // an open nucleus never takes a final consonant
    if (!coda_prefix(coda, allow_k)) return false;
    if (coda.size() >= 2) return coda_fits(nb, nm, coda);  // "ing", "onh" can't continue
    return true;
}

Validity classify_syllable(const std::vector<Letter>& L, int tone, bool allow_k) {
    if (L.empty() || !all_alpha(L)) return Validity::Unknown;
    auto p = parse_syllable(L);
    auto onset = onset_string(L, p.onset_end);
    if (p.nucleus_end == p.onset_end) {
        if (p.onset_end == L.size() && onset_prefix(onset)) return Validity::ValidPrefix;
        return Validity::Invalid;
    }
    if (!onset_full(onset)) return Validity::Invalid;
    std::u32string nb;
    std::vector<Mod> nm;
    for (std::size_t i = p.onset_end; i < p.nucleus_end; ++i) {
        nb.push_back(L[i].ch);
        nm.push_back(L[i].mod);
    }
    bool exact = false, prefix = false;
    for (const auto& k : nuclei()) {
        if (k.bases == nb && k.mods == nm) exact = true;
        if (nucleus_prefix_of(k, nb, nm)) prefix = true;
    }
    if (!prefix) return Validity::Invalid;
    std::u32string coda;
    for (std::size_t i = p.nucleus_end; i < L.size(); ++i) {
        if (is_vowel_letter(L[i])) return Validity::Invalid;
        coda.push_back(L[i].ch);
    }
    if (!coda.empty() && (in_list(nb, kOpenBases, std::size(kOpenBases)) || in_list(nucleus_text(nb, nm), kOpenNuclei, std::size(kOpenNuclei))))
        return Validity::Invalid;
    if (!coda_full(coda, allow_k)) return coda_prefix(coda, allow_k) ? Validity::ValidPrefix : Validity::Invalid;
    if (!coda_fits(nb, nm, coda)) return Validity::Invalid;
    if (is_stop_coda(coda) && (tone == 2 || tone == 3 || tone == 4)) return Validity::Invalid;
    // "lă", "tiê", "muô" need a final consonant; a bare vowel cluster ("ươ", "iê", "â") typed alone is kept.
    if (exact && coda.empty() && p.onset_end > 0 && in_list(nucleus_text(nb, nm), kNeedCoda, std::size(kNeedCoda))) return Validity::ValidPrefix;
    return exact ? Validity::Valid : Validity::ValidPrefix;
}

int tone_target(const std::vector<Letter>& L, bool modern) {
    auto p = parse_syllable(L);
    std::size_t ns = p.onset_end, ne = p.nucleus_end;
    if (ns == ne) {
        // "qu" / "gi" without a further vowel: the u / i carries the tone.
        if (p.onset_end == 2 && (L[0].ch == U'q' || L[0].ch == U'g')) return 1;
        for (std::size_t i = 0; i < L.size(); ++i)
            if (is_vowel_letter(L[i])) return static_cast<int>(i);
        return -1;
    }
    int modded = -1;
    for (std::size_t i = ns; i < ne; ++i)
        if (L[i].mod == Mod::Hat || L[i].mod == Mod::Breve || L[i].mod == Mod::Horn) modded = static_cast<int>(i);
    if (modded >= 0) return modded;
    std::size_t n = ne - ns;
    if (n == 1) return static_cast<int>(ns);
    if (n >= 3) return static_cast<int>(ns + 1);
    bool has_coda = ne < L.size();
    if (has_coda) return static_cast<int>(ns + 1);
    char32_t a = L[ns].ch, b = L[ns + 1].ch;
    bool special = (a == U'o' && b == U'a') || (a == U'o' && b == U'e') || (a == U'u' && b == U'y');
    if (special) return static_cast<int>(modern ? ns + 1 : ns);
    return static_cast<int>(ns);
}

// ---------------------------------------------------------------------------------------------

void TokenComposer::reset() {
    seed_.clear();
    seed_phase_ = Phase::Composing;
    raw_.clear();
    state_ = State{};
}

void TokenComposer::seed(const std::u32string& t, Phase phase) {
    reset();
    seed_ = text::to_nfc_vietnamese(t);
    seed_phase_ = phase == Phase::Empty ? Phase::Composing : phase;
    state_ = replay();
}

bool TokenComposer::accepts_key(char32_t k) const {
    if (text::is_ascii_letter(k) || (k >= U'0' && k <= U'9')) return true;
    if (state_.escape_next) return true;
    if (state_.phase == Phase::LiteralEscaped && !empty() && opt_.method == Method::Viqr) return false;
    auto d = text::decompose(k);
    if (d.is_letter) return true;
    if (opt_.method == Method::Telex && opt_.bracket_shortcuts && (k == U'[' || k == U']')) return true;
    if (opt_.method == Method::Viqr && is_viqr_symbol(k)) return k == U'\\' || !empty();
    return false;
}

TokenComposer::KeyResult TokenComposer::push(char32_t key) {
    // Bounded token: beyond the limits, keep what is shown and continue literally.
    if (raw_.size() >= kMaxRawEvents || state_.rendered.size() >= kMaxGraphemes * 4) {
        seed_ = state_.rendered;
        seed_phase_ = Phase::LiteralOverflow;
        raw_.clear();
    }
    raw_.push_back(key);
    State st = replay();
    if (st.last_result == KeyResult::Rejected) {
        raw_.pop_back();
        return KeyResult::Rejected;
    }
    state_ = std::move(st);
    return state_.last_result;
}

bool TokenComposer::backspace() {
    std::u32string r = state_.rendered;
    std::u32string next;
    if (state_.escape_next) {
        next = r.substr(0, r.size() - 1);
    } else {
        if (r.empty()) return false;
        next = r.substr(0, text::last_grapheme_start(r));
    }
    Phase keep = (state_.phase == Phase::LiteralEscaped || state_.phase == Phase::LiteralOverflow) ? state_.phase
                                                                                                    : Phase::Composing;
    if (next.empty()) {
        reset();
        return true;
    }
    seed_ = text::to_nfc_vietnamese(next);
    seed_phase_ = keep;
    raw_.clear();
    state_ = replay();
    return true;
}

void TokenComposer::init_from_seed(State& st) const {
    if (seed_phase_ == Phase::LiteralEscaped || seed_phase_ == Phase::LiteralOverflow) {
        st.phase = seed_phase_;
        st.literal = seed_;
        return;
    }
    for (char32_t c : seed_) {
        auto d = text::decompose(c);
        if (d.is_letter) {
            st.letters.push_back(Letter{d.base, d.upper, d.mod, true, false});
            if (d.tone && st.tone == 0) st.tone = d.tone;
        } else {
            st.letters.push_back(Letter{c, false, Mod::None, false, false});
        }
    }
}

TokenComposer::State TokenComposer::replay() const {
    State st;
    init_from_seed(st);
    for (std::size_t i = 0; i < raw_.size(); ++i) {
        char32_t k = raw_[i];
        if (st.phase == Phase::LiteralEscaped || st.phase == Phase::LiteralOverflow) {
            st.literal.push_back(k);
            st.last_result = KeyResult::Appended;
            continue;
        }
        if (opt_.method != Method::Viqr && opt_.repeated_escape && st.last_key != 0 && fold_key(k) == st.last_key) {
            st.phase = Phase::LiteralEscaped;
            st.literal = seed_ + raw_.substr(0, i);
            st.last_key = 0;
            st.last_result = KeyResult::Transformed;
            continue;
        }
        KeyResult r = apply(st, k, i);
        if (r == KeyResult::Rejected) {
            st.last_result = r;
            return st;
        }
        st.last_result = r;
        if (r == KeyResult::Transformed) {
            st.any_transform = true;
            if (opt_.method != Method::Viqr) st.last_key = fold_key(k);
        } else if (opt_.method != Method::Viqr) {
            st.last_key = 0;
        }
        // Live restore: once the structure is impossible for Vietnamese (no further key can fix it),
        // show exactly what was typed and keep the rest of the token literal: dơnl -> downl.
        // ALL-CAPS tokens without a tone may be abbreviations (HĐND, BCHTƯ, ÔTC): the decision is
        // left to the word boundary, where the engine keeps or restores them.
        bool caps_pending = false;
        if (opt_.caps_abbreviations && st.tone == 0 && seed_.empty() && i >= 1) {
            caps_pending = true;
            for (std::size_t q = 0; q <= i; ++q)
                if (raw_[q] < U'A' || raw_[q] > U'Z') caps_pending = false;
        }
        if (opt_.restore_invalid_live && opt_.spelling_check && opt_.method != Method::Viqr && st.any_transform &&
            st.phase == Phase::Composing && !caps_pending &&
            !st.escape_next && all_alpha(st.letters) && !valid_prefix(st.letters, opt_.allow_final_k)) {
            st.phase = Phase::LiteralEscaped;
            st.literal = seed_ + raw_.substr(0, i + 1);
            st.last_key = 0;
            st.last_result = KeyResult::Transformed;
        }
    }
    st.rendered = render(st);
    // Right after a rebase the displayed text is exactly the seed: Backspace never moves the
    // marks of the remaining characters. Tone placement is recomputed once new keys arrive.
    if (raw_.empty() && st.phase == Phase::Composing && !st.escape_next) st.rendered = seed_;
    // Acronym protection: >= 2 ASCII letters, all alphabetic characters uppercase -> raw.
    if (opt_.protect_uppercase && st.phase == Phase::Composing) {
        std::u32string full = seed_ + raw_;
        int ascii_letters = 0;
        bool all_upper = true;
        for (char32_t c : full) {
            auto d = text::decompose(c);
            if (text::is_ascii_letter(c)) ++ascii_letters;
            if (d.is_letter && !d.upper) all_upper = false;
        }
        if (ascii_letters >= 2 && all_upper) {
            st.rendered = full;
            st.any_transform = false;
            st.letters.clear();
            for (char32_t c : full) st.letters.push_back(Letter{c, false, Mod::None, false, true});
            st.tone = 0;
        }
    }
    return st;
}

TokenComposer::KeyResult TokenComposer::apply(State& st, char32_t key, std::size_t raw_index) const {
    switch (opt_.method) {
        case Method::Telex:
        case Method::SimpleTelex: return apply_telex(st, key, raw_index);
        case Method::Vni: return apply_vni(st, key);
        case Method::Viqr: return apply_viqr(st, key);
    }
    return KeyResult::Rejected;
}

namespace {
bool gate(const std::vector<Letter>& L, const ComposerOptions& o) {
    if (!all_alpha(L)) return false;
    return !o.spelling_check || valid_prefix(L, o.allow_final_k);
}
void push_letter(std::vector<Letter>& L, char32_t key, bool locked = false) {
    if (text::is_ascii_letter(key)) {
        L.push_back(Letter{text::ascii_lower(key), key >= U'A' && key <= U'Z', Mod::None, true, locked});
        return;
    }
    auto d = text::decompose(key);
    if (d.is_letter && !locked) {
        // Pre-composed letters from another layout are kept as-is (literal, not transformable).
        L.push_back(Letter{key, false, Mod::None, false, true});
        return;
    }
    L.push_back(Letter{key, false, Mod::None, false, true});
}
// Returns indices to horn/breve for Telex 'w'.
std::vector<std::size_t> telex_w_targets(const std::vector<Letter>& L, bool free_order) {
    auto p = parse_syllable(L);
    std::size_t ns = p.onset_end, ne = p.nucleus_end;
    std::vector<std::size_t> out;
    if (ns == ne) return out;
    if (!free_order && ne < L.size()) return out;
    for (std::size_t k = ns; k + 1 < ne; ++k) {
        if (L[k].ch == U'u' && L[k + 1].ch == U'o' && L[k + 1].mod != Mod::Hat &&
            !(L[k].mod == Mod::Horn && L[k + 1].mod == Mod::Horn)) {
            out = {k, k + 1};
            return out;
        }
    }
    if (ne - ns >= 2 && L[ns].ch == U'u' && L[ns + 1].ch == U'u' && L[ns].mod == Mod::None) return {ns};
    if (ne - ns == 2 && L[ns].ch == U'u' && L[ns + 1].ch == U'a' && L[ns].mod == Mod::None &&
        L[ns + 1].mod == Mod::None)
        return {ns};
    for (std::size_t k = ne; k-- > ns;) {
        const Letter& c = L[k];
        if (c.locked) continue;
        if (c.ch == U'a' && (c.mod == Mod::None || c.mod == Mod::Hat)) return {k};
        if (c.ch == U'o' && (c.mod == Mod::None || c.mod == Mod::Hat)) return {k};
        if (c.ch == U'u' && c.mod == Mod::None) return {k};
    }
    return out;
}
Mod w_mod_for(char32_t base) { return base == U'a' ? Mod::Breve : Mod::Horn; }
}  // namespace

TokenComposer::KeyResult TokenComposer::apply_telex(State& st, char32_t key, std::size_t raw_index) const {
    auto& L = st.letters;
    const bool simple = opt_.method == Method::SimpleTelex;
    if (!text::is_ascii_letter(key)) {
        if (!simple && opt_.bracket_shortcuts && (key == U'[' || key == U']')) {
            L.push_back(Letter{key == U'[' ? U'u' : U'o', false, Mod::Horn, true, false});
            return KeyResult::Transformed;
        }
        if (key >= U'0' && key <= U'9') {
            push_letter(L, key);
            return KeyResult::Appended;
        }
        if (text::decompose(key).is_letter) {
            push_letter(L, key);
            return KeyResult::Appended;
        }
        return KeyResult::Rejected;
    }
    const char32_t kl = text::ascii_lower(key);
    const bool key_upper = key != kl;

    // Quick Telex: only the first pair of the token.
    if (!simple && opt_.quick_telex && seed_.empty() && raw_index == 1 && L.size() == 1 && L[0].alpha &&
        L[0].mod == Mod::None && L[0].ch == kl) {
        char32_t second = 0;
        switch (kl) {
            case U'c': second = U'h'; break;
            case U'g': second = U'i'; break;
            case U'k': second = U'h'; break;
            case U'n': second = U'g'; break;
            case U'q': second = U'u'; break;
            case U'p': second = U'h'; break;
            case U't': second = U'h'; break;
            default: break;
        }
        if (second) {
            bool u1 = L[0].upper;
            L[0].upper = u1 || key_upper;
            L.push_back(Letter{second, u1 && key_upper, Mod::None, true, false});
            return KeyResult::Transformed;
        }
    }

    const int tone = telex_tone(kl);
    if (tone > 0 && has_vowel(L) && gate(L, opt_)) {
        st.tone = tone;
        return KeyResult::Transformed;
    }
    if (kl == U'z' && st.tone != 0 && all_alpha(L)) {
        st.tone = 0;
        return KeyResult::Transformed;
    }
    if ((kl == U'a' || kl == U'e' || kl == U'o') && !L.empty()) {
        Letter& last = L.back();
        bool ok_mod = last.mod == Mod::None || (kl == U'a' && last.mod == Mod::Breve) ||
                      (kl == U'o' && last.mod == Mod::Horn);
        if (last.alpha && !last.locked && last.ch == kl && ok_mod && gate(L, opt_)) {
            last.mod = Mod::Hat;
            return KeyResult::Transformed;
        }
    }
    if (kl == U'w') {
        if (simple) {
            if (!L.empty()) {
                Letter& last = L.back();
                bool ok = last.alpha && !last.locked &&
                          ((last.ch == U'a' && (last.mod == Mod::None || last.mod == Mod::Hat)) ||
                           (last.ch == U'o' && (last.mod == Mod::None || last.mod == Mod::Hat)) ||
                           (last.ch == U'u' && last.mod == Mod::None));
                if (ok && gate(L, opt_)) {
                    last.mod = w_mod_for(last.ch);
                    return KeyResult::Transformed;
                }
            }
        } else {
            if (gate(L, opt_)) {
                auto targets = telex_w_targets(L, opt_.free_mark_order);
                if (!targets.empty()) {
                    for (auto t : targets) L[t].mod = w_mod_for(L[t].ch);
                    return KeyResult::Transformed;
                }
            }
            if (opt_.standalone_w_to_u && L.empty()) {
                L.push_back(Letter{U'u', key_upper, Mod::Horn, true, false});
                return KeyResult::Transformed;
            }
        }
    }
    if (kl == U'd' && !L.empty() && L[0].alpha && !L[0].locked && L[0].ch == U'd' && L[0].mod == Mod::None) {
        bool adjacent = L.size() == 1;
        if (adjacent || (!simple && opt_.free_mark_order && gate(L, opt_) && has_vowel(L))) {
            L[0].mod = Mod::Stroke;
            return KeyResult::Transformed;
        }
    }
    // ALL-CAPS abbreviation that is not a Vietnamese syllable (HĐND, UBĐ, BCHTƯ, CĐSP): marks apply to
    // the letter just typed — DD -> Đ, AA/EE/OO -> Â/Ê/Ô, UW/OW/AW -> Ư/Ơ/Ă; the same key once more
    // cancels (DDD -> DD). Tone keys stay letters. The boundary decides whether it is kept.
    if (!simple && opt_.caps_abbreviations && seed_.empty() && st.tone == 0 && key_upper && !L.empty() && !gate(L, opt_)) {
        bool caps = true;
        for (std::size_t k2 = 0; k2 < raw_index && k2 < raw_.size(); ++k2) caps = caps && raw_[k2] >= U'A' && raw_[k2] <= U'Z';
        Letter& last = L.back();
        if (caps && last.alpha && !last.locked) {
            Mod want = Mod::None;
            if (kl == U'd' && last.ch == U'd') want = Mod::Stroke;
            else if ((kl == U'a' || kl == U'e' || kl == U'o') && last.ch == kl) want = Mod::Hat;
            else if (kl == U'w' && (last.ch == U'u' || last.ch == U'o' || last.ch == U'a')) want = w_mod_for(last.ch);
            if (want != Mod::None) {
                if (last.mod == Mod::None) {
                    last.mod = want;
                    return KeyResult::Transformed;
                }
                if (last.mod == want) {  // repeated: cancel and keep the key as a literal letter
                    last.mod = Mod::None;
                    last.locked = true;
                    push_letter(L, key, true);
                    return KeyResult::Transformed;
                }
            }
        }
    }
    push_letter(L, key);
    return KeyResult::Appended;
}

TokenComposer::KeyResult TokenComposer::apply_vni(State& st, char32_t key) const {
    auto& L = st.letters;
    if (key >= U'0' && key <= U'9') {
        const int d = static_cast<int>(key - U'0');
        auto p = parse_syllable(L);
        const bool ok = gate(L, opt_);
        if (d >= 1 && d <= 5 && has_vowel(L) && ok) {
            st.tone = d;
            return KeyResult::Transformed;
        }
        if (d == 0 && st.tone != 0 && all_alpha(L)) {
            st.tone = 0;
            return KeyResult::Transformed;
        }
        if (ok && p.nucleus_end > p.onset_end) {
            for (std::size_t k = p.nucleus_end; k-- > p.onset_end;) {
                Letter& c = L[k];
                if (c.locked) continue;
                if (d == 6 && ((c.ch == U'a' && (c.mod == Mod::None || c.mod == Mod::Breve)) ||
                               (c.ch == U'e' && c.mod == Mod::None) ||
                               (c.ch == U'o' && (c.mod == Mod::None || c.mod == Mod::Horn)))) {
                    c.mod = Mod::Hat;
                    return KeyResult::Transformed;
                }
                if (d == 7 && ((c.ch == U'o' && (c.mod == Mod::None || c.mod == Mod::Hat)) ||
                               (c.ch == U'u' && c.mod == Mod::None))) {
                    c.mod = Mod::Horn;
                    return KeyResult::Transformed;
                }
                if (d == 8 && c.ch == U'a' && (c.mod == Mod::None || c.mod == Mod::Hat)) {
                    c.mod = Mod::Breve;
                    return KeyResult::Transformed;
                }
            }
        }
        if (d == 9 && !L.empty() && L[0].alpha && L[0].ch == U'd' && L[0].mod == Mod::None && !L[0].locked &&
            (L.size() == 1 || ok)) {
            L[0].mod = Mod::Stroke;
            return KeyResult::Transformed;
        }
        push_letter(L, key);
        return KeyResult::Appended;
    }
    if (text::is_ascii_letter(key) || text::decompose(key).is_letter) {
        push_letter(L, key);
        return KeyResult::Appended;
    }
    return KeyResult::Rejected;
}

TokenComposer::KeyResult TokenComposer::apply_viqr(State& st, char32_t key) const {
    auto& L = st.letters;
    if (st.escape_next) {
        st.escape_next = false;
        st.last_key = 0;
        if (text::is_ascii_letter(key)) {
            push_letter(L, key, true);
            return KeyResult::Appended;
        }
        L.push_back(Letter{key, false, Mod::None, false, true});
        if (viqr_tone(key) > 0 && key != U'\'' && key != U'`' && key != U'~') {
            // An escaped punctuation mark is real punctuation: the rest of the token is literal.
            st.literal = render(st);
            st.phase = Phase::LiteralEscaped;
        }
        return KeyResult::Appended;
    }
    if (key == U'\\') {
        st.escape_next = true;
        st.last_key = 0;
        return KeyResult::Appended;
    }
    const bool symbol = viqr_tone(key) > 0 || key == U'^' || key == U'(' || key == U'+';
    if (symbol && st.last_key == key) {
        // Product rule: repeating the mark right after it applied inserts it literally.
        st.literal = render(st);
        st.literal.push_back(key);
        st.phase = Phase::LiteralEscaped;
        st.last_key = 0;
        return KeyResult::Appended;
    }
    const int tone = viqr_tone(key);
    if (tone > 0) {
        if (has_vowel(L) && gate(L, opt_)) {
            st.tone = tone;
            st.last_key = key;
            return KeyResult::Transformed;
        }
        return KeyResult::Rejected;
    }
    if (key == U'0' && st.tone != 0) {
        st.tone = 0;
        st.last_key = key;
        return KeyResult::Transformed;
    }
    if (key == U'^' || key == U'(' || key == U'+') {
        if (!L.empty() && gate(L, opt_)) {
            Letter& c = L.back();
            bool ok = false;
            if (key == U'^' && ((c.ch == U'a' && c.mod != Mod::Hat) || (c.ch == U'e' && c.mod == Mod::None) ||
                                (c.ch == U'o' && c.mod != Mod::Hat))) {
                c.mod = Mod::Hat;
                ok = true;
            } else if (key == U'(' && c.ch == U'a' && c.mod != Mod::Breve) {
                c.mod = Mod::Breve;
                ok = true;
            } else if (key == U'+' && ((c.ch == U'o' && c.mod != Mod::Horn) || (c.ch == U'u' && c.mod == Mod::None))) {
                c.mod = Mod::Horn;
                ok = true;
            }
            if (ok && !c.locked && c.alpha) {
                st.last_key = key;
                return KeyResult::Transformed;
            }
        }
        return KeyResult::Rejected;
    }
    if (text::is_ascii_letter(key)) {
        const char32_t kl = text::ascii_lower(key);
        if (kl == U'd' && st.last_key == U'd') {
            push_letter(L, key, true);
            st.last_key = 0;
            return KeyResult::Appended;
        }
        if (kl == U'd' && L.size() == 1 && L[0].alpha && !L[0].locked && L[0].ch == U'd' && L[0].mod == Mod::None) {
            L[0].mod = Mod::Stroke;
            st.last_key = U'd';
            return KeyResult::Transformed;
        }
        push_letter(L, key);
        st.last_key = 0;
        return KeyResult::Appended;
    }
    if ((key >= U'0' && key <= U'9') || text::decompose(key).is_letter) {
        push_letter(L, key);
        st.last_key = 0;
        return KeyResult::Appended;
    }
    return KeyResult::Rejected;
}

std::u32string TokenComposer::render(const State& st) const {
    if (st.phase == Phase::LiteralEscaped || st.phase == Phase::LiteralOverflow) return st.literal;
    std::u32string out;
    const int tgt = st.tone ? tone_target(st.letters, opt_.modern_tone) : -1;
    for (std::size_t i = 0; i < st.letters.size(); ++i) {
        const Letter& l = st.letters[i];
        if (!l.alpha) {
            out.push_back(l.ch);
            continue;
        }
        char32_t c = text::compose(l.ch, l.mod, static_cast<int>(i) == tgt ? st.tone : 0, l.upper);
        if (c == 0) c = text::compose(l.ch, l.mod, 0, l.upper);
        if (c == 0) c = l.upper ? text::ascii_upper(l.ch) : l.ch;
        out.push_back(c);
    }
    if (st.escape_next) out.push_back(U'\\');
    return out;
}

Validity TokenComposer::validate() const {
    if (empty() || state_.phase != Phase::Composing) return Validity::Unknown;
    return classify_syllable(state_.letters, state_.tone, opt_.allow_final_k);
}

std::vector<TeacherChip> TokenComposer::teacher(bool w_as_u) const {
    std::vector<TeacherChip> out;
    if (empty() || state_.phase != Phase::Composing || state_.letters.empty()) {
        if (empty() && w_as_u && opt_.method == Method::Telex)
            out.push_back({U"ư", U"ư = w", U"w", U"Gõ w để được ư"});
        return out;
    }
    const Letter& last = state_.letters.back();
    if (!last.alpha || last.locked) return out;
    const Method m = opt_.method;
    auto shown = [&](Mod mod, int tone) { return text::compose(last.ch, mod, tone, last.upper); };
    const char32_t cur = shown(last.mod, 0) ? shown(last.mod, 0) : last.ch;
    auto chip = [&](char32_t glyph, const std::u32string& keys, const std::u32string& what) {
        TeacherChip c;
        c.glyph = std::u32string(1, glyph);
        c.formula = c.glyph + U" = " + std::u32string(1, cur) + U" + " + keys;
        c.remaining_keys = keys;
        c.explanation = U"Đã có " + std::u32string(1, cur) + U", gõ thêm " + keys + U" để " + what;
        out.push_back(std::move(c));
    };
    const bool telex = m == Method::Telex || m == Method::SimpleTelex;
    const std::u32string k_hat_a = telex ? U"a" : (m == Method::Vni ? U"6" : U"^");
    const std::u32string k_hat_e = telex ? U"e" : (m == Method::Vni ? U"6" : U"^");
    const std::u32string k_hat_o = telex ? U"o" : (m == Method::Vni ? U"6" : U"^");
    const std::u32string k_horn = telex ? U"w" : (m == Method::Vni ? U"7" : U"+");
    const std::u32string k_breve = telex ? U"w" : (m == Method::Vni ? U"8" : U"(");
    const std::u32string k_stroke = m == Method::Vni ? U"9" : U"d";
    if (last.mod == Mod::None && state_.tone == 0) {
        switch (last.ch) {
            case U'o':
                chip(shown(Mod::Horn, 0), k_horn, U"thành " + std::u32string(1, shown(Mod::Horn, 0)));
                chip(shown(Mod::Hat, 0), k_hat_o, U"thành " + std::u32string(1, shown(Mod::Hat, 0)));
                break;
            case U'a':
                chip(shown(Mod::Breve, 0), k_breve, U"thành " + std::u32string(1, shown(Mod::Breve, 0)));
                chip(shown(Mod::Hat, 0), k_hat_a, U"thành " + std::u32string(1, shown(Mod::Hat, 0)));
                break;
            case U'e':
                chip(shown(Mod::Hat, 0), k_hat_e, U"thành " + std::u32string(1, shown(Mod::Hat, 0)));
                break;
            case U'u':
                chip(shown(Mod::Horn, 0), k_horn, U"thành " + std::u32string(1, shown(Mod::Horn, 0)));
                break;
            case U'd':
                if (state_.letters.size() == 1)
                    chip(last.upper ? U'Đ' : U'đ', k_stroke, last.upper ? U"thành Đ" : U"thành đ");
                return out;
            default: break;
        }
    }
    // Tone chips for every vowel (a ă â e ê i o ô ơ u ư y), in the order à ả ã á ạ
    // (huyền, hỏi, ngã, sắc, nặng) — product decision requested by the user, 2026-11-28.
    if (text::is_vowel_base(last.ch) && state_.tone == 0) {
        static const int kOrder[] = {2, 3, 4, 1, 5};
        static const char32_t* const kTelexTone[] = {U"", U"s", U"f", U"r", U"x", U"j"};
        static const char32_t* const kVniTone[] = {U"", U"1", U"2", U"3", U"4", U"5"};
        static const char32_t* const kViqrTone[] = {U"", U"'", U"`", U"?", U"~", U"."};
        static const char32_t* const kToneName[] = {U"", U"sắc", U"huyền", U"hỏi", U"ngã", U"nặng"};
        for (int t : kOrder) {
            const char32_t* k = telex ? kTelexTone[t] : (m == Method::Vni ? kVniTone[t] : kViqrTone[t]);
            if (char32_t g = shown(last.mod, t)) chip(g, k, std::u32string(U"thêm dấu ") + kToneName[t]);
        }
    }
    return out;
}

}  // namespace bgtv
