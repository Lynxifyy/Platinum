#include "Modules.hpp"

#include "PlatinumCore.hpp"

#include <pl/ModMenu.hpp>
#include <pl/ModMenuConfig.hpp>

#include <android/log.h>

#include <cstdint>
#include <string>
#include <vector>

#define MLOG(...) __android_log_print(ANDROID_LOG_INFO, "Platinum", __VA_ARGS__)

namespace platinum::modules {
namespace {

using pl::modmenu::ConfigControlTypeV2;
using pl::modmenu::ConfigNodeV2;
using pl::modmenu::ConfigOptionV2;
using pl::modmenu::ConfigSchemaBuilder;

constexpr const char* kMenuModule = "platinum.menu";

struct OverlayModule {
  const char* id;
  const char* name;
  const char* description;
};

// Registered as real modules so the launcher draws their commands; their switches also appear in
// the Platinum page and are mirrored both ways.
constexpr OverlayModule kOverlays[] = {
    {"platinum.hud.panel", "HUD Panel",
     "Master switch for the Platinum HUD. Individual readouts are on the Platinum page."},
    {"platinum.visual.crosshair", "Crosshair",
     "Screen-space crosshair drawn by Platinum. It is not the game's block-selection outline."},
    {"platinum.pvp.tap_marker", "Tap Marker", "Fading marker at each touch-down."},
    {"platinum.visual.lantern", "Traveler's Lantern",
     "Screen-space belt lantern that sways with movement."},
    {"platinum.visual.hit_flash", "Hit Flash",
     "Red border when a frame runs far over the recent average. It reports a hitch, it does not "
     "cause one."},
};

bool is_overlay(const std::string& id) {
  for (const auto& overlay : kOverlays) {
    if (id == overlay.id) return true;
  }
  return false;
}

const char* category_label(int32_t code) {
  switch (code) {
    case 0: return "FPS";
    case 1: return "Visual";
    case 2: return "HUD";
    case 3: return "PvP";
    case 4: return "System";
    default: return "Other";
  }
}

const char* category_id(int32_t code) {
  switch (code) {
    case 0: return "fps";
    case 1: return "visual";
    case 2: return "hud";
    case 3: return "pvp";
    case 4: return "system";
    default: return "other";
  }
}

std::string setting_value(const std::string& module, const std::string& key, bool* on) {
  if (key.empty()) {
    *on = pc::module_on(module.c_str());
    return *on ? "true" : "false";
  }
  const std::string full = module + "/" + key;
  char buf[128];
  const uintptr_t n = pl_get_text(full.c_str(), buf, sizeof(buf));
  return std::string(buf, n < sizeof(buf) ? n : 0);
}

/// Side effects that must run whenever a switch or a setting changes.
void apply_side_effects() {
  // The input scheduler reads its numbers from the store on every event, but the burst target has to
  // be pushed once so a running burst picks up a slider move immediately.
  pl_cps_configure(static_cast<float>(pc::module_number("platinum.pvp.cps_cap", "cap", 12)),
                   static_cast<float>(pc::module_number("platinum.pvp.cps_boost", "target", 16)),
                   static_cast<float>(pc::module_number("platinum.pvp.cps_boost", "jitter", 0.25)));
}

void on_overlay_toggle(std::string_view moduleId, bool enabled) {
  pl_set_bool(std::string(moduleId).c_str(), enabled ? 1 : 0);
  apply_side_effects();
}

void on_menu_toggle(std::string_view moduleId, bool enabled) {
  (void)moduleId;
  pl_set_bool(kMenuModule, enabled ? 1 : 0);
}

void on_menu_config(std::string_view moduleId, std::string_view key, std::string_view value) {
  (void)moduleId;
  const std::string k(key);
  if (k.empty()) return;
  const std::string v(value);

  if (k == "platinum.sys.reset") {
    pl_reset_defaults();
    sync_overlay_modules();
    apply_side_effects();
    MLOG("modules: settings reset to defaults");
    return;
  }
  if (k == "platinum.sys.profile/name") {
    apply_profile(v);
    return;
  }
  if (k.find('/') == std::string::npos) {
    // A module switch.
    pl_set_bool(k.c_str(), (v == "true" || v == "1" || v == "on") ? 1 : 0);
    if (is_overlay(k)) {
      pl::modmenu::setModuleEnabled(k, v == "true" || v == "1" || v == "on");
    }
    apply_side_effects();
    return;
  }
  const auto slash = k.find('/');
  const std::string module = k.substr(0, slash);
  const std::string config = k.substr(slash + 1);
  pc::set_module_config(module.c_str(), config.c_str(), v);
  apply_side_effects();
}

/// Adds the legacy config list for an overlay module from the catalogue.
void add_overlay_configs(pl::modmenu::ModuleBuilder& builder, const std::string& id) {
  const uint32_t total = pl_module_count();
  for (uint32_t i = 0; i < total; ++i) {
    if (pc::module_id(i) != id) continue;
    const uint32_t configs = pl_module_config_count(i);
    for (uint32_t c = 0; c < configs; ++c) {
      const int32_t kind = pl_config_kind(i, c);
      pl::modmenu::ConfigType type = pl::modmenu::ConfigType::Text;
      switch (kind) {
        case 0: type = pl::modmenu::ConfigType::Toggle; break;
        case 1: type = pl::modmenu::ConfigType::SliderInt; break;
        case 2: type = pl::modmenu::ConfigType::SliderFloat; break;
        case 3: type = pl::modmenu::ConfigType::Radio; break;
        case 5: type = pl::modmenu::ConfigType::Keybind; break;
        default: type = pl::modmenu::ConfigType::Text; break;
      }
      builder.config(pc::config_field(i, c, 0), pc::config_field(i, c, 1), type,
                     pc::config_field(i, c, 2), pc::config_field(i, c, 3),
                     pc::config_field(i, c, 4));
    }
    return;
  }
}

ConfigControlTypeV2 node_type(int32_t kind) {
  switch (kind) {
    case 0: return ConfigControlTypeV2::Toggle;
    case 1: return ConfigControlTypeV2::SliderInt;
    case 2: return ConfigControlTypeV2::SliderFloat;
    case 3: return ConfigControlTypeV2::Choice;
    case 5: return ConfigControlTypeV2::Keybind;
    default: return ConfigControlTypeV2::Text;
  }
}

std::string build_schema() {
  ConfigSchemaBuilder builder;
  builder.defaultCategory("fps");
  builder.category("fps", "FPS and pacing",
                   "Frame pacing, the display period and the frame statistics.");
  builder.category("visual", "Visual", "World-pass colour grading and screen-space overlays.");
  builder.category("hud", "HUD", "Readouts drawn by Platinum's own overlay.");
  builder.category("pvp", "PvP", "Input timing, CPS and look sensitivity.");
  builder.category("system", "System", "Profiles, logging and the panic switch.");

  const uint32_t total = pl_module_count();
  for (uint32_t i = 0; i < total; ++i) {
    const std::string id = pc::module_id(i);
    const int32_t category = pl_module_category(i);
    if (id == kMenuModule) continue;

    if (id == "platinum.sys.reset") {
      ConfigNodeV2 node;
      node.id = "reset";
      node.key = id;
      node.category = "system";
      node.title = "Reset to Defaults";
      node.description = "Restores every module and setting to its default.";
      node.type = ConfigControlTypeV2::Button;
      node.actionValue = "true";
      builder.node(std::move(node));
      continue;
    }

    ConfigNodeV2 toggle;
    toggle.id = id;
    toggle.key = id;
    toggle.category = category_id(category);
    toggle.title = pc::module_name(i);
    toggle.description = pc::module_description(i);
    toggle.type = ConfigControlTypeV2::Toggle;
    toggle.defaultValue = pl_module_default_on(i) ? "true" : "false";
    bool on = false;
    toggle.currentValue = setting_value(id, "", &on);
    toggle.hasCurrentValue = true;
    builder.node(std::move(toggle));

    const uint32_t configs = pl_module_config_count(i);
    for (uint32_t c = 0; c < configs; ++c) {
      const int32_t kind = pl_config_kind(i, c);
      ConfigNodeV2 node;
      node.id = id + "/" + pc::config_field(i, c, 0);
      node.key = id + "/" + pc::config_field(i, c, 0);
      node.category = category_id(category);
      node.title = pc::config_field(i, c, 1);
      node.type = node_type(kind);
      node.defaultValue = pc::config_field(i, c, 2);
      node.minValue = pc::config_field(i, c, 3);
      node.maxValue = pc::config_field(i, c, 4);
      bool dummy = false;
      node.currentValue = setting_value(id, pc::config_field(i, c, 0), &dummy);
      node.hasCurrentValue = true;
      if (kind == 3) {
        node.choiceStyle = pl::modmenu::ConfigChoiceStyleV2::Dropdown;
        const uint32_t options = pl_config_option_count(i, c);
        for (uint32_t o = 0; o < options; ++o) {
          ConfigOptionV2 option;
          option.value = pc::config_option(i, c, o);
          option.label = option.value;
          node.options.push_back(std::move(option));
        }
      }
      // A setting is only meaningful while its module is on; the menu greys it out otherwise.
      pl::modmenu::ConfigConditionV2 visible;
      visible.key = id;
      visible.op = pl::modmenu::ConfigConditionOpV2::Truthy;
      node.visibleWhen.push_back(std::move(visible));
      builder.node(std::move(node));
    }
  }
  return builder.toJson();
}

std::vector<std::string> g_registered;

}  // namespace

std::string display_name(uint32_t index) {
  const std::string label = category_label(pl_module_category(index));
  return "[" + label + "] " + pc::module_name(index);
}

bool register_all() {
  if (!g_registered.empty()) return true;

  for (const auto& overlay : kOverlays) {
    pl::modmenu::ModuleBuilder builder(overlay.id, overlay.name);
    builder.description(overlay.description)
        .modId("platinum")
        .defaultEnabled(pc::module_on(overlay.id))
        .onToggle(on_overlay_toggle)
        .onConfigChanged([](std::string_view moduleId, std::string_view key,
                            std::string_view value) {
          const auto slash = std::string(moduleId).find('/');
          const std::string module = slash == std::string::npos
                                         ? std::string(moduleId)
                                         : std::string(moduleId).substr(0, slash);
          pc::set_module_config(module.c_str(), std::string(key).c_str(), std::string(value));
          apply_side_effects();
        });
    add_overlay_configs(builder, overlay.id);
    if (builder.registerModule()) {
      g_registered.emplace_back(overlay.id);
    } else {
      MLOG("modules: failed to register %s", overlay.id);
    }
  }

  {
    pl::modmenu::ModuleBuilder builder(kMenuModule, "Platinum");
    builder.description(
                "Native FPS, pacing, visual and input toolkit for Bedrock 1.26.60.4 on "
                "CaramelClient. Every switch on this page is implemented; the blocked features and "
                "their missing data are listed in the mod's FEATURES document.")
        .modId("platinum")
        .defaultEnabled(true)
        .hideInHudEditor(true)
        .onToggle(on_menu_toggle)
        .onConfigChanged(on_menu_config);
    if (builder.registerModule()) {
      g_registered.emplace_back(kMenuModule);
      const std::string schema = build_schema();
      if (pl::modmenu::setConfigSchemaJson(kMenuModule, schema)) {
        MLOG("modules: schema accepted (%zu bytes, %u catalogue entries)", schema.size(),
             static_cast<unsigned>(pl_module_count()));
      } else {
        MLOG("modules: schema rejected (%zu bytes)", schema.size());
      }
    } else {
      MLOG("modules: failed to register the Platinum page");
    }
  }
  return !g_registered.empty();
}

void unregister_all() {
  for (const auto& id : g_registered) {
    pl::modmenu::unregisterModule(id);
  }
  g_registered.clear();
}

void sync_overlay_modules() {
  for (const auto& overlay : kOverlays) {
    pl::modmenu::setModuleEnabled(overlay.id, pc::module_on(overlay.id));
  }
}

bool apply_profile(const std::string& name) {
  if (pl_profile_apply(name.c_str()) == 0) return false;
  pl_set_text("platinum.sys.profile/name", name.c_str());
  sync_overlay_modules();
  apply_side_effects();
  return true;
}

std::string current_profile() { return pc::module_text("platinum.sys.profile", "name"); }

}  // namespace platinum::modules
