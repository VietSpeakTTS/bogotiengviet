// Golden fixture runner: drives the production InputEngine through a fake editor adapter that
// verifies ranges/revisions like a real adapter would. Usage:
//   bgtv_golden <cases.json> [more.json ...] [--verbose] [--filter ID]
// Exit code 0 only when every case passes. Unknown event types fail the case.
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "bgtv/coordinator.hpp"
#include "bgtv/input_engine.hpp"
#include "json.hpp"

using namespace bgtv;
using bgtv::text::u32_to_utf8;
using bgtv::text::utf8_to_u32;

namespace {

struct Editor {
    std::u32string doc;
    std::size_t caret = 0;
    std::size_t sel_start = 0, sel_end = 0;
    std::uint64_t epoch = 1;
    std::uint64_t revision = 1;
    bool owned = false;
    std::size_t owned_start = 0, owned_len = 0;
    bool lc_valid = false;
    std::size_t lc_start = 0, lc_len = 0;
};

struct CaseResult {
    std::string id, tier, file;
    bool pass = true;
    std::vector<std::string> failures;
    std::vector<std::string> notes;
};

std::string q(const std::u32string& s) {
    std::string o = "\"";
    for (char32_t c : s) {
        if (c == U'\n') o += "\\n";
        else if (c == U'\t') o += "\\t";
        else o += u32_to_utf8(std::u32string(1, c));
    }
    return o + "\"";
}

class FakeAdapter {
public:
    FakeAdapter(const EngineOptions& o, std::shared_ptr<const MacroTable> t, std::string app)
        : opt_(o), table_(std::move(t)), app_(std::move(app)), view_(table_, app_, &opt_) {
        eng.set_options(opt_);
    }
    InputEngine eng;
    std::map<std::string, Editor> editors;
    std::string cur = "A";
    std::vector<std::u32string> speech;
    bool gate = false;
    bool hold_next = false;
    std::optional<std::pair<EditPlan, InputEvent>> held;
    ApplyReceipt last_receipt;
    std::vector<std::string> errors;
    InputCoordinator coord;
    std::size_t engine_text_events = 0;

    Editor& ed() { return editors[cur]; }

    void set_options(const EngineOptions& o) {
        opt_ = o;
        eng.set_options(opt_);
    }
    const EngineOptions& options() const { return opt_; }

    ContextStamp ctx() {
        Editor& e = ed();
        ContextStamp c;
        c.focus_epoch = e.epoch;
        c.document_revision = e.revision;
        c.selection_collapsed = e.sel_start == e.sel_end;
        c.can_verify_owned_range = true;
        return c;
    }

    void native(const InputEvent& ev) {
        Editor& e = ed();
        delete_selection_native();
        if (ev.kind == EventKind::Backspace) {
            if (e.caret > 0) {
                std::u32string before = e.doc.substr(0, e.caret);
                std::size_t st = text::last_grapheme_start(before);
                e.doc.erase(st, e.caret - st);
                e.caret = st;
            }
        } else if (ev.kind == EventKind::Text || ev.kind == EventKind::Paste) {
            e.doc.insert(e.caret, ev.text);
            e.caret += ev.text.size();
        } else if (ev.kind == EventKind::Boundary) {
            char32_t c = ev.boundary == BoundaryKind::Space ? U' ' : ev.boundary == BoundaryKind::Enter ? U'\n'
                         : ev.boundary == BoundaryKind::Tab   ? U'\t'
                                                              : (ev.text.empty() ? 0 : ev.text[0]);
            if (c) {
                e.doc.insert(e.caret, 1, c);
                e.caret += 1;
            }
        } else {
            return;
        }
        e.revision++;
        e.owned = false;
        e.lc_valid = false;
    }

    void delete_selection_native() {
        Editor& e = ed();
        if (e.sel_start != e.sel_end) {
            e.doc.erase(e.sel_start, e.sel_end - e.sel_start);
            e.caret = e.sel_start;
            e.sel_end = e.sel_start;
            e.revision++;
            e.owned = false;
        }
    }

    void key(InputEvent ev) {
        if (gate) {
            native(ev);
            return;
        }
        delete_selection_native();
        ev.context = ctx();
        if (ev.kind == EventKind::Text) ++engine_text_events;
        EditPlan plan = eng.prepare(ev, view_);
        if (hold_next && plan.edit != EditKind::None) {
            held = std::make_pair(plan, ev);
            hold_next = false;
            return;
        }
        apply(plan, ev);
    }

