#include "ModMenuUI.hpp"
#include "imgui.h"
#include <algorithm>
#include <cctype>
#include <cmath>

namespace caramel_aio {

namespace {
// CaramelClient MenuTheme tokens (glassmorphic dark-navy + caramel-gold)
inline ImVec4 colAbyss(float a = 0.82f)   { return ImVec4(6/255.f, 11/255.f, 26/255.f, a); }
inline ImVec4 colNavy(float a = 0.72f)    { return ImVec4(10/255.f, 19/255.f, 48/255.f, a); }
inline ImVec4 colCaramel(float a = 1.0f)  { return ImVec4(245/255.f, 167/255.f, 66/255.f, a); }
inline ImVec4 colBlue(float a = 1.0f)     { return ImVec4(74/255.f, 120/255.f, 255/255.f, a); }
inline ImVec4 colGreen(float a = 1.0f)    { return ImVec4(47/255.f, 211/255.f, 107/255.f, a); }
inline ImVec4 colRed(float a = 1.0f)      { return ImVec4(255/255.f, 84/255.f, 104/255.f, a); }
inline ImVec4 colText(float a = 1.0f)     { return ImVec4(234/255.f, 240/255.f, 255/255.f, a); }
inline ImVec4 colText2(float a = 1.0f)    { return ImVec4(154/255.f, 168/255.f, 208/255.f, a); }

bool iequalsTrimmed(std::string_view a, std::string_view b) {
    while (!a.empty() && std::isspace(static_cast<unsigned char>(a.front()))) a.remove_prefix(1);
    while (!a.empty() && std::isspace(static_cast<unsigned char>(a.back()))) a.remove_suffix(1);
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

bool glassToggle(const char* label, const char* desc, bool* value) {
    ImGui::PushID(label);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    float h = 44.0f;

    ImGui::InvisibleButton("##card", ImVec2(w, h));
    bool hovered = ImGui::IsItemHovered();
    bool clicked = ImGui::IsItemClicked();
    if (clicked) *value = !*value;

    ImU32 bgCol = hovered ? IM_COL32(20, 34, 78, 195) : IM_COL32(12, 22, 52, 165);
    ImU32 borderCol = *value ? IM_COL32(245, 167, 66, 140) : IM_COL32(255, 255, 255, 28);
    dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), bgCol, 10.0f);
    dl->AddRect(pos, ImVec2(pos.x + w, pos.y + h), borderCol, 10.0f, 0, 1.0f);

    dl->AddText(ImVec2(pos.x + 12.f, pos.y + 7.f), ImGui::ColorConvertFloat4ToU32(colText()), label);
    dl->AddText(ImVec2(pos.x + 12.f, pos.y + 23.f), ImGui::ColorConvertFloat4ToU32(colText2(0.85f)), desc);

    // Smooth pill switch on right
    float sw = 40.0f, sh = 20.0f;
    ImVec2 sp(pos.x + w - sw - 12.f, pos.y + (h - sh) * 0.5f);
    ImU32 pillBg = *value ? ImGui::ColorConvertFloat4ToU32(colGreen()) : IM_COL32(50, 62, 98, 220);
    dl->AddRectFilled(sp, ImVec2(sp.x + sw, sp.y + sh), pillBg, sh * 0.5f);
    float knobX = *value ? (sp.x + sw - sh * 0.5f) : (sp.x + sh * 0.5f);
    dl->AddCircleFilled(ImVec2(knobX, sp.y + sh * 0.5f), 7.5f, IM_COL32(255, 255, 255, 245));

    ImGui::PopID();
    return clicked;
}
} // namespace

ModMenuUI& ModMenuUI::instance() {
    static ModMenuUI inst;
    return inst;
}

void ModMenuUI::open()   { mOpen = true; }
void ModMenuUI::close()  { mOpen = false; }
void ModMenuUI::toggle() { mOpen = !mOpen; }

bool ModMenuUI::handleChatCommand(std::string_view message) {
    if (iequalsTrimmed(message, "/Open")) {
        toggle();
        return true;
    }
    return false;
}

void ModMenuUI::update(float dt) {
    float target = mOpen ? 1.0f : 0.0f;
    float speed = 10.0f;
    mOpenAnim += (target - mOpenAnim) * std::min(1.0f, dt * speed);
    if (std::fabs(target - mOpenAnim) < 0.005f) mOpenAnim = target;
}

