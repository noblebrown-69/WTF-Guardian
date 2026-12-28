#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace wtfg {

namespace fs = std::filesystem;

inline constexpr const char* kVersion = "0.1.0";

// Environment variable as UTF-8 (empty if unset).
std::string envUtf8(const char* name);

// Portable UTF-8 <-> path conversion (Windows paths are UTF-16 internally).
fs::path pathFromUtf8(std::string_view s);
std::string pathToUtf8(const fs::path& p);

// "7.4 MB", "344.0 KB", "512 B".
std::string humanBytes(std::uint64_t bytes);

// UTC stamps: "2026-12-28T20:39:45Z" and "20261228-203945".
std::string utcIsoNow();
std::string utcStampNow();
// Seconds since epoch for an ISO stamp; false if malformed.
bool parseUtcIso(const std::string& iso, std::int64_t& epoch);
std::int64_t nowEpoch();

std::string toLower(std::string s);
std::string trim(std::string s);

// True when the game client appears to be running (best effort).
bool wowIsRunning();

}  // namespace wtfg
