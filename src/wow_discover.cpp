#include "wow_discover.hpp"

#include <algorithm>
#include <map>
#include <set>

namespace wtfg {

std::string normalizeFlavor(const std::string& s) {
    std::string f = toLower(trim(s));
    if (f.empty() || f == "all") return "all";
    if (f.front() != '_') f.insert(f.begin(), '_');
    if (f.back() != '_') f.push_back('_');
    return f;
}

static bool isFlavorName(const std::string& n) {
    return n.size() >= 3 && n.front() == '_' && n.back() == '_';
}

static bool isDir(const fs::path& p) {
    std::error_code ec;
    return fs::is_directory(p, ec) && !fs::is_symlink(fs::symlink_status(p, ec));
}

// Collect WoW install roots (directories that hold flavor folders) reachable from a candidate.
static void collectInstalls(const fs::path& cand, std::vector<fs::path>& installs) {
    if (cand.empty() || !isDir(cand)) return;
    std::error_code ec;
    auto add = [&](const fs::path& p) {
        fs::path c = fs::weakly_canonical(p, ec);
        if (ec) c = p;
        if (std::find(installs.begin(), installs.end(), c) == installs.end()) installs.push_back(c);
    };
    const std::string base = cand.filename().string();
    if (isFlavorName(base) && isDir(cand / "WTF")) { add(cand.parent_path()); return; }
    if (base == "WTF" && isFlavorName(cand.parent_path().filename().string())) {
        add(cand.parent_path().parent_path());
        return;
    }
    bool any = false;
    for (const auto& e : fs::directory_iterator(cand, ec)) {
        std::error_code sec;
        if (e.is_directory(sec) && !e.is_symlink(sec) && isFlavorName(e.path().filename().string()) &&
            isDir(e.path() / "WTF")) {
            any = true;
            break;
        }
    }
    if (any) { add(cand); return; }
    // Maybe a prefix or parent folder.
    for (const fs::path& sub : {fs::path("World of Warcraft"),
                                fs::path("drive_c/Program Files (x86)/World of Warcraft"),
                                fs::path("pfx/drive_c/Program Files (x86)/World of Warcraft")}) {
        if (isDir(cand / sub)) collectInstalls(cand / sub, installs);
    }
}

static std::vector<fs::path> candidateRoots(const std::string& explicitRoot) {
    std::vector<fs::path> roots;
    if (!explicitRoot.empty()) {
        roots.push_back(pathFromUtf8(explicitRoot));
        return roots;  // explicit root is authoritative
    }
    if (auto env = envUtf8("WOW_ROOT"); !env.empty()) roots.push_back(pathFromUtf8(env));

#ifdef _WIN32
    for (const char* var : {"ProgramFiles(x86)", "ProgramFiles"}) {
        if (auto pf = envUtf8(var); !pf.empty()) roots.push_back(pathFromUtf8(pf) / "World of Warcraft");
    }
    for (const char* p : {"C:\\Program Files (x86)\\World of Warcraft", "C:\\Program Files\\World of Warcraft",
                          "D:\\World of Warcraft", "D:\\Games\\World of Warcraft", "E:\\World of Warcraft",
                          "E:\\Games\\World of Warcraft"})
        roots.push_back(pathFromUtf8(p));
#else
    if (auto home = envUtf8("HOME"); !home.empty()) {
        const fs::path h = pathFromUtf8(home);
        const fs::path wow = "drive_c/Program Files (x86)/World of Warcraft";
        roots.push_back(h / ".wine" / wow);

        // Steam Play (Proton) prefixes: native, legacy, and Flatpak Steam.
        for (const fs::path& steam : {h / ".steam/steam", h / ".steam/root", h / ".local/share/Steam",
                                      h / ".var/app/com.valvesoftware.Steam/.local/share/Steam"}) {
            std::error_code sec;
            const fs::path compat = steam / "steamapps/compatdata";
            if (!isDir(compat)) continue;
            for (const auto& app : fs::directory_iterator(compat, sec)) {
                std::error_code dec;
                if (app.is_directory(dec) && isDir(app.path() / "pfx" / wow))
                    roots.push_back(app.path() / "pfx" / wow);
            }
        }

        // Lutris / plain Wine prefixes and Bottles.
        std::error_code gec;
        const fs::path games = h / "Games";
        if (isDir(games)) {
            for (const auto& g : fs::directory_iterator(games, gec)) {
                std::error_code dec;
                if (!g.is_directory(dec)) continue;
                if (isDir(g.path() / wow)) roots.push_back(g.path() / wow);
                if (isDir(g.path() / "pfx" / wow)) roots.push_back(g.path() / "pfx" / wow);
            }
        }
        const fs::path bottles = h / ".var/app/com.usebottles.bottles/data/bottles/bottles";
        if (isDir(bottles)) {
            for (const auto& b : fs::directory_iterator(bottles, gec)) {
                std::error_code dec;
                if (b.is_directory(dec) && isDir(b.path() / wow)) roots.push_back(b.path() / wow);
            }
        }
    }
#endif
    return roots;
}

std::vector<Flavor> discoverFlavors(const std::string& explicitRoot) {
    std::vector<fs::path> installs;
    for (const auto& r : candidateRoots(explicitRoot)) collectInstalls(r, installs);

    std::vector<Flavor> out;
    for (const auto& inst : installs) {
        std::error_code ec;
        std::vector<fs::path> dirs;
        for (const auto& e : fs::directory_iterator(inst, ec)) {
            std::error_code dec;
            if (e.is_directory(dec) && !e.is_symlink(dec) && isFlavorName(e.path().filename().string()) &&
                isDir(e.path() / "WTF"))
                dirs.push_back(e.path());
        }
        std::sort(dirs.begin(), dirs.end());
        for (const auto& d : dirs) {
            Flavor f;
            f.name = d.filename().string();
            f.key = f.name;
            f.dir = d;
            f.wtf = d / "WTF";
            f.install = inst;
            out.push_back(std::move(f));
        }
    }

    // Same flavor in two installs: suffix later ones so backups never mix.
    std::map<std::string, int> seen;
    for (auto& f : out) {
        int n = ++seen[f.name];
        if (n > 1) f.key = f.name + "-" + std::to_string(n);
    }
    return out;
}

std::vector<Flavor> selectFlavors(const std::vector<Flavor>& all, const std::string& flavor) {
    const std::string want = normalizeFlavor(flavor);
    if (want == "all") return all;
    std::vector<Flavor> out;
    for (const auto& f : all)
        if (f.name == want) out.push_back(f);
    return out;
}

}  // namespace wtfg
