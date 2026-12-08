#include "HookRuntime.hpp"

#include "generated/PlatinumTargets.hpp"

#include <pl/memory/Hook.hpp>
#include <pl/memory/HookTarget.hpp>
#include <pl/memory/PrologueVerify.hpp>

#include <android/log.h>
#include <dlfcn.h>
#include <link.h>

#include <atomic>
#include <cstring>
#include <mutex>

#define HLOG(...) __android_log_print(ANDROID_LOG_INFO, "Platinum", __VA_ARGS__)

namespace platinum::hookrt {
namespace {

std::mutex g_mutex;
std::atomic<bool> g_initialized{false};
std::atomic<bool> g_exact{false};
uintptr_t g_base = 0;
std::string g_path;
std::vector<TargetState> g_targets;

int find_module(struct dl_phdr_info* info, size_t, void*) {
  if (info == nullptr || info->dlpi_name == nullptr) return 0;
  const char* name = info->dlpi_name;
  const char* slash = std::strrchr(name, '/');
  const char* base = slash ? slash + 1 : name;
  if (std::strcmp(base, "libminecraftpe.so") != 0) return 0;
  g_base = static_cast<uintptr_t>(info->dlpi_addr);
  g_path = name;
  return 1;
}

uintptr_t lookup_symbol(const char* name) {
  if (name == nullptr || *name == '\0') return 0;
  // The engine is loaded by the launcher, so its symbols are normally in the global scope.
  void* addr = dlsym(RTLD_DEFAULT, name);
  if (addr != nullptr) return reinterpret_cast<uintptr_t>(addr);
  // A launcher that loaded the module with RTLD_LOCAL hides it from RTLD_DEFAULT. NOLOAD returns a
  // handle to the already-mapped library without running its initialisers a second time.
  if (!g_path.empty()) {
    void* handle = dlopen(g_path.c_str(), RTLD_NOW | RTLD_NOLOAD);
    if (handle != nullptr) {
      addr = dlsym(handle, name);
      dlclose(handle);
      if (addr != nullptr) return reinterpret_cast<uintptr_t>(addr);
    }
  }
  return 0;
}

bool plausible_instruction(uintptr_t address) {
  if (!pl::memory::isHookAddressSane(address)) return false;
  const auto region = pl::memory::queryMemoryRegion(address);
  if (!region.readable() || !region.executable()) return false;
  std::uint32_t word = 0;
  std::memcpy(&word, reinterpret_cast<const void*>(address), sizeof(word));
  return pl::memory::IsPlausibleInstructionBoundary(word);
}

std::string hex(uintptr_t value) {
  char buf[24];
  std::snprintf(buf, sizeof(buf), "0x%zx", static_cast<size_t>(value));
  return buf;
}

}  // namespace

bool initialize() {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_initialized.load()) return g_base != 0;

  g_base = 0;
  g_path.clear();
  dl_iterate_phdr(find_module, nullptr);
  if (g_base == 0) {
    HLOG("hook runtime: libminecraftpe.so is not loaded yet");
    g_initialized.store(true);
    return false;
  }

  bool exact = true;
  for (size_t i = 0; i < generated::kFingerprintCount; ++i) {
    const auto& fp = generated::kFingerprints[i];
    const uintptr_t addr = lookup_symbol(fp.symbol);
    if (addr == 0) {
      exact = false;
      HLOG("fingerprint %s: not exported", fp.symbol);
      continue;
    }
    const uintptr_t delta = addr - g_base;
    if (delta != fp.rva) {
      exact = false;
      HLOG("fingerprint %s: at %s, archive says %s (build differs)",
           fp.symbol, hex(delta).c_str(), hex(fp.rva).c_str());
    }
  }
  g_exact.store(exact);

  g_targets.clear();
  g_targets.reserve(generated::kTargetCount);
  for (size_t i = 0; i < generated::kTargetCount; ++i) {
    TargetState state;
    state.id = generated::kTargets[i].id;
    state.symbol = generated::kTargets[i].symbol;
    g_targets.push_back(std::move(state));
  }

