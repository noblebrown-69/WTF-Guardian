#include "common.hpp"
#include "wow_discover.hpp"
#include "wtf_audit.hpp"
#include "wtf_backup.hpp"

#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

using namespace wtfg;

namespace {

struct Options {
    bool check = false, backup = false, list = false, weekly = false, selfTest = false;
    bool help = false, version = false, force = false;
    std::string restore;  // empty = not requested
    std::string wowRoot, flavor = "all", backupDir;
    bool flavorSet = false;
    int keep = 5;
    int intervalDays = 7;
    AuditOptions audit;
};

void printHelp() {
    std::cout <<
        "wtf-guardian " << kVersion << " - World of Warcraft WTF bloat scanner and rolling backup\n\n"
        "Usage: wtf-guardian [command] [options]\n\n"
        "Commands:\n"
        "  --check                 Audit WTF/ for bloat and damage (default)\n"
        "  --backup                Snapshot WTF/ (wipe guard refuses if it looks wiped)\n"
        "  --list-backups          List stored snapshots per flavor\n"
        "  --restore <latest|id>   Restore a snapshot (current WTF/ is saved first)\n"
        "  --weekly                Run --check and --backup if the interval has passed\n"
        "  --self-test             Run built-in tests in a temporary directory\n"
        "  --version               Print version\n"
        "  --help                  Show this help\n\n"
        "Options:\n"
        "  --wow-root <path>       WoW install, flavor folder, or Wine/Proton prefix\n"
        "  --flavor <name|all>     e.g. _forever_, retail, _classic_era_ (default: all)\n"
        "  --backup-dir <path>     Where snapshots live (default: per-user data dir)\n"
        "  --keep <N>              Healthy snapshots to keep per flavor (default: 5)\n"
        "  --interval-days <N>     --weekly interval (default: 7)\n"
        "  --warn-file-mb <MB>     Flag a SavedVariables file this large (default: 10)\n"
        "  --warn-total-mb <MB>    Flag WTF/ this large in total (default: 50)\n"
        "  --force                 Override the wipe guard / restore while the game runs\n";
}

bool parseArgs(int argc, char** argv, Options& o, std::string& err) {
    auto need = [&](int& i, const char* flag, std::string& dst) {
        if (i + 1 >= argc) { err = std::string(flag) + " needs a value"; return false; }
        dst = argv[++i];
        return true;
    };
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        std::string v;
        if (a == "--check") o.check = true;
        else if (a == "--backup") o.backup = true;
        else if (a == "--list-backups") o.list = true;
        else if (a == "--weekly") o.weekly = true;
        else if (a == "--self-test") o.selfTest = true;
        else if (a == "--help" || a == "-h") o.help = true;
        else if (a == "--version" || a == "-V") o.version = true;
        else if (a == "--force") o.force = true;
        else if (a == "--restore") { if (!need(i, "--restore", o.restore)) return false; }
        else if (a == "--wow-root") { if (!need(i, "--wow-root", o.wowRoot)) return false; }
        else if (a == "--flavor") { if (!need(i, "--flavor", o.flavor)) return false; o.flavorSet = true; }
        else if (a == "--backup-dir") { if (!need(i, "--backup-dir", o.backupDir)) return false; }
        else if (a == "--keep") { if (!need(i, "--keep", v)) return false; o.keep = std::atoi(v.c_str()); }
        else if (a == "--interval-days") { if (!need(i, "--interval-days", v)) return false; o.intervalDays = std::atoi(v.c_str()); }
        else if (a == "--warn-file-mb") { if (!need(i, "--warn-file-mb", v)) return false; o.audit.warnFileMb = std::atof(v.c_str()); }
        else if (a == "--warn-total-mb") { if (!need(i, "--warn-total-mb", v)) return false; o.audit.warnTotalMb = std::atof(v.c_str()); }
        else { err = "unknown option: " + a; return false; }
    }
    if (o.keep < 1) { err = "--keep must be at least 1"; return false; }
    return true;
}

// If --wow-root names one flavor folder and --flavor was not given, use just that flavor.
std::string effectiveFlavor(const Options& o) {
    if (o.flavorSet || o.wowRoot.empty()) return o.flavor;
    fs::path p = pathFromUtf8(o.wowRoot);
    std::string base = pathToUtf8(p.filename());
    if (base.empty()) base = pathToUtf8(p.parent_path().filename());
    if (base == "WTF") base = pathToUtf8(p.parent_path().filename());
    if (base.size() >= 3 && base.front() == '_' && base.back() == '_') return base;
    // root/WTF case: filename WTF, parent flavor
    return o.flavor;
}

std::vector<Flavor> resolveFlavors(const Options& o, bool quiet = false) {
    auto all = discoverFlavors(o.wowRoot);
    auto sel = selectFlavors(all, effectiveFlavor(o));
    if (sel.empty() && !quiet) {
        std::cout << "No World of Warcraft WTF/ folders found";
        if (!o.wowRoot.empty()) std::cout << " under the given --wow-root";
        std::cout << ".\nTry: wtf-guardian --wow-root <path to World of Warcraft>\n";
    }
    return sel;
}

BackupOptions backupOptions(const Options& o) {
    BackupOptions b;
    b.backupDir = o.backupDir.empty() ? defaultBackupDir() : pathFromUtf8(o.backupDir);
    b.keep = o.keep;
    b.force = o.force;
    b.audit = o.audit;
    return b;
}

