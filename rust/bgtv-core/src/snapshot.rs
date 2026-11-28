//! Immutable runtime snapshot published by the broker (bogotiengviet.exe) and read by input
//! adapters (port of snapshot.cpp). Versioned UTF-8 JSON; contains no secrets and no typing history.
//! Field names, defaults and key order are identical to the C++ so files round-trip both ways.
use serde_json::Value;

use crate::engine::{EngineOptions, MacroCasePolicy, MacroEntry, TonePlacement, TRIG_SPACE};
use crate::json_util::{self as json, J};
use crate::profiles::{method_from_id, method_id, AdapterMode, AppProfile, MatchKind};
use crate::teacher_style::{teacher_style_from_value, teacher_style_value, TeacherStyle};

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Default)]
pub enum ToggleHotkey {
    #[default]
    CtrlShift,
    AltZ,
    None,
}

#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct RuntimeSnapshot {
    pub generation: u64,
    pub options: EngineOptions,
    /// MacroEntry::app_id holds the profile id for scoped entries
    pub macros: Vec<MacroEntry>,
    pub profiles: Vec<AppProfile>,
    pub toggle: ToggleHotkey,
    /// suggestion-bar appearance (read by the TIP from RAM)
    pub teacher_style: TeacherStyle,
}

impl RuntimeSnapshot {
    pub const FORMAT_VERSION: i32 = 1;
}

fn tone_id(t: TonePlacement) -> &'static str {
    if t == TonePlacement::Modern {
        "modern"
    } else {
        "traditional"
    }
}

fn options_value(o: &EngineOptions) -> J {
    let e = |k: &str, v: J| (k.to_string(), v);
    J::Obj(vec![
        e("method", method_id(o.method).into()),
        e("tone_placement", tone_id(o.tone_placement).into()),
        e("vietnamese_enabled", o.vietnamese_enabled.into()),
        e("repeated_modifier_escape", o.repeated_modifier_escape.into()),
        e("spelling_check", o.spell_filter.into()),
        e("restore_invalid_on_commit", o.restore_invalid_on_commit.into()),
        e("free_mark_order", o.free_typing.into()),
        e("teacher_enabled", o.teacher_enabled.into()),
        e("macro_enabled", o.macro_enabled.into()),
        e("macro_with_digits", o.macro_with_digits.into()),
        e("macro_when_vietnamese_off", o.macro_in_english.into()),
        e(
            "macro_case_policy",
            (if o.macro_case_policy == MacroCasePolicy::SmartCase { "smart_case" } else { "preserve_value" }).into(),
        ),
        e("macro_trigger_space", o.macro_trigger_space.into()),
        e("macro_trigger_enter", o.macro_trigger_enter.into()),
        e("macro_trigger_tab", o.macro_trigger_tab.into()),
        e("macro_trigger_punctuation", o.macro_trigger_punctuation.into()),
        e("undo_macro", o.undo_macro.into()),
        e("standalone_w_to_u", o.w_as_u.into()),
        e("bracket_shortcuts", o.bracket_shortcuts.into()),
        e("quick_telex", o.quick_telex.into()),
        e("auto_capitalize_sentence", o.auto_capitalize.into()),
        e("protect_uppercase_tokens", o.protect_uppercase_tokens.into()),
        e("allow_final_k", o.allow_final_k.into()),
        e("speech_enabled", o.speech_enabled.into()),
        e("reopen_previous_owned_token", o.reopen_previous_owned_token.into()),
    ])
}

