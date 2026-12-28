#pragma once

#include "common.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace wtfg {

struct AuditOptions {
    double warnFileMb = 10.0;
    double warnTotalMb = 50.0;
    std::size_t topN = 5;
};

struct LuaFile {
    std::string addon;     // filename without .lua
    std::string relPath;   // relative to WTF/
    std::uint64_t bytes = 0;
};

struct Audit {
    fs::path wtf;
    bool exists = false;
    std::uint64_t totalBytes = 0;
    std::uint64_t fileCount = 0;
    std::uint64_t luaCount = 0;
    std::vector<LuaFile> largestLua;                  // descending, up to topN
    std::map<std::string, std::uint64_t> coreFiles;   // rel path -> bytes, core settings files only
    std::vector<std::string> bloatWarnings;
    std::vector<std::string> integrityWarnings;       // always-suspicious damage
    std::vector<std::string> notes;                   // benign oddities (e.g. empty macros file)
};

// Core settings files whose sudden emptying signals a wipe.
bool isCoreFile(const std::string& filename);

Audit auditWtf(const fs::path& wtf, const AuditOptions& opt);

}  // namespace wtfg
