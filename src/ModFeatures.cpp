#include "ModFeatures.hpp"
#include "mod_offsets.hpp"
#include <cmath>

namespace caramel_aio {

namespace {
RgbColor hsvToRgb(float h, float s, float v) {
    float c = v * s;
    float x = c * (1.0f - std::fabs(std::fmod(h * 6.0f, 2.0f) - 1.0f));
    float m = v - c;
    float r = 0, g = 0, b = 0;
    int sector = static_cast<int>(h * 6.0f) % 6;
    switch (sector) {
        case 0: r = c; g = x; b = 0; break;
        case 1: r = x; g = c; b = 0; break;
        case 2: r = 0; g = c; b = x; break;
        case 3: r = 0; g = x; b = c; break;
        case 4: r = x; g = 0; b = c; break;
        default: r = c; g = 0; b = x; break;
    }
    return {r + m, g + m, b + m, 1.0f};
}
} // namespace

FeatureManager& FeatureManager::instance() {
    static FeatureManager inst;
    return inst;
}

void FeatureManager::init(std::uintptr_t mcpeBase) {
    mMcpeBase = mcpeBase;
    mElapsed = 0.0f;
    mInitialized = true;
    // Hook installation points using caramel_aio::offsets::*
    // (3x3 Pickaxe destroyBlock at kClientInstanceTickDestroyBlock / kGameModeSendTryDestroyBlock,
    //  RGB Tool & Thin Selection Outline, Spatial GUI, Snappy Blocks, Jade, Sodium, Distant Horizons,
    //  Timber, Traveler's Lantern, Joyful Motions, Lively Turtle Helmet, and Mojang Splash).
    (void)mMcpeBase;
}

void FeatureManager::tick(float deltaSeconds) {
    if (!mInitialized) return;
    mElapsed += deltaSeconds;
}

void FeatureManager::shutdown() {
    mInitialized = false;
}

RgbColor FeatureManager::currentRgbColor() const {
    float hue = std::fmod(mElapsed * mConfig.rgbCycleSpeed * 0.25f, 1.0f);
    if (hue < 0.0f) hue += 1.0f;
    return hsvToRgb(hue, 0.92f, 1.0f);
}

int FeatureManager::currentSplashFrameIndex() const {
    // 66 extracted frames at 15 fps (~4.4s loop)
    constexpr int kFrameCount = 66;
    int idx = static_cast<int>(mElapsed * 15.0f) % kFrameCount;
    return idx < 0 ? 0 : idx + 1; // 1-based frame_001..frame_066
}

} // namespace caramel_aio