void ModMenuUI::renderImGui(const LauncherCheckResult& launcherCheck) {
    if (mOpenAnim <= 0.01f) return;

    auto& fm = FeatureManager::instance();
    auto& cfg = fm.config();
    RgbColor rgb = fm.currentRgbColor();

    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, mOpenAnim);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.f, 16.f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, colAbyss(0.78f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(rgb.r, rgb.g, rgb.b, 0.55f));

    ImGui::SetNextWindowSize(ImVec2(620.f, 430.f), ImGuiCond_FirstUseEver);
    bool openFlag = mOpen;
    if (ImGui::Begin("Platinum  |  /Open", &openFlag,
                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar)) {
        if (!openFlag) mOpen = false;

        if (launcherCheck.isLeviLauncher()) {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.45f, 0.08f, 0.12f, 0.78f));
            ImGui::BeginChild("##levi_warn", ImVec2(0, 44.f), true);
            ImGui::TextColored(colRed(), "%s", launcherCheck.warningBanner.c_str());
            ImGui::EndChild();
            ImGui::PopStyleColor();
            ImGui::Spacing();
        }

        const char* tabs[] = {"Mining & World", "Visuals & RGB", "Player & Immersion", "Performance & HUD"};
        for (int i = 0; i < 4; ++i) {
            if (i > 0) ImGui::SameLine();
            bool active = (mSelectedTab == i);
            ImGui::PushStyleColor(ImGuiCol_Button, active ? colCaramel(0.92f) : colNavy(0.75f));
            ImGui::PushStyleColor(ImGuiCol_Text, active ? colAbyss(1.0f) : colText());
            if (ImGui::Button(tabs[i], ImVec2(140.f, 30.f))) {
                mSelectedTab = i;
            }
            ImGui::PopStyleColor(2);
        }
        ImGui::Spacing();

        ImGui::PushStyleColor(ImGuiCol_ChildBg, colNavy(0.45f));
        ImGui::BeginChild("##content", ImVec2(0, 0), true);

        if (mSelectedTab == 0) {
            glassToggle("3x3 Pickaxe Mining", "Any pickaxe mines a 3x3 face-aligned plane faster", &cfg.mining3x3Enabled);
            ImGui::SliderFloat("Mining Speed Multiplier", &cfg.miningSpeedMultiplier, 1.0f, 5.0f, "%.2fx");
            ImGui::Spacing();
            glassToggle("Timber", "Break a single log to chop the entire tree", &cfg.timberEnabled);
        } else if (mSelectedTab == 1) {
            glassToggle("RGB Tool Outline", "Actions & Stuff style rainbow outline on held tools", &cfg.rgbToolOutlineEnabled);
            glassToggle("Thin RGB Selection Outline", "Thin rainbow wireframe on targeted block", &cfg.thinRgbSelectionOutlineEnabled);
            ImGui::SliderFloat("RGB Cycle Speed", &cfg.rgbCycleSpeed, 0.2f, 4.0f, "%.2fx");
            ImGui::SliderFloat("Selection Thickness", &cfg.selectionOutlineThickness, 0.5f, 3.0f, "%.1fpx");
            ImGui::Spacing();
            glassToggle("Mojang Studios Intro Splash", "Animated 66-frame Mojang loading screen", &cfg.customLoadingScreenEnabled);
        } else if (mSelectedTab == 2) {
            glassToggle("Joyful Motions", "Enhanced player combat, swim, and movement animations", &cfg.joyfulMotionsEnabled);
            glassToggle("Lively Turtle Helmet", "Animated turtle crest that hides below 40% HP", &cfg.livelyTurtleHelmetEnabled);
            glassToggle("Traveler's Lantern", "Hands-free swinging belt lantern dynamic light", &cfg.travelersLanternEnabled);
            glassToggle("Snappy Blocks", "Pop-in block placement & bouncy drop pickup", &cfg.snappyBlocksEnabled);
        } else {
            glassToggle("Sodium Optimizer", "Chunk & entity culling for higher FPS", &cfg.sodiumOptimizerEnabled);
            glassToggle("Distant Horizons LOD", "Extended LOD terrain & horizon fog", &cfg.distantHorizonsLodEnabled);
            ImGui::SliderInt("LOD Distance (Chunks)", &cfg.distantHorizonsChunks, 32, 256);
            ImGui::Spacing();
            glassToggle("Jade HUD", "Show block, mob, and container tooltip", &cfg.jadeHudEnabled);
            glassToggle("Spatial GUI", "3D floating inventory & container panels", &cfg.spatialGuiEnabled);
        }

        ImGui::EndChild();
        ImGui::PopStyleColor();
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(4);
}

} // namespace caramel_aio
