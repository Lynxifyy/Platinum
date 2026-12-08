// Host stand-ins for the SweetLoader SDK and JNI. Enough to link and run the mod's lifecycle
// without a game: hooks refuse to install, the render seam accepts a callback, the overlay swallows
// draw commands. Signatures come from the real headers, so a drift is a compile error.
#include <pl/Input.hpp>
#include <pl/ModMenu.hpp>
#include <pl/ModMenuConfig.hpp>
#include <pl/Render.hpp>
#include <pl/render/PresentFrameEffect.hpp>
#include <pl/memory/Hook.hpp>
#include <pl/memory/HookTarget.hpp>

#include <cstdio>
#include <vector>

#include "jni.h"

namespace pl::memory {
MemoryRegionInfo queryMemoryRegion(uintptr_t) { return {}; }
bool isHookAddressSane(uintptr_t) { return false; }
int hook(void*, void*, void**, HookPriority, std::string_view) { return -1; }
bool unhook(void*, void*) { return false; }
}  // namespace pl::memory

namespace pl::modmenu {
std::vector<ModuleInfo> g_modules;
bool registerModule(const ModuleInfo& info) {
  g_modules.push_back(info);
  return true;
}
void unregisterModule(std::string_view id) {
  std::printf("stub: unregister %.*s\n", (int)id.size(), id.data());
}
void setModuleEnabled(std::string_view, bool) {}
HudSurfaceSize getHudSurfaceSize() { return HudSurfaceSize{1920.0f, 1080.0f}; }
void submitDrawCommands(std::string_view, std::span<const DrawCommand>) {}
}  // namespace pl::modmenu

namespace pl::modmenu {
bool setConfigSchemaJson(std::string_view moduleId, std::string_view json) {
  std::printf("stub: schema for %.*s, %zu bytes\n", (int)moduleId.size(), moduleId.data(),
              json.size());
  return !json.empty();
}
void clearConfigSchema(std::string_view) {}
}  // namespace pl::modmenu

namespace pl::render {
bool RegisterRenderCallback(std::function<void(const RenderContext&)>) { return true; }
std::size_t UnregisterRenderCallbacks(bool) { return 0; }
bool InstallPresentFrameEffect() { return false; }
void SetPresentFramePlan(const PresentFramePlan&) {}
bool ReadLocalPlayerPosition(float* out) {
  out[0] = 12.5f; out[1] = 64.0f; out[2] = -3.25f;
  return true;
}
bool ReadLocalPlayerRotation(float* out) {
  out[0] = 90.0f; out[1] = 12.0f;
  return true;
}
}  // namespace pl::render

namespace pl::input {
void registerTouchCallback(std::function<bool(const TouchEvent&)>) {}
}  // namespace pl::input

// --- JNIEnv -----------------------------------------------------------------------------------
jclass JNIEnv::FindClass(const char*) { return nullptr; }
jobject JNIEnv::NewGlobalRef(jobject) { return nullptr; }
void JNIEnv::DeleteGlobalRef(jobject) {}
void JNIEnv::DeleteLocalRef(jobject) {}
jmethodID JNIEnv::GetMethodID(jclass, const char*, const char*) { return nullptr; }
jmethodID JNIEnv::GetStaticMethodID(jclass, const char*, const char*) { return nullptr; }
jint JNIEnv::CallIntMethod(jobject, jmethodID, ...) { return 0; }
jfloat JNIEnv::CallFloatMethod(jobject, jmethodID, ...) { return 0.0f; }
jlong JNIEnv::CallLongMethod(jobject, jmethodID, ...) { return 0; }
jobject JNIEnv::CallObjectMethod(jobject, jmethodID, ...) { return nullptr; }
jobject JNIEnv::CallStaticObjectMethod(jclass, jmethodID, ...) { return nullptr; }
jboolean JNIEnv::CallBooleanMethod(jobject, jmethodID, ...) { return 0; }
void JNIEnv::CallVoidMethod(jobject, jmethodID, ...) {}
jsize JNIEnv::GetArrayLength(jarray) { return 0; }
void JNIEnv::GetLongArrayRegion(jlongArray, jsize, jsize, jlong*) {}
void JNIEnv::SetLongArrayRegion(jlongArray, jsize, jsize, const jlong*) {}
jlongArray JNIEnv::NewLongArray(jsize) { return nullptr; }
jboolean JNIEnv::ExceptionCheck() { return 0; }
void JNIEnv::ExceptionClear() {}
jclass JNIEnv::GetObjectClass(jobject) { return nullptr; }
jstring JNIEnv::NewStringUTF(const char*) { return nullptr; }
