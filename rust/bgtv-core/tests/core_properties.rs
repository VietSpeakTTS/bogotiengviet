//! Deterministic property tests (port of tests/core/property_tests.cpp, reduced iteration counts;
//! the C++ uses std::mt19937 — here a fixed-seed xorshift, so the random inputs differ but every
//! property is the same). The latency micro-benchmark (B1) is not ported.
use bgtv_core::converter as convert;
use bgtv_core::vn_text::{self as text, Mod};
use bgtv_core::*;

struct Rng(u64);
impl Rng {
    fn next(&mut self) -> u32 {
        let mut x = self.0;
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        self.0 = x;
        (x >> 32) as u32
    }
}

fn u(s: &str) -> Vec<char> {
    s.chars().collect()
}

fn all_vn_letters() -> Vec<char> {
    let mut s = vec![];
    for b in ['a', 'e', 'i', 'o', 'u', 'y'] {
        for m in [Mod::None, Mod::Hat, Mod::Breve, Mod::Horn] {
            for t in 0..6 {
                for up in [false, true] {
                    if let Some(c) = text::compose(b, m, t, up) {
                        s.push(c);
                    }
                }
            }
        }
    }
    s.extend(u("đĐ"));
    s
}

#[test]
fn corpus_telex_vni() {
    let path = concat!(env!("CARGO_MANIFEST_DIR"), "/../../tests/fixtures/corpus_telex_vni.json");
    let root: serde_json::Value = serde_json::from_str(&std::fs::read_to_string(path).unwrap()).unwrap();
    let mut checked = 0;
    let mut fails = vec![];
    for w in root["words"].as_array().unwrap() {
        let a = w.as_array().unwrap();
        let want = u(a[0].as_str().unwrap());
        for col in 1..=2 {
            let keys = u(a[col].as_str().unwrap());
            if keys.is_empty() {
                continue;
            }
            let o = ComposerOptions { method: if col == 1 { Method::Telex } else { Method::Vni }, allow_final_k: true, ..Default::default() };
            let mut out = vec![];
            let mut t = TokenComposer::new();
            t.set_options(o);
            for c in keys {
                if c == ' ' {
                    out.extend(t.rendered());
                    out.push(' ');
                    t.reset();
                    continue;
                }
                t.push(c);
            }
            out.extend(t.rendered());
            checked += 1;
            if out != want {
                fails.push(format!("{} -> {} (want {})", a[col], out.iter().collect::<String>(), a[0]));
            }
        }
    }
    println!("corpus: {checked} inputs checked");
    assert!(checked > 0);
    assert!(fails.is_empty(), "corpus failures: {fails:?}");
}

// P1 determinism + P2 NFC output + P3 backspace removes exactly one grapheme.
#[test]
fn p1_p3_determinism_nfc_backspace() {
    let mut rng = Rng(20261128);
    let telex_keys = u("aeiouydwsfrxjzqtnghcmplbvkAEOWDS0123[] ");
    let vni_keys = u("aeiouydtnghcmpqA0123456789 ");
    let viqr_keys = u("aeiouydtnghcm^(+'`?~.0\\ ");
    for m in [Method::Telex, Method::Vni, Method::Viqr, Method::SimpleTelex] {
        let keys = match m {
            Method::Vni => &vni_keys,
            Method::Viqr => &viqr_keys,
            _ => &telex_keys,
        };
        for iter in 0..1500 {
            let o = ComposerOptions {
                method: m,
                quick_telex: iter % 3 == 0,
                protect_uppercase: iter % 5 == 0,
                spelling_check: iter % 7 != 0,
                ..Default::default()
            };
            let mut a = TokenComposer::new();
            let mut b = TokenComposer::new();
            a.set_options(o.clone());
            b.set_options(o);
            let n = 1 + rng.next() % 12;
            for _ in 0..n {
                let c = keys[rng.next() as usize % keys.len()];
                if c == ' ' || !a.accepts_key(c) {
                    continue;
                }
                a.push(c);
                b.push(c);
            }
            assert_eq!(a.rendered(), b.rendered(), "determinism");
            assert_eq!(text::to_nfc_vietnamese(&a.rendered()), a.rendered(), "output NFC");
            let before = a.rendered();
            if !before.is_empty() {
                a.backspace();
                let cut = text::last_grapheme_start(&before);
                assert_eq!(a.rendered(), before[..cut].to_vec(), "backspace removes exactly the last grapheme ({m:?})");
            }
        }
    }
}

