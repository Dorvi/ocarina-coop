#include "soh/Modding/ModLoader.h"
#include "soh/SohGui/SohGui.hpp"
#include "soh/SohGui/SohMenu.h"
#include "soh/SohGui/UIWidgets.hpp"

namespace SohGui {
extern std::shared_ptr<SohMenu> mSohMenu;
} // namespace SohGui

/**
 * Enhancements > Mods: lists the active data mods (see ModLoader.h) and the settings each one changes.
 */

static void DrawModList(const nlohmann::json& mods) {
    if (!mods.is_array() || mods.empty()) {
        ImGui::TextDisabled("None");
        return;
    }
    for (const auto& mod : mods) {
        if (!mod.is_object()) {
            continue;
        }
        const bool hasName = mod.contains("name") && mod["name"].is_string();
        ImGui::BulletText("%s", hasName ? mod["name"].get<std::string>().c_str() : "?");
        if (mod.contains("cvars") && mod["cvars"].is_object()) {
            ImGui::Indent();
            for (const auto& [name, value] : mod["cvars"].items()) {
                ImGui::TextDisabled("%s = %s", name.c_str(), value.dump().c_str());
            }
            ImGui::Unindent();
        }
    }
}

static void ModsMenu(WidgetInfo& info) {
    ImGui::SeparatorText("Your Mods (ocarina-mods folder)");
    DrawModList(ModLoader_GetLocalMods());

    ImGui::Spacing();
    ImGui::SeparatorText("Room Mods (from the Anchor room host)");
    DrawModList(ModLoader_GetRoomMods());
}

static void RegisterModsMenu() {
    WidgetPath path = { "Enhancements", "Mods", SECTION_COLUMN_1 };
    SohGui::mSohMenu->AddSidebarEntry("Enhancements", path.sidebarName, 1);
    SohGui::mSohMenu->AddWidget(path, "ModsMenu", WIDGET_CUSTOM).CustomFunction(ModsMenu).HideInSearch(true);
}

static RegisterMenuInitFunc menuInitFunc(RegisterModsMenu);
