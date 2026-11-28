//! App profiles: identity matching and precedence (port of profiles.cpp).
//! Order: explicit exclusion -> full path / package family -> exe name -> defaults.
use crate::composer::Method;
use crate::engine::{EngineOptions, TonePlacement};

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Default)]
pub enum MatchKind {
    #[default]
    ExeName,
    FullPath,
    PackageFamily,
}
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Default)]
pub enum AdapterMode {
    #[default]
    Auto,
    Tsf,
    Hook,
    Floating,
    Off,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct AppProfile {
    pub id: String,
    pub display_name: String,
    pub match_kind: MatchKind,
    pub match_value: String,
    pub enabled: bool,
    pub exclude_input: bool,
    pub vietnamese_enabled: Option<bool>,
    pub method: Option<Method>,
    pub teacher_enabled: Option<bool>,
    pub macro_enabled: Option<bool>,
    pub speech_enabled: Option<bool>,
    pub reopen_previous: Option<bool>,
    pub tone_placement: Option<TonePlacement>,
    pub adapter_mode: AdapterMode,
    pub clipboard_output: bool,
    pub compatibility_delay_ms: i32,
    pub notes: String,
}

impl Default for AppProfile {
    fn default() -> Self {
        Self {
            id: String::new(),
            display_name: String::new(),
            match_kind: MatchKind::ExeName,
            match_value: String::new(),
            enabled: true,
            exclude_input: false,
            vietnamese_enabled: None,
            method: None,
            teacher_enabled: None,
            macro_enabled: None,
            speech_enabled: None,
            reopen_previous: None,
            tone_placement: None,
            adapter_mode: AdapterMode::Auto,
            clipboard_output: false,
            compatibility_delay_ms: 0,
            notes: String::new(),
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct AppIdentity {
    /// as reported by the OS
    pub full_path: String,
    /// file name component
    pub exe_name: String,
    /// empty for unpackaged apps
    pub package_family: String,
}

/// Lowercase, forward slashes normalised to backslashes. Used for match_key.
/// Lowercasing is ASCII-only, matching `towlower` in the "C" locale.
pub fn normalize_match_key(kind: MatchKind, v: &str) -> String {
    let mut s: String = v.chars().map(|c| if c == '/' { '\\' } else { c.to_ascii_lowercase() }).collect();
    if kind == MatchKind::ExeName {
        if let Some(pos) = s.rfind('\\') {
            s = s[pos + 1..].to_string();
        }
    }
    s
}

#[derive(Debug, Clone, Copy, Default)]
pub struct ResolvedProfile<'a> {
    /// most specific enabled match, if any
    pub profile: Option<&'a AppProfile>,
    pub excluded: bool,
}

pub fn resolve_profile<'a>(profiles: &'a [AppProfile], app: &AppIdentity) -> ResolvedProfile<'a> {
    let mut r = ResolvedProfile::default();
    let path = normalize_match_key(MatchKind::FullPath, &app.full_path);
    let exe = normalize_match_key(MatchKind::ExeName, if app.exe_name.is_empty() { &app.full_path } else { &app.exe_name });
    let pkg = normalize_match_key(MatchKind::PackageFamily, &app.package_family);
    let mut specific: Option<&AppProfile> = None;
    let mut by_exe: Option<&AppProfile> = None;
    for p in profiles {
        if !p.enabled {
            continue;
        }
        let key = normalize_match_key(p.match_kind, &p.match_value);
        let hit = match p.match_kind {
            MatchKind::FullPath => !path.is_empty() && key == path,
            MatchKind::PackageFamily => !pkg.is_empty() && key == pkg,
            MatchKind::ExeName => !exe.is_empty() && key == exe,
        };
        if !hit {
            continue;
        }
        if p.exclude_input {
            r.excluded = true; // explicit exclusion beats every override
        }
        if p.match_kind == MatchKind::ExeName {
            if by_exe.is_none() {
                by_exe = Some(p);
            }
        } else if specific.is_none() {
            specific = Some(p);
        }
    }
    r.profile = specific.or(by_exe);
    r
}

pub fn apply_profile(mut o: EngineOptions, p: Option<&AppProfile>) -> EngineOptions {
    let Some(p) = p else { return o };
    if let Some(v) = p.vietnamese_enabled {
        o.vietnamese_enabled = v;
    }
    if let Some(v) = p.method {
        o.method = v;
    }
    if let Some(v) = p.teacher_enabled {
        o.teacher_enabled = v;
    }
    if let Some(v) = p.macro_enabled {
        o.macro_enabled = v;
    }
    if let Some(v) = p.speech_enabled {
        o.speech_enabled = v;
    }
    if let Some(v) = p.reopen_previous {
        o.reopen_previous_owned_token = v;
    }
    if let Some(v) = p.tone_placement {
        o.tone_placement = v;
    }
    o
}

pub fn method_id(m: Method) -> &'static str {
    match m {
        Method::Telex => "telex",
        Method::Vni => "vni",
        Method::SimpleTelex => "simple_telex",
        Method::Viqr => "viqr",
    }
}

pub fn method_from_id(s: &str) -> Option<Method> {
    match s {
        "telex" => Some(Method::Telex),
        "vni" => Some(Method::Vni),
        "simple_telex" => Some(Method::SimpleTelex),
        "viqr" => Some(Method::Viqr),
        _ => None,
    }
}