// P4 fuzz with arbitrary scalars (combining marks, astral, controls): no crash, bounded.
#[test]
fn p4_fuzz_bounded() {
    let mut rng = Rng(0x9E3779B97F4A7C15);
    let telex_keys = u("aeiouydwsfrxjzqtnghcmplbvkAEOWDS0123[] ");
    let mut eng = InputEngine::new();
    for i in 0..50000u32 {
        let mut ev = InputEvent::default();
        let k = rng.next() % 10;
        if k < 6 {
            ev.kind = EventKind::Text;
            let c = match k {
                0 => char::from_u32(0x300 + rng.next() % 0x70).unwrap(),
                1 => char::from_u32(0x1F600 + rng.next() % 0x50).unwrap(),
                2 => char::from_u32(rng.next() % 0x20).unwrap(),
                _ => telex_keys[rng.next() as usize % telex_keys.len()],
            };
            ev.text = vec![c];
        } else if k == 6 {
            ev.kind = EventKind::Backspace;
        } else if k == 7 {
            ev.kind = EventKind::Boundary;
            ev.boundary = BoundaryKind::Space;
        } else if k == 8 {
            ev.kind = EventKind::FocusLost;
        } else {
            ev.kind = EventKind::Navigation;
        }
        let p = eng.prepare(&ev, &EmptyMacros);
        let status = if i % 13 == 0 { ApplyStatus::RejectedStaleContext } else { ApplyStatus::Applied };
        eng.resolve(&ApplyReceipt { plan_id: p.plan_id, status, ..Default::default() });
        assert!(eng.active_text().len() <= TokenComposer::MAX_RAW_EVENTS * 4 + 16, "token bounded");
    }
}

// P5 plan ids never reused after reset; duplicate/unknown receipts not accepted.
#[test]
fn p5_plan_ids_unique_duplicates_rejected() {
    let mut eng = InputEngine::new();
    let ev = InputEvent { kind: EventKind::Text, text: u("a"), ..Default::default() };
    let mut ids = vec![];
    for i in 0..100 {
        let p = eng.prepare(&ev, &EmptyMacros);
        ids.push(p.plan_id);
        if i % 2 == 1 {
            eng.reset();
        } else {
            eng.resolve(&ApplyReceipt { plan_id: p.plan_id, status: ApplyStatus::Applied, ..Default::default() });
        }
        let dup = eng.resolve(&ApplyReceipt { plan_id: p.plan_id, status: ApplyStatus::Applied, ..Default::default() });
        assert!(!dup.accepted, "duplicate receipt rejected");
    }
    ids.sort();
    ids.dedup();
    assert_eq!(ids.len(), 100, "plan ids unique");
}

// P6 stale receipt cannot clear a newer pending plan.
#[test]
fn p6_stale_receipt() {
    let mut eng = InputEngine::new();
    let ev = InputEvent { kind: EventKind::Text, text: u("a"), ..Default::default() };
    let p1 = eng.prepare(&ev, &EmptyMacros);
    let p2 = eng.prepare(&ev, &EmptyMacros); // supersedes p1
    let r1 = eng.resolve(&ApplyReceipt { plan_id: p1.plan_id, status: ApplyStatus::Failed, ..Default::default() });
    assert!(!r1.accepted, "superseded receipt ignored");
    assert!(eng.has_pending_plan(), "newer plan still pending");
    let r2 = eng.resolve(&ApplyReceipt { plan_id: p2.plan_id, status: ApplyStatus::Applied, ..Default::default() });
    assert!(r2.accepted, "newer plan resolves");
}

// P7 converter round trips over the whole Vietnamese repertoire.
#[test]
fn p7_converter_round_trips() {
    let all = all_vn_letters();
    assert_eq!(text::to_nfc_vietnamese(&text::to_nfd_vietnamese(&all)), all, "NFD->NFC round trip");
    let mut sample = all.clone();
    sample.extend(u(" Đường phố, 1.5? a.b \\ dd"));
    let v = convert::convert(&sample, convert::Encoding::UnicodeNFC, convert::Encoding::Viqr);
    let back = convert::convert(&v.text, convert::Encoding::Viqr, convert::Encoding::UnicodeNFC);
    assert_eq!(back.text, sample, "Unicode->VIQR->Unicode round trip");
    let t3 = convert::convert(&sample, convert::Encoding::UnicodeNFC, convert::Encoding::Tcvn3);
    assert_eq!(t3.status, convert::Status::Unsupported, "unverified TCVN3 reports Unsupported");
    for &c in &all {
        assert_eq!(text::to_upper_char(text::to_lower_char(c)), text::to_upper_char(c), "case fold stable");
    }
    assert_eq!(text::alias_key(&u("ĐC")), text::alias_key(&u("đc")), "alias key folds Đ");
    assert_eq!(text::alias_key(&text::to_nfd_vietnamese(&u("Việt"))), text::alias_key(&u("việt")), "alias key canonical");
}

