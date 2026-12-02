// Host-side smoke test for the parts of Platinum that do not need the Bedrock
// runtime: the loader ABI handshake, launcher detection, feature-state math,
// the chat command, and the Dear ImGui menu draw path (with a headless context).
//
// It deliberately does NOT and cannot prove in-game behaviour: no hooks are
// installed and the gameplay features are not implemented yet.

#include "ModFeatures.hpp"
#include "ModMenuUI.hpp"
#include "RuntimeGuard.hpp"
#include "imgui.h"
#include <pl/universe/universe_api.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace {

int g_failures = 0;

#define CHECK(cond)                                                            \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);        \
            ++g_failures;                                                      \
        }                                                                      \
    } while (0)

std::string g_log;
int g_hookRegistrations = 0;

void testLog(int /*level*/, const char* message) {
    if (message != nullptr) {
        g_log += message;
        g_log += '\n';
    }
}

bool testLocalPlayer(float outPosition[3], float outRotation[2]) {
    outPosition[0] = 12.5f;
    outPosition[1] = 64.0f;
    outPosition[2] = -3.25f;
    outRotation[0] = 90.0f;
    outRotation[1] = -10.0f;
    return true;
}

std::uint64_t testRegisterHook(const char*, const char*, universe_hook_fn, void*) {
    ++g_hookRegistrations;
    return 1;
}

void testUnregisterHook(std::uint64_t) {}
std::uintptr_t testResolveSignature(const char*, const char*) { return 0; }
bool testReadMemory(std::uintptr_t, void*, std::size_t) { return false; }
bool testWriteMemory(std::uintptr_t, const void*, std::size_t) { return false; }
const char* testBerryVersion() { return "test"; }

universe_host_t makeHost() {
    universe_host_t host{};
    host.size = sizeof(universe_host_t);
    host.abi_version = UNIVERSE_HOST_ABI_VERSION;
    host.register_hook = testRegisterHook;
    host.unregister_hook = testUnregisterHook;
    host.resolve_signature = testResolveSignature;
    host.read_memory = testReadMemory;
    host.write_memory = testWriteMemory;
    host.get_local_player = testLocalPlayer;
    host.berry_api_version = testBerryVersion;
    host.log = testLog;
    return host;
}

void testAbiHandshake() {
    CHECK(universe_init(nullptr) != 0);

    universe_host_t host = makeHost();
    host.abi_version = UNIVERSE_HOST_ABI_VERSION + 1;
    CHECK(universe_init(&host) != 0);

    host = makeHost();
    host.size = sizeof(universe_host_t) - 1;
    CHECK(universe_init(&host) != 0);
}

void testLauncherDetection() {
    auto result = caramel_aio::detectLauncherRuntime();
    // This container is neither launcher, so the honest expectation is "Unknown".
    // Accept CaramelClient too in case the test runs inside one.
    CHECK(result.kind == caramel_aio::LauncherKind::Unknown ||
          result.kind == caramel_aio::LauncherKind::CaramelClient);
    if (result.kind == caramel_aio::LauncherKind::LeviLauncher) {
        CHECK(!result.warningBanner.empty());
    }
}

void testFeatureMath() {
    auto& features = caramel_aio::FeatureManager::instance();
    features.init(0);

    const int firstFrame = features.currentSplashFrameIndex();
    CHECK(firstFrame >= 1 && firstFrame <= 66);

    const auto firstColor = features.currentRgbColor();
    CHECK(firstColor.r >= 0.0f && firstColor.r <= 1.0f);
    CHECK(firstColor.g >= 0.0f && firstColor.g <= 1.0f);
    CHECK(firstColor.b >= 0.0f && firstColor.b <= 1.0f);

    for (int i = 0; i < 60; ++i) {
        features.tick(1.0f / 60.0f);
    }
    const int laterFrame = features.currentSplashFrameIndex();
    CHECK(laterFrame >= 1 && laterFrame <= 66);

    const auto laterColor = features.currentRgbColor();
    const bool colorMoved = std::fabs(laterColor.r - firstColor.r) > 1e-4f ||
                            std::fabs(laterColor.g - firstColor.g) > 1e-4f ||
                            std::fabs(laterColor.b - firstColor.b) > 1e-4f;
    CHECK(colorMoved);
}

void testChatCommand() {
    auto& menu = caramel_aio::ModMenuUI::instance();
    menu.close();
    CHECK(!menu.isOpen());

    CHECK(menu.handleChatCommand("/Open"));
    CHECK(menu.isOpen());

    CHECK(menu.handleChatCommand("  /open  "));
    CHECK(!menu.isOpen());

    CHECK(!menu.handleChatCommand("hello"));
    CHECK(!menu.isOpen());
}

void testMenuRendersHeadless() {
    auto& menu = caramel_aio::ModMenuUI::instance();
    menu.open();
    for (int i = 0; i < 120; ++i) {
        menu.update(1.0f / 60.0f);
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(1280.0f, 720.0f);
    io.DeltaTime = 1.0f / 60.0f;
    io.Fonts->AddFontDefault();
    io.Fonts->Build();

    ImGui::NewFrame();
    caramel_aio::LauncherCheckResult result;
    menu.renderImGui(result);
    ImGui::EndFrame();
    ImGui::DestroyContext();

    menu.close();
}

} // namespace

int main() {
    testAbiHandshake();
    testLauncherDetection();
    testFeatureMath();
    testChatCommand();
    testMenuRendersHeadless();

    universe_host_t host = makeHost();
    CHECK(universe_init(&host) == 0);
    for (int i = 0; i < 10; ++i) {
        universe_tick(static_cast<std::uint64_t>(i), 1.0f / 60.0f);
    }
    CHECK(g_log.find("Platinum") != std::string::npos);
    universe_shutdown();

    if (g_failures == 0) {
        std::printf("all host smoke tests passed\n");
        return 0;
    }
    std::printf("%d host smoke test(s) failed\n", g_failures);
    return 1;
}
