#include "common.hpp"
#include "wow_discover.hpp"
#include "wtf_audit.hpp"
#include "wtf_backup.hpp"

#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <cstdio>
#include <cstdlib>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/wait.h>
#endif

using namespace wtfg;

namespace {

int gPass = 0, gFail = 0;

void check(bool ok, const std::string& what) {
    if (ok) { ++gPass; std::cout << "  ok    " << what << "\n"; }
    else { ++gFail; std::cout << "  FAIL  " << what << "\n"; }
}

void writeFileAt(const fs::path& p, const std::string& content) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out << content;
}

std::string readFileAt(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::string s((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return s;
}

std::string repeat(char c, std::size_t n) { return std::string(n, c); }

// Build <root>/<flavor>/WTF with a realistic layout.
fs::path makeFlavor(const fs::path& install, const std::string& flavor, int svCount) {
    const fs::path wtf = install / flavor / "WTF";
    const fs::path acct = wtf / "Account" / "TESTACCT";
    writeFileAt(wtf / "Config.wtf", "SET gxWindow \"1\"\n" + repeat('x', 400));
    writeFileAt(acct / "bindings-cache.wtf", "bind F1 ACTIONBUTTON1\n" + repeat('b', 200));
    writeFileAt(acct / "macros-cache.txt", "MACRO Attack\n/startattack\nEND\n");
    writeFileAt(acct / "config-cache.wtf", repeat('c', 600));
    writeFileAt(acct / "Realm" / "Hero" / "layout-local.txt", "layout 1\n");
    writeFileAt(acct / "Realm" / "Hero" / "AddOns.txt", "Questie: enabled\n");
    for (int i = 0; i < svCount; ++i)
        writeFileAt(acct / "SavedVariables" / ("Addon" + std::to_string(i) + ".lua"),
                    "AddonDB = {\n" + repeat('d', 300) + "\n}\n");
    return wtf;
}

int countDirs(const fs::path& p, const std::string& prefix) {
    int n = 0;
    std::error_code ec;
    if (!fs::is_directory(p, ec)) return 0;
    for (const auto& e : fs::directory_iterator(p, ec))
        if (pathToUtf8(e.path().filename()).rfind(prefix, 0) == 0) ++n;
    return n;
}


// Run this same executable with arguments; returns its exit code (-1 on failure).
int runSelf(const std::vector<std::string>& args, std::string& output) {
    std::string cmd;
#ifdef _WIN32
    std::wstring wexe(32768, L'\0');
    DWORD n = GetModuleFileNameW(nullptr, wexe.data(), static_cast<DWORD>(wexe.size()));
    wexe.resize(n);
    cmd = "\"" + pathToUtf8(fs::path(wexe)) + "\"";
#else
    std::error_code ec;
    cmd = "'" + pathToUtf8(fs::canonical("/proc/self/exe", ec)) + "'";
#endif
    for (const auto& a : args) cmd += " \"" + a + "\"";
#ifdef _WIN32
    cmd = "\"" + cmd + "\"";  // cmd.exe strips the outer quotes
#endif
    output.clear();
    FILE* pipe =
#ifdef _WIN32
        _popen(cmd.c_str(), "r");
#else
        popen((cmd + " 2>&1").c_str(), "r");
#endif
    if (!pipe) return -1;
    char buf[512];
    while (std::fgets(buf, sizeof buf, pipe)) output += buf;
#ifdef _WIN32
    return _pclose(pipe);
#else
    int rc = pclose(pipe);
    return rc == -1 ? -1 : WEXITSTATUS(rc);
#endif
}

}  // namespace

int runSelfTest() {
    std::error_code ec;
    const fs::path tmp = fs::temp_directory_path(ec) / pathFromUtf8("wtfg-selftest-" + utcStampNow());
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp, ec);
    std::cout << "wtf-guardian " << kVersion << " self-test in " << pathToUtf8(tmp) << "\n";

    const fs::path install = tmp / "prefix" / "drive_c" / "Program Files (x86)" / "World of Warcraft";
    const fs::path wForever = makeFlavor(install, "_forever_", 4);
    makeFlavor(install, "_retail_", 3);
    makeFlavor(install, "_classic_era_", 2);
    fs::create_directories(install / "_classic_era_nope", ec);  // no WTF: ignored
    fs::create_directories(install / "_ptr_", ec);              // flavor without WTF: ignored

    std::cout << "[discovery]\n";
    auto found = discoverFlavors(pathToUtf8(install));
    check(found.size() == 3, "discovers 3 flavors with WTF/ (found " + std::to_string(found.size()) + ")");
    auto viaPrefix = discoverFlavors(pathToUtf8(tmp / "prefix"));
    check(viaPrefix.size() == 3, "discovers flavors from a Wine/Proton prefix root");
    auto viaFlavor = discoverFlavors(pathToUtf8(install / "_forever_"));
    check(selectFlavors(viaFlavor, "_forever_").size() == 1, "flavor folder as --wow-root resolves");
    auto viaWtf = discoverFlavors(pathToUtf8(wForever));
    check(viaWtf.size() == 3, "WTF folder as --wow-root resolves its install");
    check(selectFlavors(found, "retail").size() == 1 && selectFlavors(found, "retail")[0].name == "_retail_",
          "--flavor retail selects _retail_");
    check(selectFlavors(found, "all").size() == 3, "--flavor all keeps every flavor");
    check(normalizeFlavor("Classic_Era") == "_classic_era_", "flavor names normalize");

    std::cout << "[audit]\n";
    AuditOptions opt;
    Audit a = auditWtf(wForever, opt);
    check(a.exists && a.fileCount == 10 && a.luaCount == 4, "counts files and SavedVariables");
    check(a.bloatWarnings.empty() && a.integrityWarnings.empty(), "healthy WTF has no warnings");
    check(a.coreFiles.size() == 6, "tracks core settings files (found " + std::to_string(a.coreFiles.size()) + ")");

    const fs::path sv = wForever / "Account" / "TESTACCT" / "SavedVariables";
    writeFileAt(sv / "HugeAddon.lua", "HugeDB = {\n" + repeat('h', 11 * 1024 * 1024) + "\n}\n");
    a = auditWtf(wForever, opt);
    check(a.bloatWarnings.size() == 1 && a.bloatWarnings[0].find("HugeAddon") != std::string::npos,
          "flags a SavedVariables file >= 10 MB");
    check(!a.largestLua.empty() && a.largestLua[0].addon == "HugeAddon", "largest addon listed first");
    AuditOptions tight = opt;
    tight.warnTotalMb = 5.0;
    check(auditWtf(wForever, tight).bloatWarnings.size() == 2, "flags total WTF/ above threshold");
    fs::remove(sv / "HugeAddon.lua", ec);

    writeFileAt(sv / "Wiped.lua", "");
    writeFileAt(sv / "Wiped.lua.bak", "WipedDB = { 1 }\n");
    writeFileAt(sv / "Nulled.lua", std::string("NulledDB = {\0\0", 14));
    a = auditWtf(wForever, opt);
    bool wiped = false, nulled = false;
    for (const auto& w : a.integrityWarnings) {
        if (w.find("Wiped.lua") != std::string::npos && w.find(".bak") != std::string::npos) wiped = true;
        if (w.find("Nulled.lua") != std::string::npos) nulled = true;
    }
    check(wiped, "detects 0-byte SavedVariables with surviving .bak");
    check(nulled, "detects NUL-byte corruption in SavedVariables");
    fs::remove(sv / "Wiped.lua", ec);
    fs::remove(sv / "Wiped.lua.bak", ec);
    fs::remove(sv / "Nulled.lua", ec);

    const fs::path macros = wForever / "Account" / "TESTACCT" / "macros-cache.txt";
    const std::string macrosOrig = readFileAt(macros);
    writeFileAt(macros, "");
    a = auditWtf(wForever, opt);
    check(a.integrityWarnings.empty() && a.notes.size() == 1, "0-byte macros-cache.txt alone is only a note");
    writeFileAt(macros, macrosOrig);

    std::cout << "[backup + rolling prune]\n";
    BackupOptions bo;
    bo.backupDir = tmp / "backups";
    bo.keep = 3;
    Flavor ff;
    for (const auto& f : found) if (f.name == "_forever_") ff = f;
    check(!ff.name.empty(), "found _forever_ flavor record");

    bool allCreated = true;
    for (int i = 0; i < 5; ++i) {
        // Change content each round so snapshots differ.
        writeFileAt(sv / "Addon0.lua", "AddonDB = {\n" + repeat('d', 300 + static_cast<std::size_t>(i) * 10) + "\n}\n");
        auto r = backupFlavor(ff, bo);
        if (r.status != BackupStatus::Created) { allCreated = false; std::cout << r.message << "\n"; }
    }
    check(allCreated, "5 healthy backups created");
    auto snaps = listSnapshots(bo.backupDir, ff.key);
    check(snaps.size() == 3, "rolling prune keeps --keep 3 (have " + std::to_string(snaps.size()) + ")");
    check(!snaps.empty() && fs::exists(snaps.back().dir / "manifest.ini") && snaps.back().healthy,
          "snapshot has manifest.ini and is healthy");
    check(!snaps.empty() && fs::exists(snaps.back().dir / "WTF" / "Account" / "TESTACCT" / "bindings-cache.wtf"),
          "snapshot contains WTF copy");
    check(listBackupKeys(bo.backupDir).size() == 1, "backups stored per flavor");

    std::cout << "[wipe / shrink guard]\n";
    const std::string savedAddon0 = readFileAt(sv / "Addon0.lua");
    // Simulate the patch wipe: delete most of WTF and empty the keybinds.
    fs::remove_all(wForever / "Account" / "TESTACCT" / "Realm", ec);
    fs::remove_all(sv, ec);
    writeFileAt(wForever / "Account" / "TESTACCT" / "bindings-cache.wtf", "");
    auto blocked = backupFlavor(ff, bo);
    check(blocked.status == BackupStatus::WipeGuardBlocked, "wipe guard blocks backup after WTF shrinks > 40%");
    check(blocked.message.find("--restore latest") != std::string::npos, "wipe guard message explains --restore latest");
    check(listSnapshots(bo.backupDir, ff.key).size() == 3, "blocked backup did not rotate healthy snapshots");

    // Restore latest.
    std::cout << "[restore]\n";
    auto rr = restoreFlavor(ff, bo, "latest");
    check(rr.ok, "restore latest succeeds: " + rr.message);
    check(!rr.preRestore.empty() && fs::exists(rr.preRestore / "WTF"), "restore saved a pre-restore copy");
    check(readFileAt(sv / "Addon0.lua") == savedAddon0, "restored SavedVariables content matches snapshot");
    check(!readFileAt(wForever / "Account" / "TESTACCT" / "bindings-cache.wtf").empty(), "restored keybinds are non-empty");
    check(fs::exists(wForever / "Account" / "TESTACCT" / "macros-cache.txt"), "restored macros file");
    check(countDirs(bo.backupDir / pathFromUtf8(ff.key), "pre-restore-") == 1, "one pre-restore copy kept");

    auto after = backupFlavor(ff, bo);
    check(after.status == BackupStatus::Created, "backup works again after restore");

    // Forced backup of damaged state is stored but marked unhealthy.
    fs::remove_all(sv, ec);
    auto forced = backupFlavor(ff, [&] { BackupOptions x = bo; x.force = true; return x; }());
    bool forcedUnhealthy = false;
    for (const auto& s : listSnapshots(bo.backupDir, ff.key))
        if (s.dir == forced.snapshot) forcedUnhealthy = !s.healthy;
    check(forced.status == BackupStatus::Created && forcedUnhealthy, "--force stores damaged WTF as unhealthy");
    auto rr2 = restoreFlavor(ff, bo, "latest");
    check(rr2.ok && fs::exists(sv / "Addon0.lua"), "--restore latest skips the unhealthy forced snapshot");

    // Empty macros that were non-empty before is a wipe signal even without shrink.
    writeFileAt(macros, "");
    auto mb = backupFlavor(ff, bo);
    check(mb.status == BackupStatus::WipeGuardBlocked, "wipe guard catches emptied macros-cache.txt");
    writeFileAt(macros, macrosOrig);

    std::cout << "[weekly]\n";
    std::int64_t last = 0;
    std::string iso;
    check(!readLastWeekly(bo.backupDir, last, iso), "no weekly state initially");
    check(writeLastWeekly(bo.backupDir) && readLastWeekly(bo.backupDir, last, iso), "weekly state round-trips");
    check(nowEpoch() - last < 60, "weekly timestamp is current");
    std::int64_t parsed = 0;
    check(parseUtcIso("2026-12-21T20:39:45Z", parsed) && parseUtcIso(iso, last) && (last - parsed) > 6 * 86400,
          "a week-old stamp is older than the 7-day interval");


    std::cout << "[weekly CLI]\n";
    {
        const std::string root = pathToUtf8(install);
        const std::string bk = pathToUtf8(tmp / "weekly-backups");
        std::string out;
        int rc1 = runSelf({"--weekly", "--wow-root", root, "--backup-dir", bk}, out);
        auto n1 = listSnapshots(tmp / "weekly-backups", "_forever_").size();
        check(rc1 == 0 && n1 == 1 && out.find("backup saved") != std::string::npos,
              "--weekly runs check + backup on first run");
        int rc2 = runSelf({"--weekly", "--wow-root", root, "--backup-dir", bk}, out);
        auto n2 = listSnapshots(tmp / "weekly-backups", "_forever_").size();
        check(rc2 == 0 && n2 == 1 && out.find("Up to date") != std::string::npos,
              "--weekly is gated inside the interval (no new snapshot)");
        int rc3 = runSelf({"--weekly", "--interval-days", "0", "--wow-root", root, "--backup-dir", bk}, out);
        check(rc3 == 0 && out.find("backup saved") != std::string::npos,
              "--weekly runs again once the interval has passed");

        // CLI wipe guard exit status.
        const fs::path rsv = install / "_retail_" / "WTF" / "Account" / "TESTACCT" / "SavedVariables";
        runSelf({"--backup", "--flavor", "retail", "--wow-root", root, "--backup-dir", bk}, out);
        fs::remove_all(rsv, ec);
        int rc4 = runSelf({"--backup", "--flavor", "_retail_", "--wow-root", root, "--backup-dir", bk}, out);
        check(rc4 == 2 && out.find("WIPE GUARD") != std::string::npos, "CLI exits 2 when the wipe guard blocks");
        int rc5 = runSelf({"--restore", "latest", "--wow-root", root, "--backup-dir", bk}, out);
        check(rc5 != 0 && out.find("--flavor") != std::string::npos, "--restore asks for --flavor when several exist");
        int rc6 = runSelf({"--restore", "latest", "--flavor", "retail", "--wow-root", root, "--backup-dir", bk}, out);
        check(rc6 == 0 && fs::exists(rsv), "CLI --restore latest brings SavedVariables back");
        std::string lst;
        runSelf({"--list-backups", "--backup-dir", bk}, lst);
        check(lst.find("_retail_") != std::string::npos && lst.find("healthy") != std::string::npos,
              "--list-backups shows snapshots and health");
    }

    fs::remove_all(tmp, ec);
    std::cout << "\nself-test: " << gPass << " passed, " << gFail << " failed\n";
    return gFail == 0 ? 0 : 1;
}
