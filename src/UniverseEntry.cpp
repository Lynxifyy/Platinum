#include "RuntimeGuard.hpp"
#include "ModFeatures.hpp"
#include "ModMenuUI.hpp"
#include <pl/universe/universe_api.h>
#include <cstdint>

#if defined(CARAMEL_HAS_SWEETLOADER)
#include <pl/Mod.hpp>
#include <pl/ModMenu.hpp>
#endif

namespace {
const universe_host_t* g_host = nullptr;
caramel_aio::LauncherCheckResult g_launcher_check;

void hostLog(int level, const char* msg) {
    if (g_host != nullptr && g_host->log != nullptr && msg != nullptr) {
        g_host->log(level, msg);
    }
}
} // namespace

extern "C" {

__attribute__((visibility("default")))
int32_t universe_init(const universe_host_t* host) {
    if (host == nullptr || host->size < sizeof(universe_host_t) ||
        host->abi_version != UNIVERSE_HOST_ABI_VERSION) {
        return 1;
    }
    g_host = host;

    g_launcher_check = caramel_aio::detectLauncherRuntime();
    if (g_launcher_check.isLeviLauncher()) {
        hostLog(UNIVERSE_LOG_WARN, g_launcher_check.warningBanner.c_str());
    } else {
        hostLog(UNIVERSE_LOG_INFO, "Platinum (.universe) initialized — type /Open in chat for menu");
    }

    caramel_aio::FeatureManager::instance().init(0);
    return 0;
}

__attribute__((visibility("default")))
void universe_tick(uint64_t frame, float dt) {
    (void)frame;
    if (g_host == nullptr) return;

    caramel_aio::FeatureManager::instance().tick(dt);
    caramel_aio::ModMenuUI::instance().update(dt);

    if (g_host->get_local_player != nullptr) {
        float pos[3] = {0.0f, 0.0f, 0.0f};
        float rot[2] = {0.0f, 0.0f};
        (void)g_host->get_local_player(pos, rot);
    }
}

__attribute__((visibility("default")))
void universe_shutdown(void) {
    caramel_aio::FeatureManager::instance().shutdown();
    hostLog(UNIVERSE_LOG_INFO, "Platinum (.universe) shut down.");
    g_host = nullptr;
}

__attribute__((visibility("default")))
bool caramel_aio_on_chat_command(const char* message) {
    if (message == nullptr) return false;
    return caramel_aio::ModMenuUI::instance().handleChatCommand(message);
}

__attribute__((visibility("default")))
void caramel_aio_render_imgui(void) {
    caramel_aio::ModMenuUI::instance().renderImGui(g_launcher_check);
}

} // extern "C"

#if defined(CARAMEL_HAS_SWEETLOADER)
class CaramelAllInOneMod {
public:
    static CaramelAllInOneMod& instance() {
        static CaramelAllInOneMod inst;
        return inst;
    }

    CaramelAllInOneMod() : mSelf(*ll::mod::NativeMod::current()) {}

    bool load() {
        g_launcher_check = caramel_aio::detectLauncherRuntime();
        return true;
    }

    bool enable() {
        caramel_aio::FeatureManager::instance().init(0);
        pl::modmenu::ModuleBuilder("caramel_aio.open_menu", "Open Glassmorphic Menu (/Open)")
            .modId(mSelf.getId())
            .description("Toggle the Platinum glassmorphic Dear ImGui settings menu.")
            .defaultEnabled(false)
            .onToggle([](std::string_view, bool enabled) {
                if (enabled) caramel_aio::ModMenuUI::instance().open();
                else caramel_aio::ModMenuUI::instance().close();
            })
            .registerModule();
        return true;
    }

    bool disable() {
        caramel_aio::FeatureManager::instance().shutdown();
        return true;
    }

    bool unload() { return true; }

private:
    ll::mod::NativeMod& mSelf;
};

PL_REGISTER_MOD(CaramelAllInOneMod, CaramelAllInOneMod::instance())
#endif
