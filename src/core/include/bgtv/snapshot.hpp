#pragma once
// Immutable runtime snapshot published by the broker (bogotiengviet.exe) and read by input
// adapters. Versioned UTF-8 JSON; contains no secrets and no typing history.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "bgtv/input_engine.hpp"
#include "bgtv/profiles.hpp"
#include "bgtv/teacher_style.hpp"

namespace bgtv {

enum class ToggleHotkey { CtrlShift, AltZ, None };

struct RuntimeSnapshot {
    static constexpr int kFormatVersion = 1;
    std::uint64_t generation = 0;
    EngineOptions options;
    std::vector<MacroEntry> macros;  // MacroEntry::app_id holds the profile id for scoped entries
    std::vector<AppProfile> profiles;
    ToggleHotkey toggle = ToggleHotkey::CtrlShift;
    TeacherStyle teacher_style;  // suggestion-bar appearance (read by the TIP from RAM)
};

std::string snapshot_to_json(const RuntimeSnapshot& s);
// Returns nullopt for malformed JSON, unknown format or newer major version (refuse, don't guess).
std::optional<RuntimeSnapshot> snapshot_from_json(const std::string& utf8);

// Shared option (de)serialisation used by settings storage as well.
std::string options_to_json(const EngineOptions& o);
EngineOptions options_from_json(const std::string& utf8, const EngineOptions& defaults);

}  // namespace bgtv
