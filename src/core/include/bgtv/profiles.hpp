#pragma once
// App profiles: identity matching and precedence. Pure C++ (testable without Windows).
// Order: explicit exclusion -> full path / package family -> exe name -> defaults.
#include <optional>
#include <string>
#include <vector>

#include "bgtv/input_engine.hpp"

namespace bgtv {

enum class MatchKind { ExeName, FullPath, PackageFamily };
enum class AdapterMode { Auto, Tsf, Hook, Floating, Off };

struct AppProfile {
    std::string id;
    std::wstring display_name;
    MatchKind match_kind = MatchKind::ExeName;
    std::wstring match_value;
    bool enabled = true;
    bool exclude_input = false;
    std::optional<bool> vietnamese_enabled;
    std::optional<Method> method;
    std::optional<bool> teacher_enabled;
    std::optional<bool> macro_enabled;
    std::optional<bool> speech_enabled;
    std::optional<bool> reopen_previous;
    std::optional<TonePlacement> tone_placement;
    AdapterMode adapter_mode = AdapterMode::Auto;
    bool clipboard_output = false;
    int compatibility_delay_ms = 0;
    std::wstring notes;
};

struct AppIdentity {
    std::wstring full_path;       // as reported by the OS
    std::wstring exe_name;        // file name component
    std::wstring package_family;  // empty for unpackaged apps
};

// Lowercase, forward slashes normalised to backslashes. Used for match_key.
std::wstring normalize_match_key(MatchKind kind, const std::wstring& value);

struct ResolvedProfile {
    const AppProfile* profile = nullptr;  // most specific enabled match, if any
    bool excluded = false;
};

ResolvedProfile resolve_profile(const std::vector<AppProfile>& profiles, const AppIdentity& app);
EngineOptions apply_profile(EngineOptions base, const AppProfile* p);

const char* method_id(Method m);
std::optional<Method> method_from_id(const std::string& s);

}  // namespace bgtv
