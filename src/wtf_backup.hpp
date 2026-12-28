#pragma once

#include "common.hpp"
#include "wow_discover.hpp"
#include "wtf_audit.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace wtfg {

struct BackupOptions {
    fs::path backupDir;
    int keep = 5;
    bool force = false;
    AuditOptions audit;
};

struct Manifest {
    std::string name;          // snapshot folder name
    fs::path dir;
    std::string timestampUtc;
    std::string flavor;
    std::string sourcePath;
    std::uint64_t totalBytes = 0;
    std::uint64_t fileCount = 0;
    int coreFilesPresent = 0;
    bool healthy = true;
    bool valid = false;
};

enum class BackupStatus { Created, WipeGuardBlocked, Unchanged, Error };

struct BackupResult {
    BackupStatus status = BackupStatus::Error;
    std::string message;
    fs::path snapshot;
    int pruned = 0;
};

// Default backup root, outside any WTF/ folder.
fs::path defaultBackupDir();

std::vector<Manifest> listSnapshots(const fs::path& backupDir, const std::string& key);
std::vector<std::string> listBackupKeys(const fs::path& backupDir);

BackupResult backupFlavor(const Flavor& f, const BackupOptions& opt);

struct RestoreResult {
    bool ok = false;
    std::string message;
    fs::path preRestore;
};

RestoreResult restoreFlavor(const Flavor& f, const BackupOptions& opt, const std::string& which);

// state.ini helpers for --weekly.
bool readLastWeekly(const fs::path& backupDir, std::int64_t& epoch, std::string& iso);
bool writeLastWeekly(const fs::path& backupDir);

}  // namespace wtfg