fn options_read(j: &Value, mut o: EngineOptions) -> EngineOptions {
    let b = |k: &str, dst: &mut bool| {
        if let Some(v) = json::get(j, k).as_bool() {
            *dst = v;
        }
    };
    if let Some(m) = method_from_id(&json::as_string(json::get(j, "method"))) {
        o.method = m;
    }
    if let Some(t) = json::get(j, "tone_placement").as_str() {
        o.tone_placement = if t == "modern" { TonePlacement::Modern } else { TonePlacement::Traditional };
    }
    b("vietnamese_enabled", &mut o.vietnamese_enabled);
    b("repeated_modifier_escape", &mut o.repeated_modifier_escape);
    b("spelling_check", &mut o.spell_filter);
    b("restore_invalid_on_commit", &mut o.restore_invalid_on_commit);
    b("free_mark_order", &mut o.free_typing);
    b("teacher_enabled", &mut o.teacher_enabled);
    b("macro_enabled", &mut o.macro_enabled);
    b("macro_with_digits", &mut o.macro_with_digits);
    b("macro_when_vietnamese_off", &mut o.macro_in_english);
    if let Some(p) = json::get(j, "macro_case_policy").as_str() {
        o.macro_case_policy = if p == "smart_case" { MacroCasePolicy::SmartCase } else { MacroCasePolicy::PreserveValue };
    }
    b("macro_trigger_space", &mut o.macro_trigger_space);
    b("macro_trigger_enter", &mut o.macro_trigger_enter);
    b("macro_trigger_tab", &mut o.macro_trigger_tab);
    b("macro_trigger_punctuation", &mut o.macro_trigger_punctuation);
    b("undo_macro", &mut o.undo_macro);
    b("standalone_w_to_u", &mut o.w_as_u);
    b("bracket_shortcuts", &mut o.bracket_shortcuts);
    b("quick_telex", &mut o.quick_telex);
    b("auto_capitalize_sentence", &mut o.auto_capitalize);
    b("protect_uppercase_tokens", &mut o.protect_uppercase_tokens);
    b("allow_final_k", &mut o.allow_final_k);
    b("speech_enabled", &mut o.speech_enabled);
    b("reopen_previous_owned_token", &mut o.reopen_previous_owned_token);
    o
}

fn match_kind_id(k: MatchKind) -> &'static str {
    match k {
        MatchKind::ExeName => "exe_name",
        MatchKind::FullPath => "full_path",
        MatchKind::PackageFamily => "package_family",
    }
}
fn adapter_id(a: AdapterMode) -> &'static str {
    match a {
        AdapterMode::Auto => "auto",
        AdapterMode::Tsf => "tsf",
        AdapterMode::Hook => "hook",
        AdapterMode::Floating => "floating",
        AdapterMode::Off => "off",
    }
}

/// Shared option serialisation used by settings storage as well.
pub fn options_to_json(o: &EngineOptions) -> String {
    json::dump(&options_value(o))
}

/// Malformed JSON -> `defaults`; missing/mistyped fields keep their default.
pub fn options_from_json(s: &str, defaults: &EngineOptions) -> EngineOptions {
    match json::parse(s) {
        Some(j) => options_read(&j, defaults.clone()),
        None => defaults.clone(),
    }
}

pub fn snapshot_to_json(s: &RuntimeSnapshot) -> String {
    let e = |k: &str, v: J| (k.to_string(), v);
    let toggle = match s.toggle {
        ToggleHotkey::AltZ => "alt_z",
        ToggleHotkey::None => "none",
        ToggleHotkey::CtrlShift => "ctrl_shift",
    };
    let macros = s
        .macros
        .iter()
        .map(|m| {
            J::Obj(vec![
                e("alias", m.alias.iter().collect::<String>().into()),
                e("expansion", m.expansion.iter().collect::<String>().into()),
                e("profile", m.app_id.clone().into()),
                e("enabled", m.enabled.into()),
                e("case_sensitive", m.case_sensitive.into()),
                e("adapt_case", m.adapt_case.into()),
                e("triggers", (m.trigger_mask as i32).into()),
            ])
        })
        .collect();
    let profiles = s
        .profiles
        .iter()
        .map(|p| {
            J::Obj(vec![
                e("id", p.id.clone().into()),
                e("name", p.display_name.clone().into()),
                e("match_kind", match_kind_id(p.match_kind).into()),
                e("match_value", p.match_value.clone().into()),
                e("enabled", p.enabled.into()),
                e("exclude", p.exclude_input.into()),
                e("vietnamese_enabled", p.vietnamese_enabled.into()),
                e("method", p.method.map(|m| J::from(method_id(m))).unwrap_or(J::Null)),
                e("teacher_enabled", p.teacher_enabled.into()),
                e("macro_enabled", p.macro_enabled.into()),
                e("speech_enabled", p.speech_enabled.into()),
                e("reopen_previous", p.reopen_previous.into()),
                e("tone_placement", p.tone_placement.map(|t| J::from(tone_id(t))).unwrap_or(J::Null)),
                e("adapter", adapter_id(p.adapter_mode).into()),
                e("clipboard_output", p.clipboard_output.into()),
                e("delay_ms", p.compatibility_delay_ms.into()),
            ])
        })
        .collect();
    let root = J::Obj(vec![
        e("format", "bgtv.snapshot".into()),
        e("version", RuntimeSnapshot::FORMAT_VERSION.into()),
        e("generation", (s.generation as f64).into()),
        e("toggle", toggle.into()),
        e("options", options_value(&s.options)),
        e("teacher_style", teacher_style_value(&s.teacher_style)),
        e("macros", J::Arr(macros)),
        e("profiles", J::Arr(profiles)),
    ]);
    json::dump(&root)
}