// P8 teacher-bar appearance: presets, clamping, JSON round trip, contrast, hex.
#[test]
fn p8_teacher_style() {
    assert!(
        teacher_preset(TeacherPreset::Small).glyph_size == 18
            && teacher_preset(TeacherPreset::Standard).glyph_size == 28
            && teacher_preset(TeacherPreset::Learning).glyph_size == 42
            && teacher_preset(TeacherPreset::Huge).glyph_size == 64,
        "four presets 18/28/42/64 DIP"
    );
    let bad = TeacherStyle { glyph_size: 500, formula_size: 1, opacity: 5, radius: -3, font_family: String::new(), ..Default::default() };
    let c = clamp_teacher_style(bad);
    assert!(
        c.glyph_size == 72 && c.formula_size == 10 && c.opacity == 30 && c.radius == 0 && c.font_family == "Segoe UI",
        "clamped to limits"
    );
    let mut s = apply_teacher_preset(TeacherStyle::default(), TeacherPreset::Learning);
    s.glyph_color = 0x123456;
    s.font_family = "Times New Roman".into();
    s.bold = false;
    let back = teacher_style_from_json(&teacher_style_to_json(&s));
    assert!(back.glyph_color == 0x123456 && back.glyph_size == 42 && back.font_family == "Times New Roman" && !back.bold, "style JSON round trip");
    assert_eq!(teacher_style_from_json("{not json").glyph_size, 28, "corrupt style JSON falls back to defaults");
    assert!((contrast_ratio(0x000000, 0xFFFFFF) - 21.0).abs() < 0.01 && (contrast_ratio(0x777777, 0x777777) - 1.0).abs() < 1e-9);
    assert!(contrast_ratio(0xC60024, 0xFFF0F3) >= 4.5, "default glyph colour readable on default background");
    assert_eq!(parse_hex_color("#c60024"), Some(0xC60024));
    assert_eq!(parse_hex_color("fff"), Some(0xFFFFFF));
    assert_eq!(parse_hex_color("#12345"), None);
    let snap = RuntimeSnapshot { teacher_style: s, ..Default::default() };
    let sj = snapshot_from_json(&snapshot_to_json(&snap)).expect("snapshot parses");
    assert!(sj.teacher_style.glyph_size == 42 && sj.teacher_style.glyph_color == 0x123456, "style travels in the snapshot");
}

