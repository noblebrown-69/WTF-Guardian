#pragma once

#include "common.hpp"

#include <string>
#include <vector>

namespace wtfg {

struct Flavor {
    std::string name;     // "_forever_"
    std::string key;      // backup subfolder name; unique across installs
    fs::path dir;         // <install>/_forever_
    fs::path wtf;         // dir / "WTF"
    fs::path install;     // <install>
};

// Normalize "forever", "_forever_", "Forever" -> "_forever_". "all" stays "all".
std::string normalizeFlavor(const std::string& s);

// Discover installs and flavors that contain a WTF/ directory.
// explicitRoot may be a flavor dir, a WTF dir, a WoW install dir, or a prefix.
std::vector<Flavor> discoverFlavors(const std::string& explicitRoot);

// Filter by flavor name ("all" keeps everything).
std::vector<Flavor> selectFlavors(const std::vector<Flavor>& all, const std::string& flavor);

}  // namespace wtfg