void printAudit(const Flavor& f, const Audit& a) {
    std::cout << "== " << f.key << "\n";
    std::cout << "   WTF: " << pathToUtf8(f.wtf) << "\n";
    std::cout << "   size " << humanBytes(a.totalBytes) << ", " << a.fileCount << " files, "
              << a.luaCount << " SavedVariables .lua, " << a.coreFiles.size() << " core settings files\n";
    if (!a.largestLua.empty()) {
        std::cout << "   largest SavedVariables:\n";
        for (const auto& lf : a.largestLua)
            std::cout << "     " << humanBytes(lf.bytes) << "  " << lf.addon << "\n";
    }
    for (const auto& w : a.bloatWarnings) std::cout << "   BLOAT: " << w << "\n";
    for (const auto& w : a.integrityWarnings) std::cout << "   DAMAGE: " << w << "\n";
    for (const auto& n : a.notes) std::cout << "   note: " << n << "\n";
    if (a.bloatWarnings.empty() && a.integrityWarnings.empty()) std::cout << "   OK: no bloat or damage detected\n";
}

int cmdCheck(const Options& o, bool tip) {
    auto flavors = resolveFlavors(o);
    int issues = 0;
    for (const auto& f : flavors) {
        Audit a = auditWtf(f.wtf, o.audit);
        printAudit(f, a);
        issues += static_cast<int>(a.bloatWarnings.size() + a.integrityWarnings.size());
    }
    if (tip && !flavors.empty())
        std::cout << "\nTip: wtf-guardian --backup saves a snapshot now; --weekly does it on a schedule.\n";
    return flavors.empty() ? 1 : (issues ? 0 : 0);
}

int cmdBackup(const Options& o) {
    auto flavors = resolveFlavors(o);
    if (flavors.empty()) return 1;
    auto b = backupOptions(o);
    int rc = 0;
    for (const auto& f : flavors) {
        auto r = backupFlavor(f, b);
        std::cout << r.message << "\n";
        if (r.status == BackupStatus::WipeGuardBlocked) rc = 2;
        else if (r.status == BackupStatus::Error && rc == 0) rc = 1;
    }
    return rc;
}

int cmdList(const Options& o) {
    auto b = backupOptions(o);
    auto keys = listBackupKeys(b.backupDir);
    std::cout << "Backups in " << pathToUtf8(b.backupDir) << "\n";
    if (keys.empty()) { std::cout << "  (none yet)\n"; return 0; }
    const std::string want = normalizeFlavor(effectiveFlavor(o));
    for (const auto& k : keys) {
        if (want != "all" && k != want && k.rfind(want + "-", 0) != 0) continue;
        auto snaps = listSnapshots(b.backupDir, k);
        std::cout << "== " << k << " (" << snaps.size() << " snapshot(s))\n";
        for (const auto& s : snaps)
            std::cout << "   " << s.name << "  " << s.timestampUtc << "  " << humanBytes(s.totalBytes) << "  "
                      << s.fileCount << " files  " << (s.healthy ? "healthy" : "UNHEALTHY")
                      << (s.valid ? "" : "  (incomplete)") << "\n";
        std::error_code ec;
        int pre = 0;
        for (const auto& e : fs::directory_iterator(b.backupDir / pathFromUtf8(k), ec))
            if (pathToUtf8(e.path().filename()).rfind("pre-restore-", 0) == 0) ++pre;
        if (pre) std::cout << "   +" << pre << " pre-restore safety copy(ies)\n";
    }
    return 0;
}

int cmdRestore(const Options& o) {
    auto flavors = resolveFlavors(o);
    if (flavors.empty()) return 1;
    if (flavors.size() > 1) {
        std::cout << "Several flavors found; choose one with --flavor <name>:\n";
        for (const auto& f : flavors) std::cout << "  " << f.key << "\n";
        return 1;
    }
    auto r = restoreFlavor(flavors.front(), backupOptions(o), o.restore);
    std::cout << r.message << "\n";
    return r.ok ? 0 : 1;
}

int cmdWeekly(const Options& o) {
    auto b = backupOptions(o);
    std::int64_t last = 0;
    std::string iso;
    if (readLastWeekly(b.backupDir, last, iso)) {
        const std::int64_t elapsed = nowEpoch() - last;
        const std::int64_t interval = static_cast<std::int64_t>(o.intervalDays) * 86400;
        if (elapsed < interval) {
            std::cout << "Up to date: last weekly run " << iso << " (" << (elapsed / 86400) << " day(s) ago, interval "
                      << o.intervalDays << ").\n";
            return 0;
        }
    }
    int rc = cmdCheck(o, false);
    int rb = cmdBackup(o);
    if (rb == 2) return 2;  // wipe guard: do not mark the week as done
    if (rb != 0 && rc == 0) rc = rb;
    if (rb == 0) writeLastWeekly(b.backupDir);
    return rc;
}

}  // namespace

int runSelfTest();

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    Options o;
    std::string err;
    if (!parseArgs(argc, argv, o, err)) {
        std::cerr << "wtf-guardian: " << err << "\n\n";
        printHelp();
        return 1;
    }
    if (o.help) { printHelp(); return 0; }
    if (o.version) { std::cout << "wtf-guardian " << kVersion << "\n"; return 0; }
    if (o.selfTest) return runSelfTest();
    if (o.list) return cmdList(o);
    if (!o.restore.empty()) return cmdRestore(o);
    if (o.weekly) return cmdWeekly(o);
    if (o.backup) {
        int rc = 0;
        if (o.check) rc = cmdCheck(o, false);
        int rb = cmdBackup(o);
        return rb ? rb : rc;
    }
    return cmdCheck(o, true);
}