/// Returns `None` for malformed JSON, unknown format or other major version (refuse, don't guess).
pub fn snapshot_from_json(utf8: &str) -> Option<RuntimeSnapshot> {
    let j = json::parse(utf8)?;
    let g = |v: &Value, k: &str| json::get(v, k).clone();
    if json::as_string(json::get(&j, "format")) != "bgtv.snapshot" {
        return None;
    }
    if json::as_number(json::get(&j, "version"), 0.0) as i32 != RuntimeSnapshot::FORMAT_VERSION {
        return None;
    }
    let mut s = RuntimeSnapshot { generation: json::as_number(json::get(&j, "generation"), 0.0) as u64, ..Default::default() };
    let t = json::as_string(json::get(&j, "toggle"));
    s.toggle = match t.as_str() {
        "alt_z" => ToggleHotkey::AltZ,
        "none" => ToggleHotkey::None,
        _ => ToggleHotkey::CtrlShift,
    };
    s.options = options_read(json::get(&j, "options"), EngineOptions::default());
    let ts = json::get(&j, "teacher_style");
    if ts.is_object() {
        s.teacher_style = teacher_style_from_value(ts);
    }
    for m in json::as_array(json::get(&j, "macros")) {
        let alias: Vec<char> = json::as_string(&g(m, "alias")).chars().collect();
        let expansion: Vec<char> = json::as_string(&g(m, "expansion")).chars().collect();
        if alias.is_empty() || alias.len() > 64 || expansion.is_empty() || expansion.len() > 4096 {
            continue;
        }
        // static_cast<unsigned>(double) & 15u
        let mut mask = (json::as_number(json::get(m, "triggers"), 1.0) as i64 as u32) & 15;
        if mask == 0 {
            mask = TRIG_SPACE;
        }
        s.macros.push(MacroEntry {
            alias,
            expansion,
            app_id: json::as_string(json::get(m, "profile")),
            enabled: json::as_bool(json::get(m, "enabled"), true),
            case_sensitive: json::as_bool(json::get(m, "case_sensitive"), false),
            adapt_case: json::as_bool(json::get(m, "adapt_case"), false),
            trigger_mask: mask,
        });
    }
    for p in json::as_array(json::get(&j, "profiles")) {
        let mk = json::as_string(json::get(p, "match_kind"));
        let ad = json::as_string(json::get(p, "adapter"));
        let a = AppProfile {
            id: json::as_string(json::get(p, "id")),
            display_name: json::as_string(json::get(p, "name")),
            match_kind: match mk.as_str() {
                "full_path" => MatchKind::FullPath,
                "package_family" => MatchKind::PackageFamily,
                _ => MatchKind::ExeName,
            },
            match_value: json::as_string(json::get(p, "match_value")),
            enabled: json::as_bool(json::get(p, "enabled"), true),
            exclude_input: json::as_bool(json::get(p, "exclude"), false),
            vietnamese_enabled: json::get(p, "vietnamese_enabled").as_bool(),
            method: json::get(p, "method").as_str().and_then(method_from_id),
            teacher_enabled: json::get(p, "teacher_enabled").as_bool(),
            macro_enabled: json::get(p, "macro_enabled").as_bool(),
            speech_enabled: json::get(p, "speech_enabled").as_bool(),
            reopen_previous: json::get(p, "reopen_previous").as_bool(),
            tone_placement: json::get(p, "tone_placement")
                .as_str()
                .map(|t| if t == "modern" { TonePlacement::Modern } else { TonePlacement::Traditional }),
            adapter_mode: match ad.as_str() {
                "tsf" => AdapterMode::Tsf,
                "hook" => AdapterMode::Hook,
                "floating" => AdapterMode::Floating,
                "off" => AdapterMode::Off,
                _ => AdapterMode::Auto,
            },
            clipboard_output: json::as_bool(json::get(p, "clipboard_output"), false),
            compatibility_delay_ms: json::as_number(json::get(p, "delay_ms"), 0.0) as i32,
            notes: String::new(),
        };
        s.profiles.push(a);
    }
    Some(s)
}
