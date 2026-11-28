#include "bgtv/snapshot.hpp"

#include "json.hpp"

namespace bgtv {
namespace {

std::string w2u(const std::wstring& w) {
    std::u32string u;
    for (std::size_t i = 0; i < w.size(); ++i) {
        char32_t c = w[i];
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < w.size()) {
            c = 0x10000 + ((c - 0xD800) << 10) + (static_cast<char32_t>(w[i + 1]) - 0xDC00);
            ++i;
        }
        u.push_back(c);
    }
    return text::u32_to_utf8(u);
}
std::wstring u2w(const std::string& s) {
    std::wstring w;
    for (char32_t c : text::utf8_to_u32(s)) {
        if (c >= 0x10000) {
            c -= 0x10000;
            w.push_back(static_cast<wchar_t>(0xD800 + (c >> 10)));
            w.push_back(static_cast<wchar_t>(0xDC00 + (c & 0x3FF)));
        } else {
            w.push_back(static_cast<wchar_t>(c));
        }
    }
    return w;
}

json::Value opt_bool(const std::optional<bool>& b) { return b ? json::Value(*b) : json::Value(nullptr); }
std::optional<bool> read_opt_bool(const json::Value& v) {
    if (v.is_bool()) return v.as_bool();
    return std::nullopt;
}

json::Value options_value(const EngineOptions& o) {
    json::Object j;
    j.emplace_back("method", method_id(o.method));
    j.emplace_back("tone_placement", o.tone_placement == TonePlacement::Modern ? "modern" : "traditional");
    j.emplace_back("vietnamese_enabled", o.vietnamese_enabled);
    j.emplace_back("repeated_modifier_escape", o.repeated_modifier_escape);
    j.emplace_back("spelling_check", o.spell_filter);
    j.emplace_back("restore_invalid_on_commit", o.restore_invalid_on_commit);
    j.emplace_back("free_mark_order", o.free_typing);
    j.emplace_back("teacher_enabled", o.teacher_enabled);
    j.emplace_back("macro_enabled", o.macro_enabled);
    j.emplace_back("macro_with_digits", o.macro_with_digits);
    j.emplace_back("macro_when_vietnamese_off", o.macro_in_english);
    j.emplace_back("macro_case_policy", o.macro_case_policy == MacroCasePolicy::SmartCase ? "smart_case" : "preserve_value");
    j.emplace_back("macro_trigger_space", o.macro_trigger_space);
    j.emplace_back("macro_trigger_enter", o.macro_trigger_enter);
    j.emplace_back("macro_trigger_tab", o.macro_trigger_tab);
    j.emplace_back("macro_trigger_punctuation", o.macro_trigger_punctuation);
    j.emplace_back("undo_macro", o.undo_macro);
    j.emplace_back("standalone_w_to_u", o.w_as_u);
    j.emplace_back("bracket_shortcuts", o.bracket_shortcuts);
    j.emplace_back("quick_telex", o.quick_telex);
    j.emplace_back("auto_capitalize_sentence", o.auto_capitalize);
    j.emplace_back("protect_uppercase_tokens", o.protect_uppercase_tokens);
    j.emplace_back("allow_final_k", o.allow_final_k);
    j.emplace_back("speech_enabled", o.speech_enabled);
    j.emplace_back("reopen_previous_owned_token", o.reopen_previous_owned_token);
    return json::Value(std::move(j));
}

EngineOptions options_read(const json::Value& j, EngineOptions o) {
    auto b = [&](const char* k, bool& dst) {
        if (j[k].is_bool()) dst = j[k].as_bool();
    };
    if (auto m = method_from_id(j["method"].as_string())) o.method = *m;
    if (j["tone_placement"].is_string()) o.tone_placement = j["tone_placement"].as_string() == "modern" ? TonePlacement::Modern : TonePlacement::Traditional;
    b("vietnamese_enabled", o.vietnamese_enabled);
    b("repeated_modifier_escape", o.repeated_modifier_escape);
    b("spelling_check", o.spell_filter);
    b("restore_invalid_on_commit", o.restore_invalid_on_commit);
    b("free_mark_order", o.free_typing);
    b("teacher_enabled", o.teacher_enabled);
    b("macro_enabled", o.macro_enabled);
    b("macro_with_digits", o.macro_with_digits);
    b("macro_when_vietnamese_off", o.macro_in_english);
    if (j["macro_case_policy"].is_string()) o.macro_case_policy = j["macro_case_policy"].as_string() == "smart_case" ? MacroCasePolicy::SmartCase : MacroCasePolicy::PreserveValue;
    b("macro_trigger_space", o.macro_trigger_space);
    b("macro_trigger_enter", o.macro_trigger_enter);
    b("macro_trigger_tab", o.macro_trigger_tab);
    b("macro_trigger_punctuation", o.macro_trigger_punctuation);
    b("undo_macro", o.undo_macro);
    b("standalone_w_to_u", o.w_as_u);
    b("bracket_shortcuts", o.bracket_shortcuts);
    b("quick_telex", o.quick_telex);
    b("auto_capitalize_sentence", o.auto_capitalize);
    b("protect_uppercase_tokens", o.protect_uppercase_tokens);
    b("allow_final_k", o.allow_final_k);
    b("speech_enabled", o.speech_enabled);
    b("reopen_previous_owned_token", o.reopen_previous_owned_token);
    return o;
}

const char* match_kind_id(MatchKind k) {
    switch (k) {
        case MatchKind::ExeName: return "exe_name";
        case MatchKind::FullPath: return "full_path";
        case MatchKind::PackageFamily: return "package_family";
    }
    return "exe_name";
}
const char* adapter_id(AdapterMode a) {
    switch (a) {
        case AdapterMode::Auto: return "auto";
        case AdapterMode::Tsf: return "tsf";
        case AdapterMode::Hook: return "hook";
        case AdapterMode::Floating: return "floating";
        case AdapterMode::Off: return "off";
    }
    return "auto";
}

}  // namespace

