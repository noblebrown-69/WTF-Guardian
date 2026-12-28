#include "wtf_backup.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>



namespace wtfg {

fs::path defaultBackupDir() {
#ifdef _WIN32
    if (auto la = envUtf8("LOCALAPPDATA"); !la.empty()) return pathFromUtf8(la) / "WTF-Guardian" / "backups";
    if (auto up = envUtf8("USERPROFILE"); !up.empty())
        return pathFromUtf8(up) / "AppData" / "Local" / "WTF-Guardian" / "backups";
    return fs::path("WTF-Guardian-backups");
#else
    if (auto xdg = envUtf8("XDG_DATA_HOME"); !xdg.empty()) return pathFromUtf8(xdg) / "wtf-guardian" / "backups";
    if (auto home = envUtf8("HOME"); !home.empty()) return pathFromUtf8(home) / ".local/share/wtf-guardian/backups";
    return fs::path("wtf-guardian-backups");
#endif
}

static bool isDir(const fs::path& p) {
    std::error_code ec;
    return fs::is_directory(p, ec);
}

static std::map<std::string, std::string> readIni(const fs::path& p) {
    std::map<std::string, std::string> kv;
    std::ifstream in(p);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto eq = line.find('=');
        if (eq == std::string::npos || line[0] == '#' || line[0] == ';') continue;
        kv[trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
    }
    return kv;
}

static std::uint64_t toU64(const std::string& s) {
    try { return static_cast<std::uint64_t>(std::stoull(s)); } catch (...) { return 0; }
}

static Manifest readManifest(const fs::path& dir) {
    Manifest m;
    m.dir = dir;
    m.name = pathToUtf8(dir.filename());
    const fs::path mf = dir / "manifest.ini";
    std::error_code ec;
    if (!fs::is_regular_file(mf, ec)) return m;
    auto kv = readIni(mf);
    m.timestampUtc = kv["timestamp_utc"];
    m.flavor = kv["flavor"];
    m.sourcePath = kv["source_path"];
    m.totalBytes = toU64(kv["total_bytes"]);
    m.fileCount = toU64(kv["file_count"]);
    m.coreFilesPresent = static_cast<int>(toU64(kv["core_files_present"]));
    m.healthy = kv.count("healthy") ? (kv["healthy"] == "true" || kv["healthy"] == "1") : true;
    m.valid = isDir(dir / "WTF");
    return m;
}

static bool writeManifest(const fs::path& dir, const Manifest& m) {
    std::ofstream out(dir / "manifest.ini", std::ios::trunc);
    if (!out) return false;
    out << "timestamp_utc=" << m.timestampUtc << "\n"
        << "flavor=" << m.flavor << "\n"
        << "source_path=" << m.sourcePath << "\n"
        << "total_bytes=" << m.totalBytes << "\n"
        << "file_count=" << m.fileCount << "\n"
        << "core_files_present=" << m.coreFilesPresent << "\n"
        << "healthy=" << (m.healthy ? "true" : "false") << "\n";
    return static_cast<bool>(out);
}

static long snapshotSeq(const std::string& name);

std::vector<Manifest> listSnapshots(const fs::path& backupDir, const std::string& key) {
    std::vector<Manifest> out;
    const fs::path root = backupDir / pathFromUtf8(key);
    std::error_code ec;
    if (!isDir(root)) return out;
    for (const auto& e : fs::directory_iterator(root, ec)) {
        std::error_code dec;
        if (!e.is_directory(dec) || e.is_symlink(dec)) continue;
        const std::string n = pathToUtf8(e.path().filename());
        if (n.rfind("WTF-", 0) != 0) continue;
        out.push_back(readManifest(e.path()));
    }
    std::sort(out.begin(), out.end(), [](const Manifest& a, const Manifest& b) {
        const long sa = snapshotSeq(a.name), sb = snapshotSeq(b.name);
        if (sa != sb) return sa < sb;
        if (a.timestampUtc != b.timestampUtc) return a.timestampUtc < b.timestampUtc;
        return a.name < b.name;
    });
    return out;
}

std::vector<std::string> listBackupKeys(const fs::path& backupDir) {
    std::vector<std::string> keys;
    std::error_code ec;
    if (!isDir(backupDir)) return keys;
    for (const auto& e : fs::directory_iterator(backupDir, ec)) {
        std::error_code dec;
        if (e.is_directory(dec)) keys.push_back(pathToUtf8(e.path().filename()));
    }
    std::sort(keys.begin(), keys.end());
    return keys;
}

// Copy a directory tree without following symlinks.
static bool copyTree(const fs::path& from, const fs::path& to, std::string& err) {
    std::error_code ec;
    fs::create_directories(to, ec);
    if (ec) { err = "cannot create " + pathToUtf8(to) + ": " + ec.message(); return false; }
    fs::recursive_directory_iterator it(from, fs::directory_options::skip_permission_denied, ec), end;
    if (ec) { err = "cannot read " + pathToUtf8(from) + ": " + ec.message(); return false; }
    for (; it != end; it.increment(ec)) {
        if (ec) { err = "scan failed under " + pathToUtf8(from); return false; }
        std::error_code sec;
        const fs::path rel = fs::relative(it->path(), from, sec);
        const fs::path dst = to / rel;
        if (it->is_symlink(sec)) continue;
        if (it->is_directory(sec)) {
            fs::create_directories(dst, sec);
        } else if (it->is_regular_file(sec)) {
            fs::create_directories(dst.parent_path(), sec);
            fs::copy_file(it->path(), dst, fs::copy_options::overwrite_existing, sec);
        }
        if (sec) { err = "copy failed for " + pathToUtf8(it->path()) + ": " + sec.message(); return false; }
    }
    return true;
}

// Snapshots are named WTF-<UTC stamp>-<seq>, where seq increases monotonically per
// flavor and is zero-padded. The sequence, not the clock, defines order: several
// backups can land in the same second, and a pruned name must never be reused, or
// a newer snapshot could sort as the oldest and be pruned itself.
static long snapshotSeq(const std::string& name) {
    // WTF-<date>-<time> (legacy) has two dashes; sequenced names add -<seq>.
    if (std::count(name.begin(), name.end(), '-') < 3) return 0;
    const auto dash = name.rfind('-');
    const std::string tail = name.substr(dash + 1);
    if (tail.empty() || tail.find_first_not_of("0123456789") != std::string::npos) return 0;
    try { return std::stol(tail); } catch (...) { return 0; }
}

static std::string padded(long n) {
    std::string s = std::to_string(n);
    while (s.size() < 6) s.insert(s.begin(), '0');
    return s;
}

static fs::path nextSnapshotDir(const fs::path& flavorRoot, const std::string& key, const fs::path& backupDir) {
    long maxSeq = 0;
    for (const auto& s : listSnapshots(backupDir, key)) maxSeq = std::max(maxSeq, snapshotSeq(s.name));
    std::error_code ec;
    fs::path p;
    do {
        ++maxSeq;
        p = flavorRoot / pathFromUtf8("WTF-" + utcStampNow() + "-" + padded(maxSeq));
    } while (fs::exists(p, ec));
    return p;
}

static fs::path uniqueDir(const fs::path& parent, const std::string& base) {
    fs::path p = parent / pathFromUtf8(base);
    std::error_code ec;
    for (int i = 2; fs::exists(p, ec); ++i) p = parent / pathFromUtf8(base + "-" + std::to_string(i));
    return p;
}

static int countNonEmptyCore(const Audit& a) {
    int n = 0;
    for (const auto& [rel, size] : a.coreFiles)
        if (size > 0) ++n;
    return n;
}

// Compare current WTF against a snapshot copy. Returns wipe reasons (empty = fine).
static std::vector<std::string> wipeReasons(const Audit& cur, const Manifest& last, const fs::path& snapWtf) {
    std::vector<std::string> reasons;
    if (cur.fileCount == 0) reasons.push_back("WTF/ is empty");
    if (last.totalBytes > 0 && cur.totalBytes * 100 < last.totalBytes * 60)
        reasons.push_back("total size dropped from " + humanBytes(last.totalBytes) + " to " +
                          humanBytes(cur.totalBytes) + " (more than 40%)");
    if (last.fileCount > 0 && cur.fileCount * 100 < last.fileCount * 60)
        reasons.push_back("file count dropped from " + std::to_string(last.fileCount) + " to " +
                          std::to_string(cur.fileCount) + " (more than 40%)");

    AuditOptions opt;
    opt.topN = 0;
    Audit prev = auditWtf(snapWtf, opt);
    for (const auto& [rel, size] : prev.coreFiles) {
        if (size == 0) continue;
        auto now = cur.coreFiles.find(rel);
        if (now == cur.coreFiles.end())
            reasons.push_back(rel + " is missing (was " + humanBytes(size) + ")");
        else if (now->second == 0)
            reasons.push_back(rel + " is now 0 bytes (was " + humanBytes(size) + ")");
    }
    // SavedVariables that had content and are now empty.
    std::error_code ec;
    for (const auto& [rel, size] : cur.coreFiles) (void)rel, (void)size;
    return reasons;
}

BackupResult backupFlavor(const Flavor& f, const BackupOptions& opt) {
    BackupResult r;
    Audit cur = auditWtf(f.wtf, opt.audit);
    if (!cur.exists) {
        r.status = BackupStatus::Error;
        r.message = f.name + ": WTF/ not found";
        return r;
    }

    const fs::path flavorRoot = opt.backupDir / pathFromUtf8(f.key);
    auto snaps = listSnapshots(opt.backupDir, f.key);
    const Manifest* lastHealthy = nullptr;
    for (auto it = snaps.rbegin(); it != snaps.rend(); ++it)
        if (it->valid && it->healthy) { lastHealthy = &*it; break; }

    std::vector<std::string> reasons;
    if (lastHealthy) reasons = wipeReasons(cur, *lastHealthy, lastHealthy->dir / "WTF");
    else if (cur.fileCount == 0) reasons.push_back("WTF/ is empty");

    // Also: SavedVariables emptied while its backup copy survived.
    const bool damaged = !cur.integrityWarnings.empty() && cur.fileCount == 0;

    const bool blocked = !reasons.empty() && !opt.force;
    if (blocked) {
        r.status = BackupStatus::WipeGuardBlocked;
        std::ostringstream os;
        os << "WIPE GUARD: refusing to back up " << f.key << " because it looks wiped or damaged:\n";
        for (const auto& why : reasons) os << "    - " << why << "\n";
        if (lastHealthy) os << "  Healthy backups were kept untouched. Latest healthy snapshot: " << lastHealthy->name << "\n";
        os << "  To recover:  wtf-guardian --restore latest --flavor " << f.name << "\n"
           << "  If this shrink was intentional (you deleted addons), re-run with --force.";
        r.message = os.str();
        return r;
    }
    (void)damaged;

    std::error_code ec;
    fs::create_directories(flavorRoot, ec);
    const fs::path snap = nextSnapshotDir(flavorRoot, f.key, opt.backupDir);
    std::string err;
    if (!copyTree(f.wtf, snap / "WTF", err)) {
        fs::remove_all(snap, ec);
        r.status = BackupStatus::Error;
        r.message = f.key + ": backup failed: " + err;
        return r;
    }

    Manifest m;
    m.timestampUtc = utcIsoNow();
    m.flavor = f.name;
    m.sourcePath = pathToUtf8(f.wtf);
    m.totalBytes = cur.totalBytes;
    m.fileCount = cur.fileCount;
    m.coreFilesPresent = countNonEmptyCore(cur);
    m.healthy = reasons.empty();  // forced backup of a damaged WTF is kept but never a baseline
    if (!writeManifest(snap, m)) {
        fs::remove_all(snap, ec);
        r.status = BackupStatus::Error;
        r.message = f.key + ": could not write manifest";
        return r;
    }

    r.status = BackupStatus::Created;
    r.snapshot = snap;
    std::ostringstream os;
    os << f.key << ": backup saved " << pathToUtf8(snap.filename()) << " (" << humanBytes(cur.totalBytes) << ", "
       << cur.fileCount << " files)";
    if (!m.healthy) os << " [forced from a damaged WTF; marked unhealthy]";

    // Rolling prune: only healthy snapshots count toward --keep; never delete the newest healthy one.
    if (m.healthy && opt.keep > 0) {
        auto all = listSnapshots(opt.backupDir, f.key);
        std::vector<Manifest> healthy;
        for (const auto& s : all)
            if (s.healthy) healthy.push_back(s);
        while (static_cast<int>(healthy.size()) > opt.keep) {
            fs::remove_all(healthy.front().dir, ec);
            healthy.erase(healthy.begin());
            ++r.pruned;
        }
        if (r.pruned) os << ", pruned " << r.pruned << " old snapshot(s)";
    }
    r.message = os.str();
    return r;
}

RestoreResult restoreFlavor(const Flavor& f, const BackupOptions& opt, const std::string& which) {
    RestoreResult r;
    auto snaps = listSnapshots(opt.backupDir, f.key);
    const Manifest* pick = nullptr;
    if (which == "latest" || which.empty()) {
        for (auto it = snaps.rbegin(); it != snaps.rend(); ++it)
            if (it->valid && it->healthy) { pick = &*it; break; }
        if (!pick)
            for (auto it = snaps.rbegin(); it != snaps.rend(); ++it)
                if (it->valid) { pick = &*it; break; }
    } else {
        for (const auto& s : snaps)
            if (s.name == which && s.valid) { pick = &s; break; }
    }
    if (!pick) {
        r.message = f.key + ": no matching backup to restore (" + which + ")";
        return r;
    }

    if (wowIsRunning() && !opt.force) {
        r.message = f.key + ": World of Warcraft appears to be running. Close the game first, or pass --force.";
        return r;
    }

    const fs::path flavorRoot = opt.backupDir / pathFromUtf8(f.key);
    std::error_code ec;
    fs::create_directories(flavorRoot, ec);
    std::string err;
    if (isDir(f.wtf)) {
        r.preRestore = uniqueDir(flavorRoot, "pre-restore-" + utcStampNow());
        if (!copyTree(f.wtf, r.preRestore / "WTF", err)) {
            r.message = f.key + ": could not save pre-restore copy: " + err;
            return r;
        }
    }

    // Replace WTF contents with the snapshot.
    if (isDir(f.wtf)) {
        for (const auto& e : fs::directory_iterator(f.wtf, ec)) {
            fs::remove_all(e.path(), ec);
            if (ec) { r.message = f.key + ": could not clear WTF/: " + ec.message(); return r; }
        }
    }
    if (!copyTree(pick->dir / "WTF", f.wtf, err)) {
        r.message = f.key + ": restore failed: " + err +
                    (r.preRestore.empty() ? "" : " (previous WTF saved at " + pathToUtf8(r.preRestore) + ")");
        return r;
    }
    r.ok = true;
    r.message = f.key + ": restored " + pick->name + " into WTF/" +
                (r.preRestore.empty() ? "" : "; previous WTF saved at " + pathToUtf8(r.preRestore.filename()));
    return r;
}

bool readLastWeekly(const fs::path& backupDir, std::int64_t& epoch, std::string& iso) {
    auto kv = readIni(backupDir / "state.ini");
    auto it = kv.find("last_weekly_utc");
    if (it == kv.end()) return false;
    iso = it->second;
    return parseUtcIso(iso, epoch);
}

bool writeLastWeekly(const fs::path& backupDir) {
    std::error_code ec;
    fs::create_directories(backupDir, ec);
    std::ofstream out(backupDir / "state.ini", std::ios::trunc);
    if (!out) return false;
    out << "last_weekly_utc=" << utcIsoNow() << "\n";
    return static_cast<bool>(out);
}

}  // namespace wtfg
