#include <algorithm>

#include "bgtv/input_engine.hpp"
#include "bgtv/lexicon.hpp"

namespace bgtv {

unsigned trigger_bit(BoundaryKind b) {
    switch (b) {
        case BoundaryKind::Space: return kTrigSpace;
        case BoundaryKind::Enter: return kTrigEnter;
        case BoundaryKind::Tab: return kTrigTab;
        case BoundaryKind::Punctuation: return kTrigPunct;
        default: return 0;
    }
}

bool is_boundary_punctuation(char32_t c) {
    if (c < 0x20 || c == 0x7F) return false;
    if (text::is_ascii_letter(c) || (c >= U'0' && c <= U'9')) return false;
    if (text::decompose(c).is_letter) return false;
    return true;
}

// ---- MacroTable -----------------------------------------------------------------------------
MacroTable::MacroTable(std::vector<MacroEntry> entries, std::uint64_t generation)
    : entries_(std::move(entries)), generation_(generation) {
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        const auto& e = entries_[i];
        auto key = text::alias_key(e.alias);
        if (e.app_id.empty()) {
            global_.emplace(key, i);
        } else {
            std::string app = e.app_id;
            std::transform(app.begin(), app.end(), app.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            scoped_[app].emplace(key, i);
        }
    }
}

const MacroEntry* MacroTable::find(const std::u32string& alias, const std::string& app_id) const {
    auto key = text::alias_key(alias);
    if (!app_id.empty()) {
        std::string app = app_id;
        std::transform(app.begin(), app.end(), app.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        auto s = scoped_.find(app);
        if (s != scoped_.end()) {
            auto it = s->second.find(key);
            if (it != s->second.end()) return &entries_[it->second];
        }
    }
    auto it = global_.find(key);
    return it == global_.end() ? nullptr : &entries_[it->second];
}

std::optional<MacroValue> ScopedMacros::lookup(const std::u32string& raw, BoundaryKind b) const {
    if (!table_ || !opt_ || raw.empty()) return std::nullopt;
    const MacroEntry* e = table_->find(raw, app_);
    if (!e || !e->enabled) return std::nullopt;
    bool cfg = false;
    switch (b) {
        case BoundaryKind::Space: cfg = opt_->macro_trigger_space; break;
        case BoundaryKind::Enter: cfg = opt_->macro_trigger_enter; break;
        case BoundaryKind::Tab: cfg = opt_->macro_trigger_tab; break;
        case BoundaryKind::Punctuation: cfg = opt_->macro_trigger_punctuation; break;
        default: return std::nullopt;
    }
    if (!cfg && !(b != BoundaryKind::Space && (e->trigger_mask & trigger_bit(b)))) return std::nullopt;
    const bool has_digit = std::any_of(e->alias.begin(), e->alias.end(), [](char32_t c) { return c >= U'0' && c <= U'9'; });
    if (has_digit && !opt_->macro_with_digits) return std::nullopt;
    if (e->case_sensitive && text::to_nfc_vietnamese(e->alias) != text::to_nfc_vietnamese(raw)) return std::nullopt;
    return MacroValue{e->expansion, e->adapt_case};
}

// ---- InputEngine ----------------------------------------------------------------------------
InputEngine::InputEngine() { apply_options_now(); }

ComposerOptions InputEngine::composer_options() const {
    ComposerOptions c;
    c.method = opt_.method;
    c.modern_tone = opt_.tone_placement == TonePlacement::Modern;
    c.spelling_check = opt_.spell_filter;
    c.free_mark_order = opt_.free_typing;
    c.repeated_escape = opt_.repeated_modifier_escape;
    const bool full_telex = opt_.method == Method::Telex;
    c.standalone_w_to_u = full_telex && opt_.w_as_u;
    c.bracket_shortcuts = full_telex && opt_.bracket_shortcuts;
    c.quick_telex = full_telex && opt_.quick_telex;
    c.protect_uppercase = opt_.protect_uppercase_tokens;
    c.allow_final_k = opt_.allow_final_k;
    c.restore_invalid_live = opt_.restore_invalid_on_commit && opt_.spell_filter;
    c.caps_abbreviations = opt_.caps_abbreviations && full_telex;
    return c;
}

void InputEngine::apply_options_now() { tok_.set_options(composer_options()); }

void InputEngine::set_options(const EngineOptions& o) {
    // Options change only at a token boundary. Adapters send ToggleMode first so the
    // displayed token is released; here we make sure no stale token survives.
    opt_ = o;
    pending_.reset();
    tok_.reset();
    apply_options_now();
    suppress_once_ = false;
}

void InputEngine::reset() noexcept {
    pending_.reset();
    tok_.reset();
    suppress_once_ = false;
    pending_speech_.clear();
    after_terminal_ = false;
    sentence_ = SentenceStart::Unknown;
    en_ctx_ = false;
    last_commit_ = {};
    shadow_ = false;
}

InputEngine::Snapshot InputEngine::capture() const {
    Snapshot s;
    s.tok = tok_;
    s.suppress_once = suppress_once_;
    s.pending_speech = pending_speech_;
    s.after_terminal = after_terminal_;
    s.sentence = sentence_;
    s.en_ctx = en_ctx_;
    s.last_commit = last_commit_;
    return s;
}

void InputEngine::restore(Snapshot&& s) {
    tok_ = std::move(s.tok);
    suppress_once_ = s.suppress_once;
    pending_speech_ = std::move(s.pending_speech);
    after_terminal_ = s.after_terminal;
    sentence_ = s.sentence;
    en_ctx_ = s.en_ctx;
    last_commit_ = std::move(s.last_commit);
}

bool InputEngine::reopen_owned(const std::u32string& t, bool force) {
    if (!force && (!opt_.reopen_previous_owned_token || shadow_)) return false;
    pending_.reset();
    tok_.seed(t);
    suppress_once_ = false;
    last_commit_ = {};
    return true;
}

std::vector<Suggestion> InputEngine::suggestions() const {
    std::vector<Suggestion> out;
    if (!opt_.teacher_enabled || !opt_.vietnamese_enabled) return out;
    for (auto& c : tok_.teacher(opt_.w_as_u && opt_.method == Method::Telex))
        out.push_back(Suggestion{c.glyph, c.formula, c.remaining_keys, c.explanation});
    return out;
}

namespace {
std::u32string smart_case(const std::u32string& typed, const std::u32string& exp) {
    int letters = 0;
    bool all_upper = true;
    bool first_upper = false;
    bool first_seen = false;
    for (char32_t c : typed) {
        auto d = text::decompose(c);
        if (!d.is_letter) continue;
        ++letters;
        if (!first_seen) {
            first_seen = true;
            first_upper = d.upper;
        }
        if (!d.upper) all_upper = false;
    }
    if (letters >= 2 && all_upper) return text::to_upper(exp);
    if (first_upper) {
        std::u32string r = exp;
        for (auto& c : r) {
            if (text::decompose(c).is_letter) {
                c = text::to_upper(c);
                break;
            }
        }
        return r;
    }
    return exp;
}
std::u32string capitalize_first(std::u32string s) {
    for (auto& c : s) {
        if (text::decompose(c).is_letter) {
            c = text::to_upper(c);
            break;
        }
    }
    return s;
}
char32_t boundary_char(BoundaryKind b, const std::u32string& t) {
    switch (b) {
        case BoundaryKind::Space: return U' ';
        case BoundaryKind::Enter: return U'\n';
        case BoundaryKind::Tab: return U'\t';
        case BoundaryKind::Punctuation: return t.empty() ? 0 : t[0];
        default: return 0;
    }
}
bool is_terminal(char32_t c) { return c == U'.' || c == U'!' || c == U'?'; }
}  // namespace

std::u32string InputEngine::finalize_token(Snapshot& s, BoundaryKind b, const IMacroSnapshot& macros, bool& macro_hit,
                                           bool& /*used_tok*/) const {
    macro_hit = false;
    const std::u32string raw = s.tok.raw_text();
    const std::u32string shown = s.tok.rendered();
    std::u32string final_text = shown;
    const bool macro_allowed = opt_.macro_enabled && (opt_.vietnamese_enabled || opt_.macro_in_english);
    if (macro_allowed && !s.suppress_once) {
        auto v = macros.lookup(raw, b);
        if (!v && shown != raw) v = macros.lookup(shown, b);
        if (v) {
            std::u32string exp = text::to_nfc_vietnamese(v->expansion);
            if (opt_.macro_case_policy == MacroCasePolicy::SmartCase || v->adapt_case) exp = smart_case(raw, exp);
            final_text = exp;
            macro_hit = true;
        }
    }
    if (!macro_hit && opt_.vietnamese_enabled && opt_.restore_invalid_on_commit && opt_.spell_filter &&
        s.tok.phase() == Phase::Composing && s.tok.any_transform()) {
        const Validity v = s.tok.validate();
        // At a word boundary an incomplete syllable is as wrong as an invalid one ("úe", "ẻu", "lă"),
        // except a lone vowel letter typed on purpose (â, ă, ê, ô, ơ, ư) or consonants only (đ).
        bool incomplete = false;
        if (v == Validity::ValidPrefix) {
            std::size_t letters = 0, vowels = 0;
            for (char32_t c : shown) {
                const auto d = text::decompose(c);
                if (!d.is_letter && !text::is_ascii_letter(c)) continue;
                ++letters;
                if (text::is_vowel_base(d.is_letter ? d.base : text::ascii_lower(c))) ++vowels;
            }
            incomplete = vowels > 0 && letters > 1;
        }
        // Vietnamese ALL-CAPS abbreviation (HĐND, UBĐ, BCHTƯ, ÔTC): short, at most one vowel, marks the
        // user typed (AA EE OO AW OW UW DD) but no tone, and not an English word (ADD, SCHOOL stay English).
        bool abbrev = false;
        if (opt_.caps_abbreviations && (v == Validity::Invalid || incomplete) && raw.size() >= 2 && raw.size() <= 8 && shown != raw) {
            abbrev = true;
            for (char32_t c : raw) abbrev = abbrev && c >= U'A' && c <= U'Z';
            std::size_t vowels = 0;
            for (char32_t c : shown) {
                const auto d = text::decompose(c);
                if (d.tone) abbrev = false;
                if (d.is_letter && text::is_vowel_base(d.base)) ++vowels;
            }
            abbrev = abbrev && vowels <= 1 && !lex::is_english_word(raw);
        }
        if ((v == Validity::Invalid || incomplete) && !abbrev) final_text = raw;
    }
    // Doubled Telex TONE key inside a word (office, current, tariff, possess): the second key
    // cancelled the tone and swallowed a letter. When more letters follow the pair, the user was
    // typing a foreign word, not escaping: commit the keys as typed. A trailing pair (mixx -> mix)
    // and doubled MARK keys (gooogle -> google, DDDR) stay escapes. No dictionary involved.
    if (!macro_hit && opt_.vietnamese_enabled && opt_.restore_invalid_on_commit && opt_.spell_filter &&
        (opt_.method == InputMethod::Telex || opt_.method == InputMethod::SimpleTelex) && s.tok.phase() == Phase::LiteralEscaped &&
        raw.size() > shown.size()) {
        bool ascii = true;
        for (char32_t c : raw) ascii = ascii && text::is_ascii_letter(c);
        bool mid_pair = false;
        for (std::size_t i = 0; ascii && i + 2 < raw.size(); ++i) {
            const char32_t k1 = text::ascii_lower(raw[i]), k2 = text::ascii_lower(raw[i + 1]);
            if (k1 == k2 && (k1 == U's' || k1 == U'f' || k1 == U'r' || k1 == U'x' || k1 == U'j')) mid_pair = true;
        }
        if (ascii && mid_pair) final_text = raw;
    }
    // Small English dictionary (consulted only here, at the word boundary). A transformed token
    // whose keys spell a common English word is committed as typed when its Vietnamese form is not
    // a common syllable (more -> mỏe, post -> pót). Short words (his/hí, car/cả) and common
    // syllables (there/thể) stay Vietnamese unless the sentence is already English.
    if (!macro_hit && opt_.vietnamese_enabled && opt_.restore_invalid_on_commit && opt_.spell_filter && final_text != raw &&
        s.tok.phase() == Phase::Composing && lex::is_english_word(raw)) {  // an escape (off -> of) is always honoured
        const bool protected_vn = raw.size() <= 3 || lex::is_common_vietnamese(final_text);
        if (!protected_vn || s.en_ctx) final_text = raw;
    }
    if (opt_.auto_capitalize && s.sentence == SentenceStart::Yes) final_text = capitalize_first(final_text);
    return text::to_nfc_vietnamese(final_text);
}

EditPlan InputEngine::make_plan(const InputEvent& ev, Disposition d, EditKind k) {
    EditPlan p;
    p.plan_id = next_plan_id_++;
    p.expected = ev.context;
    p.disposition = d;
    p.edit = k;
    return p;
}

EditPlan InputEngine::prepare(const InputEvent& ev, const IMacroSnapshot& macros) {
    ++invocations_;
    pending_.reset();  // one unresolved plan at a time; a newer event supersedes it
    Snapshot s = capture();

    auto immediate = [&](Disposition d, EditKind k) {
        EditPlan p = make_plan(ev, d, k);
        restore(std::move(s));
        p.suggestions = suggestions();
        return p;
    };
    auto release_all = [&](bool keep_sentence) {
        s.tok.reset();
        s.pending_speech.clear();
        s.suppress_once = false;
        s.last_commit = {};
        s.after_terminal = false;
        s.en_ctx = false;
        if (!keep_sentence) s.sentence = SentenceStart::Unknown;
    };

    if (ev.own_injected_event) return immediate(Disposition::PassThrough, EditKind::None);
    if (ev.context.sensitive_field) {
        const bool had = !s.tok.empty();
        release_all(false);
        return immediate(Disposition::PassThrough, had ? EditKind::ReleaseOwnedRange : EditKind::None);
    }

    BoundaryKind boundary = BoundaryKind::None;
    std::u32string btext;

    switch (ev.kind) {
        case EventKind::Text: {
            if (ev.text.empty()) return immediate(Disposition::PassThrough, EditKind::None);
            const char32_t c = ev.text[0];
            if (c == U' ') { boundary = BoundaryKind::Space; break; }
            if (c == U'\n' || c == U'\r') { boundary = BoundaryKind::Enter; break; }
            if (c == U'\t') { boundary = BoundaryKind::Tab; break; }
            if (!opt_.vietnamese_enabled) {
                const bool wordish = text::is_ascii_letter(c) || (c >= U'0' && c <= U'9') || text::decompose(c).is_letter;
                if (opt_.macro_in_english && opt_.macro_enabled && wordish) {
                    std::u32string old = s.tok.rendered();
                    if (s.tok.empty()) s.tok.seed(std::u32string(1, c), Phase::LiteralEscaped);
                    else s.tok.push(c);
                    EditPlan p = make_plan(ev, Disposition::Consume, EditKind::ReplaceOwnedRange);
                    p.expected_owned_text = old;
                    p.replacement_nfc = s.tok.rendered();
                    pending_ = Pending{p.plan_id, std::move(s), std::nullopt, p.edit};
                    return p;
                }
                if (!s.tok.empty() && is_boundary_punctuation(c)) {
                    boundary = BoundaryKind::Punctuation;
                    btext = ev.text.substr(0, 1);
                    break;
                }
                s.after_terminal = false;
                return immediate(Disposition::PassThrough, EditKind::None);
            }
            s.pending_speech.clear();
            if (s.tok.accepts_key(c)) {
                const std::u32string old = s.tok.rendered();
                auto r = s.tok.push(c);
                if (r != TokenComposer::KeyResult::Rejected) {
                    s.suppress_once = false;
                    s.after_terminal = false;
                    s.last_commit = {};
                    EditPlan p = make_plan(ev, Disposition::Consume, EditKind::ReplaceOwnedRange);
                    p.expected_owned_text = old;
                    p.replacement_nfc = s.tok.rendered();
                    if (opt_.teacher_enabled) {
                        for (auto& ch : s.tok.teacher(opt_.w_as_u && opt_.method == Method::Telex))
                            p.suggestions.push_back(Suggestion{ch.glyph, ch.formula, ch.remaining_keys, ch.explanation});
                    }
                    pending_ = Pending{p.plan_id, std::move(s), std::nullopt, p.edit};
                    return p;
                }
            }
            boundary = BoundaryKind::Punctuation;
            btext = ev.text.substr(0, 1);
            break;
        }
        case EventKind::Boundary:
            boundary = ev.boundary;
            btext = ev.text;
            if (boundary == BoundaryKind::Punctuation && btext.empty()) return immediate(Disposition::PassThrough, EditKind::None);
            break;
        case EventKind::Backspace: {
            if (!s.tok.empty()) {
                const std::u32string old = s.tok.rendered();
                s.tok.backspace();
                s.suppress_once = false;
                EditPlan p = make_plan(ev, Disposition::Consume, EditKind::ReplaceOwnedRange);
                p.expected_owned_text = old;
                p.replacement_nfc = s.tok.rendered();
                pending_ = Pending{p.plan_id, std::move(s), std::nullopt, p.edit};
                return p;
            }
            s.en_ctx = false;  // deleting into committed text: the English sentence is being rewritten
            if (opt_.undo_macro && !shadow_ && s.last_commit.valid && s.last_commit.macro &&
                ev.context.can_verify_owned_range) {
                EditPlan p = make_plan(ev, Disposition::Consume, EditKind::ReplaceOwnedRange);
                p.targets_last_commit = true;
                p.expected_owned_text = s.last_commit.replaced_with;
                p.replacement_nfc = s.last_commit.raw_alias;
                s.tok.seed(s.last_commit.raw_alias, Phase::LiteralEscaped);
                s.suppress_once = true;
                s.last_commit = {};
                s.pending_speech.clear();
                pending_ = Pending{p.plan_id, std::move(s), std::nullopt, p.edit};
                return p;
            }
            s.last_commit = {};
            s.pending_speech.clear();
            s.after_terminal = false;
            return immediate(Disposition::PassThrough, EditKind::None);
        }
        case EventKind::ToggleMode: {
            const bool had = !s.tok.empty();
            s.tok.reset();
            s.pending_speech.clear();
            s.suppress_once = false;
            s.last_commit = {};
            return immediate(Disposition::Consume, had ? EditKind::ReleaseOwnedRange : EditKind::None);
        }
        case EventKind::ReopenOwnedRange: {
            if (!opt_.reopen_previous_owned_token || shadow_ || !ev.context.can_verify_owned_range || ev.text.empty())
                return immediate(Disposition::PassThrough, EditKind::None);
            s.tok.seed(ev.text);
            s.suppress_once = false;
            s.last_commit = {};
            s.pending_speech.clear();
            return immediate(Disposition::Consume, EditKind::None);
        }
        case EventKind::DeleteForward:
        case EventKind::Navigation:
        case EventKind::SelectionChanged:
        case EventKind::FocusLost:
        case EventKind::CompositionLost:
        case EventKind::Paste:
        case EventKind::ExternalEdit: {
            const bool had = !s.tok.empty();
            // The echo of our own commit (the composition ending, the caret moving after it — the TSF
            // adapter reports those as SelectionChanged) must not end an English sentence; arrows, focus
            // changes, paste, forward delete and real external edits do.
            const bool keep_ctx = ev.kind == EventKind::SelectionChanged || ev.kind == EventKind::CompositionLost;
            const bool ctx = s.en_ctx;
            release_all(false);
            if (keep_ctx) s.en_ctx = ctx;
            return immediate(Disposition::PassThrough, had ? EditKind::ReleaseOwnedRange : EditKind::None);
        }
    }

    // ---- Boundary handling ----
    const char32_t bch = boundary_char(boundary, btext);
    if (s.tok.empty()) {
        if (boundary == BoundaryKind::Space && !s.pending_speech.empty() && opt_.speech_enabled &&
            opt_.vietnamese_enabled) {
            EditPlan p = make_plan(ev, Disposition::Consume, EditKind::CommitOwnedRange);
            p.replacement_nfc = U" ";
            p.adapter_inserts_boundary = true;
            CommitCandidate cc;
            cc.boundary = boundary;
            cc.speech_text = s.pending_speech;
            cc.speech_requested = true;
            p.commit = cc;
            s.pending_speech.clear();
            if (s.after_terminal) s.sentence = SentenceStart::Yes;
            s.after_terminal = false;
            pending_ = Pending{p.plan_id, std::move(s), cc, p.edit};
            return p;
        }
        if (boundary == BoundaryKind::Enter || (boundary == BoundaryKind::Punctuation && is_terminal(bch))) s.en_ctx = false;
        if (boundary == BoundaryKind::Space) {
            if (s.after_terminal) s.sentence = SentenceStart::Yes;
            s.after_terminal = false;
        } else if (boundary == BoundaryKind::Enter) {
            s.sentence = SentenceStart::Yes;
            s.after_terminal = false;
        } else if (boundary == BoundaryKind::Punctuation) {
            s.after_terminal = is_terminal(bch);
            s.sentence = SentenceStart::No;
        } else {
            s.after_terminal = false;
        }
        if (boundary != BoundaryKind::Space) s.pending_speech.clear();
        s.last_commit = {};
        return immediate(Disposition::PassThrough, EditKind::None);
    }

    bool macro_hit = false, used = false;
    const std::u32string old = s.tok.rendered();
    const std::u32string raw_alias = s.tok.raw_text();
    std::u32string final_text = finalize_token(s, boundary, macros, macro_hit, used);
    // English sentence context: opened by a word that is certainly English (a Vietnamese-looking
    // token committed back to its keys, or a dictionary word that is not a common syllable);
    // closed by any word committed with Vietnamese letters, by Enter and by . ! ?
    if (!macro_hit) {
        bool vn = false, ascii = !final_text.empty();
        for (char32_t c : final_text) {
            if (c > 0x7F) vn = true;
            if (!text::is_ascii_letter(c)) ascii = false;
        }
        if (vn) s.en_ctx = false;
        else if (ascii && (old != final_text || (lex::is_english_word(final_text) && !lex::is_common_vietnamese(final_text)))) s.en_ctx = true;
    }
    if (boundary == BoundaryKind::Enter || (boundary == BoundaryKind::Punctuation && is_terminal(bch))) s.en_ctx = false;
    EditPlan p = make_plan(ev, Disposition::Consume, EditKind::CommitOwnedRange);
    p.expected_owned_text = old;
    p.replacement_nfc = final_text;
    if (bch) p.replacement_nfc.push_back(bch);
    p.adapter_inserts_boundary = bch != 0;
    CommitCandidate cc;
    cc.final_text = final_text;
    cc.boundary = boundary;
    cc.macro_expanded = macro_hit;
    const bool speak = opt_.speech_enabled && opt_.vietnamese_enabled && !final_text.empty();
    if (speak && boundary == BoundaryKind::Space) {
        cc.speech_text = final_text;
        cc.speech_requested = true;
        s.pending_speech.clear();
    } else if (speak && boundary == BoundaryKind::Punctuation) {
        s.pending_speech = final_text;
    } else {
        s.pending_speech.clear();
    }
    p.commit = cc;
    s.last_commit.valid = true;
    s.last_commit.macro = macro_hit;
    s.last_commit.replaced_with = p.replacement_nfc;
    s.last_commit.raw_alias = raw_alias;
    s.tok.reset();
    s.suppress_once = false;
    if (boundary == BoundaryKind::Enter) {
        s.sentence = SentenceStart::Yes;
        s.after_terminal = false;
    } else if (boundary == BoundaryKind::Punctuation) {
        s.after_terminal = is_terminal(bch);
        s.sentence = SentenceStart::No;
    } else {
        s.after_terminal = false;
        s.sentence = SentenceStart::No;
    }
    pending_ = Pending{p.plan_id, std::move(s), cc, p.edit};
    return p;
}

ResolveResult InputEngine::resolve(const ApplyReceipt& r) {
    ResolveResult out;
    if (!pending_ || r.plan_id != pending_->plan_id) return out;  // unknown, duplicate or superseded
    Pending pend = std::move(*pending_);
    pending_.reset();
    switch (r.status) {
        case ApplyStatus::Applied: {
            restore(std::move(pend.next));
            shadow_ = false;
            out.accepted = true;
            out.synchronization = Synchronization::VerifiedOwnedRange;
            if (pend.commit) {
                CommitCandidate c = *pend.commit;
                c.event_id = next_commit_id_++;
                if (!c.speech_requested) c.speech_text.clear();
                out.confirmed_commit = c;
            }
            break;
        }
        case ApplyStatus::SubmittedUnverified: {
            restore(std::move(pend.next));
            shadow_ = true;
            last_commit_ = {};
            pending_speech_.clear();
            out.accepted = true;
            out.synchronization = Synchronization::UnverifiedShadow;
            break;
        }
        case ApplyStatus::StateOnly: {
            // No write happened for an edit plan: ownership cannot be trusted any more.
            tok_.reset();
            suppress_once_ = false;
            last_commit_ = {};
            pending_speech_.clear();
            out.accepted = true;
            break;
        }
        case ApplyStatus::RejectedStaleContext:
        case ApplyStatus::Failed: {
            tok_.reset();
            suppress_once_ = false;
            last_commit_ = {};
            pending_speech_.clear();
            out.accepted = false;
            break;
        }
    }
    return out;
}

}  // namespace bgtv
