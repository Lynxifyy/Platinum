#pragma once
#include <cstdint>
#include <string>

namespace caramel_aio {

struct RgbColor {
    float r{1.0f};
    float g{0.2f};
    float b{0.2f};
    float a{1.0f};
};

struct FeatureConfig {
    // 1. 3x3 Mining (any pickaxe, fast break)
    bool mining3x3Enabled{true};
    float miningSpeedMultiplier{2.25f};

    // 2. Actions & Stuff style RGB tool outline + thin RGB block selection outline
    bool rgbToolOutlineEnabled{true};
    bool thinRgbSelectionOutlineEnabled{true};
    float rgbCycleSpeed{1.25f};
    float selectionOutlineThickness{1.2f}; // thin RGB wireframe

    // 3. Custom Mojang Studios Loading Screen (66 frames @ 15fps)
    bool customLoadingScreenEnabled{true};

    // 4-12. 10-in-1 Mod Suite
    bool joyfulMotionsEnabled{true};
    bool livelyTurtleHelmetEnabled{true};
    bool jadeHudEnabled{true};
    bool sodiumOptimizerEnabled{true};
    bool distantHorizonsLodEnabled{true};
    int  distantHorizonsChunks{128};
    bool spatialGuiEnabled{true};
    bool snappyBlocksEnabled{true};
    bool timberEnabled{true};
    bool travelersLanternEnabled{true};
};

class FeatureManager {
public:
    static FeatureManager& instance();

    void init(std::uintptr_t mcpeBase);
    void tick(float deltaSeconds);
    void shutdown();

    FeatureConfig& config() { return mConfig; }
    const FeatureConfig& config() const { return mConfig; }

    RgbColor currentRgbColor() const;
    int currentSplashFrameIndex() const;

private:
    FeatureManager() = default;
    FeatureConfig mConfig{};
    std::uintptr_t mMcpeBase{0};
    float mElapsed{0.0f};
    bool mInitialized{false};
};

} // namespace caramel_aio