// Snapshot format: exact C++ key order / formatting, full round trip, refusal rules.
#[test]
fn snapshot_format_and_round_trip() {
    let def = options_to_json(&EngineOptions::default());
    assert_eq!(
        def,
        r#"{"method":"telex","tone_placement":"traditional","vietnamese_enabled":true,"repeated_modifier_escape":true,"spelling_check":true,"restore_invalid_on_commit":true,"free_mark_order":true,"teacher_enabled":true,"macro_enabled":true,"macro_with_digits":false,"macro_when_vietnamese_off":false,"macro_case_policy":"preserve_value","macro_trigger_space":true,"macro_trigger_enter":false,"macro_trigger_tab":false,"macro_trigger_punctuation":false,"undo_macro":false,"standalone_w_to_u":false,"bracket_shortcuts":false,"quick_telex":false,"auto_capitalize_sentence":false,"protect_uppercase_tokens":false,"allow_final_k":false,"speech_enabled":false,"reopen_previous_owned_token":false}"#
    );
    let mut snap = RuntimeSnapshot { generation: 42, toggle: ToggleHotkey::AltZ, ..Default::default() };
    snap.options.method = Method::Vni;
    snap.options.tone_placement = TonePlacement::Modern;
    snap.options.macro_case_policy = MacroCasePolicy::SmartCase;
    snap.macros.push(MacroEntry { alias: u("vn"), expansion: u("Việt Nam \"x\"\n"), trigger_mask: 5, adapt_case: true, ..Default::default() });
    snap.macros.push(MacroEntry { alias: u("ko"), expansion: u("không"), app_id: "p1".into(), enabled: false, ..Default::default() });
    snap.profiles.push(AppProfile {
        id: "p1".into(),
        display_name: "Word – Ứng dụng".into(),
        match_kind: MatchKind::FullPath,
        match_value: "C:\\Program Files\\winword.exe".into(),
        vietnamese_enabled: Some(false),
        method: Some(Method::Viqr),
        tone_placement: Some(TonePlacement::Traditional),
        adapter_mode: AdapterMode::Hook,
        compatibility_delay_ms: 15,
        ..Default::default()
    });
    let j = snapshot_to_json(&snap);
    assert!(j.starts_with(r#"{"format":"bgtv.snapshot","version":1,"generation":42,"toggle":"alt_z","options":{"method":"vni""#), "{j}");
    let back = snapshot_from_json(&j).expect("round trip");
    assert_eq!(back, snap);
    assert_eq!(snapshot_to_json(&back), j);
    // Refusals.
    assert!(snapshot_from_json("{").is_none());
    assert!(snapshot_from_json(r#"{"format":"other","version":1}"#).is_none());
    assert!(snapshot_from_json(r#"{"format":"bgtv.snapshot","version":2}"#).is_none());
    // Missing fields -> C++ defaults; BOM accepted; invalid macro rows skipped; triggers 0 -> space.
    let s = snapshot_from_json("\u{FEFF}{\"format\":\"bgtv.snapshot\",\"version\":1,\"macros\":[{\"alias\":\"\",\"expansion\":\"x\"},{\"alias\":\"a\",\"expansion\":\"b\",\"triggers\":0}],\"profiles\":[{}]}")
        .expect("minimal snapshot");
    assert_eq!(s.options, EngineOptions::default());
    assert_eq!(s.macros.len(), 1);
    assert_eq!(s.macros[0].trigger_mask, TRIG_SPACE);
    assert!(s.macros[0].enabled);
    assert_eq!(s.profiles[0].match_kind, MatchKind::ExeName);
    assert!(s.profiles[0].enabled && s.profiles[0].vietnamese_enabled.is_none());
    // options_from_json keeps defaults for missing/mistyped fields and on malformed input.
    let mut d = EngineOptions::default();
    d.quick_telex = true;
    assert_eq!(options_from_json("not json", &d), d);
    let o = options_from_json(r#"{"method":"bogus","spelling_check":"yes","undo_macro":true}"#, &d);
    assert!(o.quick_telex && o.undo_macro && o.spell_filter && o.method == Method::Telex);
}

/// Optional cross-check against a snapshot written by the C++ app:
/// set BGTV_SNAPSHOT_FILE=...\runtime\snapshot.json. Re-serialising must reproduce it byte for byte.
#[test]
fn snapshot_written_by_cpp_round_trips() {
    let Ok(path) = std::env::var("BGTV_SNAPSHOT_FILE") else { return };
    let data = std::fs::read_to_string(&path).expect("read snapshot");
    let s = snapshot_from_json(&data).expect("C++ snapshot parses");
    assert_eq!(snapshot_to_json(&s), data.trim_start_matches('\u{FEFF}'), "re-serialised snapshot differs");
}

#[test]
fn profiles_resolution() {
    let profiles = vec![
        AppProfile { id: "exe".into(), match_kind: MatchKind::ExeName, match_value: "WINWORD.EXE".into(), method: Some(Method::Vni), ..Default::default() },
        AppProfile { id: "path".into(), match_kind: MatchKind::FullPath, match_value: "c:/office/winword.exe".into(), ..Default::default() },
        AppProfile { id: "x".into(), match_kind: MatchKind::ExeName, match_value: "x\\winword.exe".into(), exclude_input: true, enabled: false, ..Default::default() },
    ];
    let app = AppIdentity { full_path: "C:\\Office\\WinWord.exe".into(), ..Default::default() };
    let r = resolve_profile(&profiles, &app);
    assert_eq!(r.profile.map(|p| p.id.as_str()), Some("path"));
    assert!(!r.excluded);
    let o = apply_profile(EngineOptions::default(), Some(&profiles[0]));
    assert_eq!(o.method, Method::Vni);
    assert_eq!(normalize_match_key(MatchKind::ExeName, "C:/A/B.EXE"), "b.exe");
}

#[test]
fn lexicon_loaded() {
    assert!(lexicon::english_size() > 1000, "english words: {}", lexicon::english_size());
    assert!(lexicon::vietnamese_size() > 300, "vietnamese syllables: {}", lexicon::vietnamese_size());
    assert!(lexicon::is_english_word(&u("Download")));
    assert!(lexicon::is_english_word(&u("chairs")));
    assert!(!lexicon::is_english_word(&u("nuts")) || lexicon::is_english_word(&u("nut")));
    assert!(lexicon::is_common_vietnamese(&u("Việt")) || lexicon::is_common_vietnamese(&u("thể")));
}
