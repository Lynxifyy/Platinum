#include "RuntimeGuard.hpp"
#include <fstream>
#include <algorithm>
#include <cctype>

namespace caramel_aio {

static std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

LauncherCheckResult detectLauncherRuntime() {
    LauncherCheckResult res;
    std::string combined;

    if (std::ifstream cmd("/proc/self/cmdline"); cmd.is_open()) {
        std::string line;
        std::getline(cmd, line, '\0');
        combined += toLower(line) + "\n";
    }
    if (std::ifstream maps("/proc/self/maps"); maps.is_open()) {
        std::string line;
        int count = 0;
        while (std::getline(maps, line) && count < 400) {
            combined += toLower(line) + "\n";
            ++count;
        }
    }

    if (combined.find("levilauncher") != std::string::npos ||
        combined.find("levi_launcher") != std::string::npos ||
        combined.find("liblevi") != std::string::npos) {
        res.kind = LauncherKind::LeviLauncher;
        res.warningBanner =
            "WARNING: Platinum was built for CaramelClient (.universe). "
            "Running it in LeviLauncher is unsupported and may cause crashes or missing Mod Menu features!";
        return res;
    }

    if (combined.find("chimeramc") != std::string::npos ||
        combined.find("caramel") != std::string::npos ||
        combined.find("libcaramel_universe.so") != std::string::npos ||
        combined.find("libsweetloader.so") != std::string::npos) {
        res.kind = LauncherKind::CaramelClient;
        return res;
    }

    res.kind = LauncherKind::Unknown;
    return res;
}

} // namespace caramel_aio