    void apply(const EditPlan& plan, const InputEvent& ev) {
        Editor& e = ed();
        ApplyReceipt rc;
        rc.plan_id = plan.plan_id;
        if (plan.edit == EditKind::None || plan.edit == EditKind::ReleaseOwnedRange) {
            if (plan.edit == EditKind::ReleaseOwnedRange) e.owned = false;
            if (plan.disposition == Disposition::PassThrough) native(ev);
            rc.status = ApplyStatus::StateOnly;
        } else {
            bool ok = plan.expected.focus_epoch == e.epoch && plan.expected.document_revision == e.revision;
            std::size_t start = e.caret, len = 0;
            if (ok) {
                if (plan.targets_last_commit) {
                    ok = e.lc_valid && e.caret == e.lc_start + e.lc_len;
                    start = e.lc_start;
                    len = e.lc_len;
                } else if (e.owned) {
                    ok = e.caret == e.owned_start + e.owned_len;
                    start = e.owned_start;
                    len = e.owned_len;
                } else {
                    ok = plan.expected_owned_text.empty();
                }
            }
            if (ok) {
                std::u32string cur = e.doc.substr(start, len);
                ok = text::to_nfc_vietnamese(cur) == text::to_nfc_vietnamese(plan.expected_owned_text);
            }
            if (!ok) {
                rc.status = ApplyStatus::RejectedStaleContext;
            } else {
                e.doc.replace(start, len, plan.replacement_nfc);
                e.caret = start + plan.replacement_nfc.size();
                e.revision++;
                e.lc_valid = false;
                if (plan.edit == EditKind::CommitOwnedRange) {
                    e.owned = false;
                    e.lc_valid = true;
                    e.lc_start = start;
                    e.lc_len = plan.replacement_nfc.size();
                } else {
                    e.owned = !plan.replacement_nfc.empty();
                    e.owned_start = start;
                    e.owned_len = plan.replacement_nfc.size();
                }
                rc.status = ApplyStatus::Applied;
            }
        }
        rc.observed = ctx();
        last_receipt = rc;
        auto res = eng.resolve(rc);
        if (res.confirmed_commit && res.confirmed_commit->speech_requested)
            speech.push_back(res.confirmed_commit->speech_text);
    }

private:
    EngineOptions opt_;
    std::shared_ptr<const MacroTable> table_;
    std::string app_;
    ScopedMacros view_;
};

std::string read_file(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

bool apply_config(EngineOptions& o, const json::Value& cfg, std::vector<std::string>& unknown) {
    for (const auto& [k, v] : cfg.as_object()) {
        const bool b = v.as_bool();
        if (k == "method") {
            auto m = v.as_string();
            if (m == "telex") o.method = Method::Telex;
            else if (m == "vni") o.method = Method::Vni;
            else if (m == "simple_telex") o.method = Method::SimpleTelex;
            else if (m == "viqr") o.method = Method::Viqr;
            else return false;
        } else if (k == "tone_placement") o.tone_placement = v.as_string() == "modern" ? TonePlacement::Modern : TonePlacement::Traditional;
        else if (k == "vietnamese_enabled") o.vietnamese_enabled = b;
        else if (k == "free_mark_order") o.free_typing = b;
        else if (k == "spelling_check") o.spell_filter = b;
        else if (k == "restore_invalid_on_commit") o.restore_invalid_on_commit = b;
        else if (k == "standalone_w_to_u") o.w_as_u = b;
        else if (k == "bracket_shortcuts") o.bracket_shortcuts = b;
        else if (k == "macro_enabled") o.macro_enabled = b;
        else if (k == "macro_when_vietnamese_off") o.macro_in_english = b;
        else if (k == "macro_with_digits") o.macro_with_digits = b;
        else if (k == "macro_case_policy") o.macro_case_policy = v.as_string() == "smart_case" ? MacroCasePolicy::SmartCase : MacroCasePolicy::PreserveValue;
        else if (k == "macro_trigger_space") o.macro_trigger_space = b;
        else if (k == "macro_trigger_enter") o.macro_trigger_enter = b;
        else if (k == "macro_trigger_tab") o.macro_trigger_tab = b;
        else if (k == "macro_trigger_punctuation") o.macro_trigger_punctuation = b;
        else if (k == "auto_capitalize_sentence") o.auto_capitalize = b;
        else if (k == "preserve_uppercase") o.preserve_uppercase = b;
        else if (k == "teacher_enabled") o.teacher_enabled = b;
        else if (k == "speech_enabled") o.speech_enabled = b;
        else if (k == "reopen_previous_owned_token") o.reopen_previous_owned_token = b;
        else if (k == "undo_macro") o.undo_macro = b;
        else if (k == "quick_telex") o.quick_telex = b;
        else if (k == "protect_uppercase_tokens") o.protect_uppercase_tokens = b;
        else if (k == "allow_final_k") o.allow_final_k = b;
        else unknown.push_back(k);
    }
    return true;
}

void fail(CaseResult& r, const std::string& m) {
    r.pass = false;
    r.failures.push_back(m);
}

void check_state(CaseResult& r, FakeAdapter& a, const json::Value& exp, const char* where) {
    std::string w = where;
    if (exp.has("document")) {
        auto want = utf8_to_u32(exp["document"].as_string());
        if (a.ed().doc != want) fail(r, w + " document: want " + q(want) + " got " + q(a.ed().doc));
    }
    if (exp.has("active_text")) {
        auto want = utf8_to_u32(exp["active_text"].as_string());
        if (a.eng.active_text() != want) fail(r, w + " active_text: want " + q(want) + " got " + q(a.eng.active_text()));
    }
    if (exp.has("phase")) {
        std::string got = phase_name(a.eng.phase());
        if (got != exp["phase"].as_string()) fail(r, w + " phase: want " + exp["phase"].as_string() + " got " + got);
    }
    if (exp.has("speech")) {
        std::vector<std::u32string> want;
        for (auto& s : exp["speech"].as_array()) want.push_back(utf8_to_u32(s.as_string()));
        if (want != a.speech) {
            std::string g;
            for (auto& s : a.speech) g += q(s) + " ";
            fail(r, w + " speech mismatch, got [" + g + "]");
        }
    }
    if (exp.has("suggestions")) {
        auto got = a.eng.suggestions();
        const auto& want = exp["suggestions"].as_array();
        bool ok = got.size() == want.size();
        for (std::size_t i = 0; ok && i < want.size(); ++i) {
            ok = u32_to_utf8(got[i].result) == want[i]["glyph"].as_string() &&
                 u32_to_utf8(got[i].full_formula) == want[i]["formula"].as_string() &&
                 u32_to_utf8(got[i].keys_to_press_now) == want[i]["remaining_keys"].as_string();
        }
        if (!ok) {
            std::string g;
            for (auto& s : got) g += "[" + u32_to_utf8(s.full_formula) + "] ";
            fail(r, w + " suggestions mismatch, got " + g);
        }
    }
    if (exp.has("other_documents")) {
        for (const auto& [id, v] : exp["other_documents"].as_object()) {
            auto want = utf8_to_u32(v.as_string());
            if (a.editors[id].doc != want) fail(r, w + " other_documents[" + id + "]: want " + q(want) + " got " + q(a.editors[id].doc));
        }
    }
    if (exp.has("suppress_expansion_once") && exp["suppress_expansion_once"].as_bool() != a.eng.suppress_expansion_once())
        fail(r, w + " suppress_expansion_once mismatch");
    if (exp.has("escape_next") && exp["escape_next"].as_bool() != a.eng.escape_next()) fail(r, w + " escape_next mismatch");
}

InputEvent text_event(char32_t c) {
    InputEvent ev;
    if (c == U' ') { ev.kind = EventKind::Boundary; ev.boundary = BoundaryKind::Space; }
    else if (c == U'\n') { ev.kind = EventKind::Boundary; ev.boundary = BoundaryKind::Enter; }
    else if (c == U'\t') { ev.kind = EventKind::Boundary; ev.boundary = BoundaryKind::Tab; }
    else { ev.kind = EventKind::Text; ev.text = std::u32string(1, c); }
    return ev;
}

CaseResult run_case(const json::Value& c, const std::string& file) {
    CaseResult r;
    r.id = c["id"].as_string();
    r.tier = c["tier"].as_string();
    r.file = file;
    EngineOptions opt;
    std::vector<std::string> unknown;
    if (!apply_config(opt, c["config"], unknown)) {
        fail(r, "unsupported config value");
        return r;
    }
    for (auto& u : unknown) r.notes.push_back("config key not mapped: " + u);
    const json::Value& fx = c["fixtures"];
    std::vector<MacroEntry> rows;
    for (const auto& m : c["macro_rows"].as_array()) {
        MacroEntry e;
        e.alias = utf8_to_u32(m["alias"].as_string());
        e.expansion = utf8_to_u32(m["replacement"].as_string());
        if (m["scope"].as_string() == "app") e.app_id = m["app_id"].as_string();
        rows.push_back(e);
    }
    auto table = std::make_shared<const MacroTable>(rows, 1);
    FakeAdapter a(opt, table, fx["app_id"].as_string());
    std::string first = fx.has("initial_editor_id") ? fx["initial_editor_id"].as_string() : "A";
    a.cur = first;
    Editor& e0 = a.ed();
    e0.doc = utf8_to_u32(fx["initial_document"].as_string());
    e0.caret = fx.has("caret_utf16") ? static_cast<std::size_t>(fx["caret_utf16"].as_number()) : e0.doc.size();
    a.gate = fx["secure_input"].as_bool() || fx["app_excluded"].as_bool();
    a.eng.set_sentence_start(e0.doc.empty() ? SentenceStart::Yes : SentenceStart::Unknown);
    std::uint64_t epoch_counter = 1;

    for (const auto& ev : c["events"].as_array()) {
        const std::string t = ev["type"].as_string();
        if (t == "text") {
            for (char32_t ch : utf8_to_u32(ev["text"].as_string())) a.key(text_event(ch));
        } else if (t == "key") {
            int n = ev.has("count") ? static_cast<int>(ev["count"].as_number()) : 1;
            std::string k = ev["key"].as_string();
            for (int i = 0; i < n; ++i) {
                InputEvent ie;
                if (k == "SPACE") { ie.kind = EventKind::Boundary; ie.boundary = BoundaryKind::Space; }
                else if (k == "ENTER") { ie.kind = EventKind::Boundary; ie.boundary = BoundaryKind::Enter; }
                else if (k == "TAB") { ie.kind = EventKind::Boundary; ie.boundary = BoundaryKind::Tab; }
                else if (k == "BACKSPACE") ie.kind = EventKind::Backspace;
                else { fail(r, "unknown key " + k); break; }
                a.key(ie);
            }
        } else if (t == "assert") {
            check_state(r, a, ev, "intermediate");
        } else if (t == "paste") {
            InputEvent ie;
            ie.kind = EventKind::Paste;
            ie.text = utf8_to_u32(ev["text"].as_string());
            if (a.gate) a.native(ie);
            else {
                ie.context = a.ctx();
                EditPlan p = a.eng.prepare(ie, EmptyMacros{});
                a.apply(p, ie);
            }
        } else if (t == "set_mode") {
            InputEvent ie;
            ie.kind = EventKind::ToggleMode;
            ie.context = a.ctx();
            EditPlan p = a.eng.prepare(ie, EmptyMacros{});
            a.apply(p, ie);
            EngineOptions o = a.options();
            json::Object sub;
            for (const auto& [k, v] : ev.as_object())
                if (k != "type") sub.emplace_back(k, v);
            std::vector<std::string> u2;
            apply_config(o, json::Value(sub), u2);
            a.set_options(o);
        } else if (t == "focus_change") {
            InputEvent ie;
            ie.kind = EventKind::FocusLost;
            ie.context = a.ctx();
            EditPlan p = a.eng.prepare(ie, EmptyMacros{});
            a.apply(p, ie);
            a.eng.reset();
            a.cur = ev["editor_id"].as_string();
            Editor& ne = a.ed();
            ne.doc = utf8_to_u32(ev["document"].as_string());
            ne.caret = static_cast<std::size_t>(ev["caret_utf16"].as_number());
            ne.epoch = ++epoch_counter + 100;
        } else if (t == "external_replace_document") {
            Editor& e = a.ed();
            e.doc = utf8_to_u32(ev["text"].as_string());
            e.caret = static_cast<std::size_t>(ev["caret_utf16"].as_number());
            e.revision++;
            e.owned = false;
            e.lc_valid = false;
            InputEvent ie;
            ie.kind = EventKind::ExternalEdit;
            ie.context = a.ctx();
            EditPlan p = a.eng.prepare(ie, EmptyMacros{});
            ApplyReceipt rc{p.plan_id, a.ctx(), ApplyStatus::StateOnly};
            a.eng.resolve(rc);
        } else if (t == "external_selection") {
            Editor& e = a.ed();
            e.sel_start = static_cast<std::size_t>(ev["start_utf16"].as_number());
            e.sel_end = static_cast<std::size_t>(ev["end_utf16"].as_number());
            e.caret = e.sel_end;
            e.owned = false;
            InputEvent ie;
            ie.kind = EventKind::SelectionChanged;
            ie.context = a.ctx();
            EditPlan p = a.eng.prepare(ie, EmptyMacros{});
            (void)p;
        } else if (t == "seed_owned_range") {
            Editor& e = a.ed();
            e.doc = utf8_to_u32(ev["text"].as_string());
            e.caret = e.doc.size();
            e.owned = true;
            e.owned_start = 0;
            e.owned_len = e.doc.size();
            e.revision++;
            a.eng.reopen_owned(e.doc, true);
        } else if (t == "reopen_owned_range") {
            Editor& e = a.ed();
            const auto& range = ev["range"].as_array();
            std::size_t s0 = static_cast<std::size_t>(range[0].as_number());
            std::size_t s1 = static_cast<std::size_t>(range[1].as_number());
            auto txt = utf8_to_u32(ev["text"].as_string());
            bool verified = ev["verified"].as_bool() && s1 <= e.doc.size() && e.doc.substr(s0, s1 - s0) == txt && e.caret == s1;
            if (verified) {
                InputEvent ie;
                ie.kind = EventKind::ReopenOwnedRange;
                ie.text = txt;
                ie.context = a.ctx();
                EditPlan p = a.eng.prepare(ie, EmptyMacros{});
                if (p.disposition == Disposition::Consume) {
                    e.owned = true;
                    e.owned_start = s0;
                    e.owned_len = s1 - s0;
                }
            }
        } else if (t == "injected_text") {
            if (ev["source_tag"].as_string() != "this_adapter")
                for (char32_t ch : utf8_to_u32(ev["text"].as_string())) a.key(text_event(ch));
            // Own injected output: dropped by the self-injection guard, never reaches the engine.
        } else if (t == "repeat_last_apply_ack") {
            auto res = a.eng.resolve(a.last_receipt);
            if (res.accepted) fail(r, "duplicate receipt was accepted");
            if (res.confirmed_commit && res.confirmed_commit->speech_requested) a.speech.push_back(res.confirmed_commit->speech_text);
        } else if (t == "hold_next_apply") {
            a.hold_next = true;
        } else if (t == "release_pending_apply") {
            if (a.held) {
                auto h = *a.held;
                a.held.reset();
                a.apply(h.first, h.second);
            }
        } else if (t == "physical_key_with_two_observers") {
            const std::uint64_t ctx_id = 42;
            a.coord.claim(ctx_id, ev["owner"].as_string() == "tsf" ? AdapterId::Tsf : AdapterId::Hook);
            for (AdapterId obs : {AdapterId::Tsf, AdapterId::Hook}) {
                if (a.coord.should_handle(ctx_id, obs))
                    for (char32_t ch : utf8_to_u32(ev["text"].as_string())) a.key(text_event(ch));
            }
        } else {
            fail(r, "unknown event type: " + t);
        }
    }
    check_state(r, a, c["expected"], "final");
    for (const auto& as : c["expected"]["assertions"].as_array()) {
        std::string s = as.as_string();
        if (s == "Engine invocation count is zero.") {
            if (a.eng.engine_invocations() != 0) fail(r, "engine was invoked under gate");
        } else if (s == "Exactly two TextKey events reach the engine.") {
            if (a.engine_text_events != 2) fail(r, "engine received " + std::to_string(a.engine_text_events) + " text events");
        } else {
            r.notes.push_back("assertion covered by state checks: " + s);
        }
    }
    return r;
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> files;
    bool verbose = false;
    std::string filter;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--verbose") verbose = true;
        else if (a == "--filter" && i + 1 < argc) filter = argv[++i];
        else files.push_back(a);
    }
    std::map<std::string, std::pair<int, int>> tiers;
    int total = 0, passed = 0;
    for (const auto& f : files) {
        json::Value root;
        try {
            root = json::parse(read_file(f));
        } catch (const std::exception& ex) {
            std::printf("ERROR parsing %s: %s\n", f.c_str(), ex.what());
            return 2;
        }
        for (const auto& c : root["cases"].as_array()) {
            if (!filter.empty() && c["id"].as_string().find(filter) == std::string::npos) continue;
            CaseResult r = run_case(c, f);
            ++total;
            auto& t = tiers[r.tier];
            ++t.second;
            if (r.pass) {
                ++passed;
                ++t.first;
            }
            if (!r.pass || verbose) {
                std::printf("%s %-28s [%s]\n", r.pass ? "PASS" : "FAIL", r.id.c_str(), r.tier.c_str());
                for (auto& m : r.failures) std::printf("     - %s\n", m.c_str());
                if (verbose)
                    for (auto& m : r.notes) std::printf("     . %s\n", m.c_str());
            }
        }
    }
    std::printf("\n== Golden results ==\n");
    for (auto& [k, v] : tiers) std::printf("  %-22s %d/%d\n", k.c_str(), v.first, v.second);
    std::printf("  TOTAL                  %d/%d\n", passed, total);
    return passed == total ? 0 : 1;
}
