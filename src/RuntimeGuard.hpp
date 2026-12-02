#pragma once
#include <string>

namespace caramel_aio {

enum class LauncherKind {
    CaramelClient,
    LeviLauncher,
    Unknown
};

struct LauncherCheckResult {
    LauncherKind kind{LauncherKind::Unknown};
    std::string warningBanner;
    bool isLeviLauncher() const { return kind == LauncherKind::LeviLauncher; }
};

LauncherCheckResult detectLauncherRuntime();

} // namespace caramel_aio