std::string options_to_json(const EngineOptions& o) { return json::dump(options_value(o), -1); }

EngineOptions options_from_json(const std::string& s, const EngineOptions& defaults) {
    try {
        return options_read(json::parse(s), defaults);
    } catch (...) {
        return defaults;
    }
}

std::string snapshot_to_json(const RuntimeSnapshot& s) {
    json::Object root;
    root.emplace_back("format", "bgtv.snapshot");
    root.emplace_back("version", RuntimeSnapshot::kFormatVersion);
    root.emplace_back("generation", static_cast<double>(s.generation));
    root.emplace_back("toggle", s.toggle == ToggleHotkey::AltZ ? "alt_z" : s.toggle == ToggleHotkey::None ? "none" : "ctrl_shift");
    root.emplace_back("options", options_value(s.options));
    root.emplace_back("teacher_style", json::parse(teacher_style_to_json(s.teacher_style)));
    json::Array macros;
    for (const auto& m : s.macros) {
        json::Object e;
        e.emplace_back("alias", text::u32_to_utf8(m.alias));
        e.emplace_back("expansion", text::u32_to_utf8(m.expansion));
        e.emplace_back("profile", m.app_id);
        e.emplace_back("enabled", m.enabled);
        e.emplace_back("case_sensitive", m.case_sensitive);
        e.emplace_back("adapt_case", m.adapt_case);
        e.emplace_back("triggers", static_cast<int>(m.trigger_mask));
        macros.emplace_back(std::move(e));
    }
    root.emplace_back("macros", std::move(macros));
    json::Array profiles;
    for (const auto& p : s.profiles) {
        json::Object e;
        e.emplace_back("id", p.id);
        e.emplace_back("name", w2u(p.display_name));
        e.emplace_back("match_kind", match_kind_id(p.match_kind));
        e.emplace_back("match_value", w2u(p.match_value));
        e.emplace_back("enabled", p.enabled);
        e.emplace_back("exclude", p.exclude_input);
        e.emplace_back("vietnamese_enabled", opt_bool(p.vietnamese_enabled));
        e.emplace_back("method", p.method ? json::Value(method_id(*p.method)) : json::Value(nullptr));
        e.emplace_back("teacher_enabled", opt_bool(p.teacher_enabled));
        e.emplace_back("macro_enabled", opt_bool(p.macro_enabled));
        e.emplace_back("speech_enabled", opt_bool(p.speech_enabled));
        e.emplace_back("reopen_previous", opt_bool(p.reopen_previous));
        e.emplace_back("tone_placement", p.tone_placement ? json::Value(*p.tone_placement == TonePlacement::Modern ? "modern" : "traditional") : json::Value(nullptr));
        e.emplace_back("adapter", adapter_id(p.adapter_mode));
        e.emplace_back("clipboard_output", p.clipboard_output);
        e.emplace_back("delay_ms", p.compatibility_delay_ms);
        profiles.emplace_back(std::move(e));
    }
    root.emplace_back("profiles", std::move(profiles));
    return json::dump(json::Value(std::move(root)), -1);
}

