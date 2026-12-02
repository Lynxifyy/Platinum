#pragma once

namespace platinum {

enum class Profile {
  Competitive = 0,
  Balanced = 1,
  Cinematic = 2,
  Battery = 3,
  Custom = 4,
};

struct Settings {
  // Effects that touch the game's present / swap path.
  bool uncapFps = true;
  bool motionBlur = false;
  bool frameSmoothing = false;
  float blurStrength = 0.35f;
  float blurBudget = 0.30f;
  float smoothStrength = 0.50f;
  bool weightBlurBySpeed = true;

  // HUD master + individual readouts.
  bool hudPanel = true;
  bool showFps = true;
  bool showFrameTime = true;
  bool showLow1 = true;
  bool showLow01 = false;
  bool showMinMax = false;
  bool showAvg = false;
  bool showGraph = true;
  bool showPercentiles = false;
  bool showJitter = false;
  bool showHitches = false;
  bool showSession = false;
  bool showFrames = false;
  bool showResolution = false;
  bool showGpu = false;
  bool showMemory = false;
  bool showThreads = false;
  bool showCpu = false;
  bool showCoords = true;
  bool showActive = false;
  bool showProfile = true;
  bool showEgl = false;
  bool showVsync = false;

  // Crosshair / input feedback.
  bool crosshair = true;
  bool crosshairOutline = false;
  bool tapMarker = false;
  bool showCps = false;
  bool showLatency = false;
  float crosshairSize = 10.0f;
  float crosshairGap = 4.0f;
  float crosshairThickness = 2.0f;
  float rgbSpeed = 1.0f;
  int crosshairStyle = 0; // 0 cross, 1 dot, 2 circle
  float tapMarkerSize = 28.0f;
  float tapMarkerDuration = 0.35f;

  // Cosmetic + diagnostics.
  bool lantern = false;
  bool hitchAlert = true;
  bool logStats = false;
  int logInterval = 5;
  bool safeMode = false;
  Profile profile = Profile::Balanced;