  g_initialized.store(true);
  HLOG("hook runtime: base=%s exact_build=%s targets=%zu", hex(g_base).c_str(),
       exact ? "yes" : "no", generated::kTargetCount);
  return true;
}

bool exact_build() { return g_exact.load(); }

uintptr_t module_base() { return g_base; }

const std::string& module_path() { return g_path; }

uintptr_t symbol_address(const char* name) { return lookup_symbol(name); }

int index_of(const char* id) {
  if (id == nullptr) return -1;
  for (size_t i = 0; i < generated::kTargetCount; ++i) {
    if (std::strcmp(generated::kTargets[i].id, id) == 0) return static_cast<int>(i);
  }
  return -1;
}

uintptr_t resolve(uint32_t index, std::string* reason) {
  if (index >= generated::kTargetCount) {
    if (reason) *reason = "no such target";
    return 0;
  }
  const auto& spec = generated::kTargets[index];
  TargetState* state = nullptr;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (index < g_targets.size()) state = &g_targets[index];
  }

  uintptr_t address = 0;
  std::string why;

  if (spec.symbol != nullptr && *spec.symbol != '\0') {
    address = lookup_symbol(spec.symbol);
    if (address == 0) why = "symbol not exported by this build";
  } else {
    if (!g_exact.load()) {
      why = "no exported symbol and the build fingerprint does not match the archive";
    } else if (g_base == 0) {
      why = "game module not mapped";
    } else {
      address = g_base + spec.rva;
    }
  }

  if (address != 0 && !plausible_instruction(address)) {
    why = "resolved address is not a plausible instruction in an executable mapping";
    address = 0;
  }

  if (state != nullptr) {
    std::lock_guard<std::mutex> lock(g_mutex);
    state->address = address;
    state->resolved = address != 0;
    state->reason = why;
  }
  if (reason) *reason = why;
  return address;
}

bool install(uint32_t index, void* detour, void** original, const char* label) {
  std::string why;
  const uintptr_t address = resolve(index, &why);
  if (address == 0) {
    HLOG("hook %s: not installed (%s)", label, why.c_str());
    return false;
  }
  if (detour == nullptr || original == nullptr) return false;
  const int rc = pl::memory::hook(reinterpret_cast<void*>(address), detour, original,
                                  pl::memory::HookPriority::Normal, label);
  const bool ok = rc == 0;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (index < g_targets.size()) {
      g_targets[index].installed = ok;
      if (!ok) g_targets[index].reason = "hook backend refused the install";
    }
  }
  HLOG("hook %s: %s at %s", label, ok ? "installed" : "FAILED", hex(address).c_str());
  return ok;
}

void uninstall(uint32_t index, void* detour) {
  if (index >= generated::kTargetCount) return;
  uintptr_t address = 0;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (index < g_targets.size()) {
      address = g_targets[index].address;
      g_targets[index].installed = false;
    }
  }
  if (address != 0 && detour != nullptr) {
    pl::memory::unhook(reinterpret_cast<void*>(address), detour);
  }
}

const std::vector<TargetState>& targets() { return g_targets; }

int installed_count() {
  std::lock_guard<std::mutex> lock(g_mutex);
  int n = 0;
  for (const auto& t : g_targets) n += t.installed ? 1 : 0;
  return n;
}

int resolved_count() {
  std::lock_guard<std::mutex> lock(g_mutex);
  int n = 0;
  for (const auto& t : g_targets) n += t.resolved ? 1 : 0;
  return n;
}

std::string summary() {
  std::lock_guard<std::mutex> lock(g_mutex);
  int installed = 0;
  for (const auto& t : g_targets) installed += t.installed ? 1 : 0;
  char buf[96];
  std::snprintf(buf, sizeof(buf), "%d/%zu hooks live, %s build", installed, g_targets.size(),
                g_exact.load() ? "exact" : "other");
  return buf;
}

bool is_executable_in_module(uintptr_t address) {
  if (address == 0) return false;
  const auto region = pl::memory::queryMemoryRegion(address);
  return region.readable() && region.executable();
}

}  // namespace platinum::hookrt
