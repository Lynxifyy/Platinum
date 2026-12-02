#include "RuntimeGuard.hpp"
#include <fstream>
#include <algorithm>
#include <cctype>
#include <iterator>

namespace caramel_aio {

static std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

static std::string readLower(const char* path, std::size_t maxBytes) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return {};
    std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (data.size() > maxBytes) data.resize(maxBytes);
    return toLower(std::move(data));
}

LauncherCheckResult detectLauncherRuntime() {
    LauncherCheckResult res;
    std::string combined = readLower("/proc/self/cmdline", 64 * 1024);
    combined += '\n';
    combined += readLower("/proc/self/maps", 4 * 1024 * 1024);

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
