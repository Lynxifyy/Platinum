#include <cstdio>

extern "C" void* PLGetModRegistration();

// The registration layout the mod exposes; ModContext is opaque to the host harness.
struct Registration {
  void* instance;
  bool (*load)(void*, void*);
  bool (*enable)(void*, void*);
  bool (*disable)(void*, void*);
  bool (*unload)(void*, void*);
};

int main() {
  auto* registration = static_cast<Registration*>(PLGetModRegistration());
  if (registration == nullptr) {
    std::printf("FAIL: no registration\n");
    return 1;
  }
  int context = 0;
  void* ctx = &context;
  const bool loaded = registration->load(registration->instance, ctx);
  const bool enabled = registration->enable(registration->instance, ctx);
  const bool disabled = registration->disable(registration->instance, ctx);
  const bool unloaded = registration->unload(registration->instance, ctx);
  std::printf("load=%d enable=%d disable=%d unload=%d\n", loaded, enabled, disabled, unloaded);
  return (loaded && enabled && disabled && unloaded) ? 0 : 1;
}
