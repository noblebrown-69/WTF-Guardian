#include "wtf_audit.hpp"

#include <algorithm>
#include <fstream>

namespace wtfg {

bool isCoreFile(const std::string& filename) {
    const std::string n = toLower(filename);
    return n == "bindings-cache.wtf" || n == "macros-cache.txt" || n == "config-cache.wtf" ||
           n == "layout-local.txt" || n == "addons.txt" || n == "config.wtf" ||
           n == "edit-mode-cache-account.txt" || n == "edit-mode-cache-character.txt";
}

static std::string relUtf8(const fs::path& p, const fs::path& base) {
    std::error_code ec;
    fs::path r = fs::relative(p, base, ec);
    std::string s = pathToUtf8(ec ? p.filename() : r);
    std::replace(s.begin(), s.end(), '\\', '/');
    return s;
}

// Scan a SavedVariables .lua file for embedded NUL bytes (a classic sign of a
// truncated / half-written file after a crash). Reads at most 64 MB.
static bool hasNulBytes(const fs::path& p, std::uint64_t size) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;
    std::vector<char> buf(64 * 1024);
    std::uint64_t read = 0;
    const std::uint64_t cap = 64ull * 1024 * 1024;
    while (in && read < cap && read < size) {
        in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        const std::streamsize n = in.gcount();
        if (n <= 0) break;
        if (std::find(buf.begin(), buf.begin() + n, '\0') != buf.begin() + n) return true;
        read += static_cast<std::uint64_t>(n);
    }
    return false;
}

Audit auditWtf(const fs::path& wtf, const AuditOptions& opt) {
    Audit a;
    a.wtf = wtf;
    std::error_code ec;
    a.exists = fs::is_directory(wtf, ec);
    if (!a.exists) {
        a.integrityWarnings.push_back("WTF/ directory is missing");
        return a;
    }

    std::vector<LuaFile> luas;
    std::map<std::string, std::uint64_t> bakSizes;  // rel path of "x.lua" -> size of "x.lua.bak"
    struct LuaEntry { fs::path path; std::string rel; std::uint64_t size; };
    std::vector<LuaEntry> luaEntries;

    fs::recursive_directory_iterator it(wtf, fs::directory_options::skip_permission_denied, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        std::error_code sec;
        if (it->is_symlink(sec)) continue;  // never follow links: no loops, no escapes
        if (!it->is_regular_file(sec)) continue;
        const std::uint64_t size = it->file_size(sec);
        if (sec) continue;
        const fs::path& p = it->path();
        const std::string fname = pathToUtf8(p.filename());
        const std::string lower = toLower(fname);
        const std::string rel = relUtf8(p, wtf);

        ++a.fileCount;
        a.totalBytes += size;

        if (isCoreFile(fname)) a.coreFiles[rel] = size;

        if (lower.size() > 4 && lower.compare(lower.size() - 4, 4, ".lua") == 0) {
            ++a.luaCount;
            luaEntries.push_back({p, rel, size});
        } else if (lower.size() > 8 && lower.compare(lower.size() - 8, 8, ".lua.bak") == 0) {
            bakSizes[rel.substr(0, rel.size() - 4)] = size;
        }
    }

    if (a.fileCount == 0) a.integrityWarnings.push_back("WTF/ is empty (no files)");

    for (const auto& le : luaEntries) {
        LuaFile lf;
        lf.relPath = le.rel;
        lf.bytes = le.size;
        std::string base = pathToUtf8(le.path.filename());
        lf.addon = base.substr(0, base.size() - 4);
        luas.push_back(lf);

        if (le.size == 0) {
            auto bak = bakSizes.find(le.rel);
            if (bak != bakSizes.end() && bak->second > 0)
                a.integrityWarnings.push_back(le.rel + " is 0 bytes but its .bak copy has " +
                                              humanBytes(bak->second) + " (SavedVariables wiped)");
            else
                a.integrityWarnings.push_back(le.rel + " is 0 bytes (empty SavedVariables file)");
        } else if (hasNulBytes(le.path, le.size)) {
            a.integrityWarnings.push_back(le.rel + " contains NUL bytes (truncated or corrupt)");
        }
    }

    for (const auto& [rel, size] : a.coreFiles) {
        if (size != 0) continue;
        const std::string fname = toLower(pathToUtf8(pathFromUtf8(rel).filename()));
        // An empty macros file is normal when no macros are saved; only a change
        // from non-empty (checked against backups) signals a wipe.
        if (fname == "macros-cache.txt")
            a.notes.push_back(rel + " is 0 bytes (normal if no macros are saved)");
        else
            a.integrityWarnings.push_back(rel + " is 0 bytes (core settings file emptied)");
    }

    const double mb = 1024.0 * 1024.0;
    for (const auto& lf : luas) {
        if (static_cast<double>(lf.bytes) >= opt.warnFileMb * mb)
            a.bloatWarnings.push_back(lf.addon + " (" + lf.relPath + ") is " + humanBytes(lf.bytes) +
                                      ", at or above the " + std::to_string(static_cast<int>(opt.warnFileMb)) +
                                      " MB per-file threshold");
    }
    if (static_cast<double>(a.totalBytes) >= opt.warnTotalMb * mb)
        a.bloatWarnings.push_back("WTF/ totals " + humanBytes(a.totalBytes) + ", at or above the " +
                                  std::to_string(static_cast<int>(opt.warnTotalMb)) + " MB threshold");

    std::sort(luas.begin(), luas.end(), [](const LuaFile& x, const LuaFile& y) {
        if (x.bytes != y.bytes) return x.bytes > y.bytes;
        return x.relPath < y.relPath;
    });
    if (luas.size() > opt.topN) luas.resize(opt.topN);
    a.largestLua = std::move(luas);
    return a;
}

}  // namespace wtfg