  // Layout.
  float hudX = 14.0f;
  float hudY = 14.0f;
  float hudScale = 1.0f;
  float hudOpacity = 0.72f;
  float textSize = 14.0f;
};

inline const char* profileName(Profile p) {
  switch (p) {
    case Profile::Competitive: return "Competitive";
    case Profile::Balanced: return "Balanced";
    case Profile::Cinematic: return "Cinematic";
    case Profile::Battery: return "Battery Saver";
    case Profile::Custom: return "Custom";
  }
  return "Custom";
}

inline void applyProfile(Settings& s, Profile p) {
  s.profile = p;
  switch (p) {
    case Profile::Competitive:
      s.uncapFps = true;
      s.motionBlur = false;
      s.frameSmoothing = false;
      s.hudPanel = true;
      s.showFps = true;
      s.showFrameTime = true;
      s.showLow1 = true;
      s.showLow01 = false;
      s.showMinMax = false;
      s.showAvg = false;
      s.showGraph = false;
      s.showPercentiles = false;
      s.showJitter = false;
      s.showHitches = false;
      s.showSession = false;
      s.showFrames = false;
      s.showResolution = false;
      s.showGpu = false;
      s.showMemory = false;
      s.showThreads = false;
      s.showCpu = false;
      s.showCoords = false;
      s.showActive = true;
      s.showProfile = false;
      s.showEgl = false;
      s.showVsync = false;
      s.crosshair = true;
      s.crosshairOutline = true;
      s.tapMarker = true;
      s.showCps = true;
      s.showLatency = true;
      s.crosshairSize = 8.0f;
      s.crosshairGap = 3.0f;
      s.crosshairThickness = 1.5f;
      s.rgbSpeed = 1.8f;
      s.crosshairStyle = 0;
      s.lantern = false;
      s.hitchAlert = true;
      s.hudScale = 0.9f;
      s.hudOpacity = 0.62f;
      s.textSize = 13.0f;
      break;
    case Profile::Balanced:
      s.uncapFps = true;
      s.motionBlur = false;
      s.frameSmoothing = false;
      s.hudPanel = true;
      s.showFps = true;
      s.showFrameTime = true;
      s.showLow1 = true;
      s.showLow01 = false;
      s.showMinMax = false;
      s.showAvg = false;
      s.showGraph = true;
      s.showPercentiles = false;
      s.showJitter = false;
      s.showHitches = false;
      s.showSession = false;
      s.showFrames = false;
      s.showResolution = false;
      s.showGpu = false;
      s.showMemory = false;
      s.showThreads = false;
      s.showCpu = false;
      s.showCoords = true;
      s.showActive = false;
      s.showProfile = true;
      s.showEgl = false;
      s.showVsync = false;
      s.crosshair = true;
      s.crosshairOutline = false;
      s.tapMarker = false;
      s.showCps = false;
      s.showLatency = false;
      s.crosshairSize = 10.0f;
      s.crosshairGap = 4.0f;
      s.crosshairThickness = 2.0f;
      s.rgbSpeed = 1.0f;
      s.crosshairStyle = 0;
      s.lantern = false;
      s.hitchAlert = true;
      s.hudScale = 1.0f;
      s.hudOpacity = 0.72f;
      s.textSize = 14.0f;
      break;
    case Profile::Cinematic:
      s.uncapFps = true;
      s.motionBlur = true;
      s.blurStrength = 0.50f;
      s.blurBudget = 0.40f;
      s.frameSmoothing = true;
      s.smoothStrength = 0.60f;
      s.hudPanel = true;
      s.showFps = false;
      s.showFrameTime = false;
      s.showLow1 = false;
      s.showLow01 = false;
      s.showMinMax = false;
      s.showAvg = false;
      s.showGraph = false;
      s.showPercentiles = false;
      s.showJitter = false;
      s.showHitches = false;
      s.showSession = false;
      s.showFrames = false;
      s.showResolution = false;
      s.showGpu = false;
      s.showMemory = false;
      s.showThreads = false;
      s.showCpu = false;
      s.showCoords = false;
      s.showActive = false;
      s.showProfile = false;
      s.showEgl = false;
      s.showVsync = false;
      s.crosshair = false;
      s.crosshairOutline = false;
      s.tapMarker = false;
      s.showCps = false;
      s.showLatency = false;
      s.lantern = true;
      s.hitchAlert = false;
      s.hudScale = 1.0f;
      s.hudOpacity = 0.65f;
      s.textSize = 14.0f;
      break;
    case Profile::Battery:
      s.uncapFps = false;
      s.motionBlur = false;
      s.frameSmoothing = false;
      s.hudPanel = true;
      s.showFps = true;
      s.showFrameTime = false;
      s.showLow1 = false;
      s.showLow01 = false;
      s.showMinMax = false;
      s.showAvg = false;
      s.showGraph = false;
      s.showPercentiles = false;
      s.showJitter = false;
      s.showHitches = false;
      s.showSession = false;
      s.showFrames = false;
      s.showResolution = false;
      s.showGpu = false;
      s.showMemory = false;
      s.showThreads = false;
      s.showCpu = false;
      s.showCoords = false;
      s.showActive = false;
      s.showProfile = false;
      s.showEgl = false;
      s.showVsync = false;
      s.crosshair = true;
      s.crosshairOutline = false;
      s.tapMarker = false;
      s.showCps = false;
      s.showLatency = false;
      s.crosshairSize = 9.0f;
      s.crosshairGap = 4.0f;
      s.crosshairThickness = 1.5f;
      s.rgbSpeed = 0.5f;
      s.lantern = false;
      s.hitchAlert = false;
      s.hudScale = 0.8f;
      s.hudOpacity = 0.55f;
      s.textSize = 12.0f;
      break;
    case Profile::Custom:
      break;
  }
}

} // namespace platinum
