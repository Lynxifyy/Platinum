#pragma once
#include "ModFeatures.hpp"
#include "RuntimeGuard.hpp"
#include <string_view>

namespace caramel_aio {

class ModMenuUI {
public:
    static ModMenuUI& instance();

    void open();
    void close();
    void toggle();
    bool isOpen() const { return mOpen; }

    // Intercepts chat input; returns true if "/Open" (case-insensitive) was handled.
    bool handleChatCommand(std::string_view message);

    // Advances smooth open/close & toggle animations.
    void update(float dt);

    // Renders the glassmorphic Dear ImGui Mod Menu (requires active ImGui frame).
    void renderImGui(const LauncherCheckResult& launcherCheck);

private:
    ModMenuUI() = default;
    bool mOpen{false};
    float mOpenAnim{0.0f};
    int mSelectedTab{0};
};

} // namespace caramel_aio