std::optional<RuntimeSnapshot> snapshot_from_json(const std::string& utf8) {
    try {
        auto j = json::parse(utf8);
        if (j["format"].as_string() != "bgtv.snapshot") return std::nullopt;
        if (static_cast<int>(j["version"].as_number()) != RuntimeSnapshot::kFormatVersion) return std::nullopt;
        RuntimeSnapshot s;
        s.generation = static_cast<std::uint64_t>(j["generation"].as_number());
        auto t = j["toggle"].as_string();
        s.toggle = t == "alt_z" ? ToggleHotkey::AltZ : t == "none" ? ToggleHotkey::None : ToggleHotkey::CtrlShift;
        s.options = options_read(j["options"], EngineOptions{});
        if (j["teacher_style"].is_object()) s.teacher_style = teacher_style_from_json(json::dump(j["teacher_style"], -1));
        for (const auto& m : j["macros"].as_array()) {
            MacroEntry e;
            e.alias = text::utf8_to_u32(m["alias"].as_string());
            e.expansion = text::utf8_to_u32(m["expansion"].as_string());
            if (e.alias.empty() || e.alias.size() > 64 || e.expansion.empty() || e.expansion.size() > 4096) continue;
            e.app_id = m["profile"].as_string();
            e.enabled = m["enabled"].as_bool(true);
            e.case_sensitive = m["case_sensitive"].as_bool();
            e.adapt_case = m["adapt_case"].as_bool();
            e.trigger_mask = static_cast<unsigned>(m["triggers"].as_number(1)) & 15u;
            if (!e.trigger_mask) e.trigger_mask = kTrigSpace;
            s.macros.push_back(std::move(e));
        }
        for (const auto& p : j["profiles"].as_array()) {
            AppProfile a;
            a.id = p["id"].as_string();
            a.display_name = u2w(p["name"].as_string());
            auto mk = p["match_kind"].as_string();
            a.match_kind = mk == "full_path" ? MatchKind::FullPath : mk == "package_family" ? MatchKind::PackageFamily : MatchKind::ExeName;
            a.match_value = u2w(p["match_value"].as_string());
            a.enabled = p["enabled"].as_bool(true);
            a.exclude_input = p["exclude"].as_bool();
            a.vietnamese_enabled = read_opt_bool(p["vietnamese_enabled"]);
            if (p["method"].is_string()) a.method = method_from_id(p["method"].as_string());
            a.teacher_enabled = read_opt_bool(p["teacher_enabled"]);
            a.macro_enabled = read_opt_bool(p["macro_enabled"]);
            a.speech_enabled = read_opt_bool(p["speech_enabled"]);
            a.reopen_previous = read_opt_bool(p["reopen_previous"]);
            if (p["tone_placement"].is_string()) a.tone_placement = p["tone_placement"].as_string() == "modern" ? TonePlacement::Modern : TonePlacement::Traditional;
            auto ad = p["adapter"].as_string();
            a.adapter_mode = ad == "tsf" ? AdapterMode::Tsf : ad == "hook" ? AdapterMode::Hook : ad == "floating" ? AdapterMode::Floating : ad == "off" ? AdapterMode::Off : AdapterMode::Auto;
            a.clipboard_output = p["clipboard_output"].as_bool();
            a.compatibility_delay_ms = static_cast<int>(p["delay_ms"].as_number());
            s.profiles.push_back(std::move(a));
        }
        return s;
    } catch (...) {
        return std::nullopt;
    }
}

}  // namespace bgtv
