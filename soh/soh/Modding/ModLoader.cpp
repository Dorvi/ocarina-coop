#include "soh/Modding/ModLoader.h"
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/ShipInit.hpp"
#include "soh/cvar_prefixes.h"
#include "soh/Notification/Notification.h"
#include <ship/Context.h>
#include <libultraship/bridge/consolevariablebridge.h>
#include <spdlog/spdlog.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>
#include <unordered_map>
#include <vector>

/**
 * Data mods
 *
 * On boot, every .json file in <app dir>/ocarina-mods is applied in alphabetical order (later files win):
 *
 *   { "name": "My mod", "cvars": { "gEnhancements.Foo": 1, "gCheats.Bar": 2.5, "gSomething": "text" } }
 *
 * Integers and booleans go through CVarSetInteger, decimals through CVarSetFloat, strings through
 * CVarSetString. Rename a file to anything not ending in .json to disable it.
 *
 * Room mods: the Anchor room host's local mods travel inside the room state and are applied on top of every
 * player's own settings, which are restored when the room mods change or the player disables Anchor.
 */

namespace {

constexpr const char* kModsFolder = "ocarina-mods";

// What a room host may change on other players: gameplay only, never connection, window or input settings.
const char* const kRoomCVarPrefixes[] = { "gMods.", CVAR_CHEAT(""), CVAR_ENHANCEMENT("") };

nlohmann::json sLocalMods = nlohmann::json::array();
nlohmann::json sRoomMods = nlohmann::json::array();
// The player's own value of every CVar the room mods changed; null = it was not set.
std::unordered_map<std::string, nlohmann::json> sRoomBackup;

// shortcut: values stay in the SoH config after a mod is removed; restore the originals if that bites.
bool ApplyCVar(const std::string& name, const nlohmann::json& value) {
    if (value.is_boolean()) {
        CVarSetInteger(name.c_str(), value.get<bool>() ? 1 : 0);
    } else if (value.is_number_integer()) {
        CVarSetInteger(name.c_str(), value.get<int32_t>());
    } else if (value.is_number_float()) {
        CVarSetFloat(name.c_str(), value.get<float>());
    } else if (value.is_string()) {
        CVarSetString(name.c_str(), value.get<std::string>().c_str());
    } else {
        return false;
    }
    // Same as the menu does: re-run the features that depend on this CVar.
    ShipInit::Init(name);
    return true;
}

bool IsValidMod(const nlohmann::json& mod) {
    return mod.is_object() && mod.contains("cvars") && mod["cvars"].is_object();
}

bool IsRoomCVar(const std::string& name) {
    return std::any_of(std::begin(kRoomCVarPrefixes), std::end(kRoomCVarPrefixes),
                       [&](const char* prefix) { return name.rfind(prefix, 0) == 0; });
}

// The CVar's current value, null if unset, nullopt if it has a type mods never set (colors).
std::optional<nlohmann::json> ReadCVar(const std::string& name) {
    auto cvar = CVarGet(name.c_str());
    if (cvar == nullptr) {
        return nlohmann::json(nullptr);
    }
    switch (cvar->Type) {
        case Ship::ConsoleVariableType::Integer:
            return nlohmann::json(cvar->Integer);
        case Ship::ConsoleVariableType::Float:
            return nlohmann::json(cvar->Float);
        case Ship::ConsoleVariableType::String:
            return nlohmann::json(std::string(cvar->String != nullptr ? cvar->String : ""));
        default:
            return std::nullopt;
    }
}

void RestoreRoomBackup() {
    for (const auto& [name, value] : sRoomBackup) {
        if (value.is_null()) {
            CVarClear(name.c_str());
            ShipInit::Init(name);
        } else {
            ApplyCVar(name, value);
        }
    }
    sRoomBackup.clear();
}

void LoadMods() {
    // ShipInit::InitAll also runs after loading a preset or speedrun settings: only apply mods on boot, so they
    // never override what the player just chose.
    static bool sLoaded = false;
    if (sLoaded) {
        return;
    }
    sLoaded = true;

    namespace fs = std::filesystem;
    const fs::path folder = Ship::Context::GetPathRelativeToAppDirectory(kModsFolder);

    std::error_code ec;
    fs::create_directories(folder, ec); // so players can see where mods go
    SPDLOG_INFO("[Mods] Loading mods from {}", folder.string());

    std::vector<fs::path> files;
    for (const auto& entry : fs::directory_iterator(folder, ec)) {
        if (entry.is_regular_file(ec) && entry.path().extension() == ".json") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());

    std::string loaded;
    for (const auto& file : files) {
        try {
            std::ifstream stream(file);
            nlohmann::json mod = nlohmann::json::parse(stream);
            if (!IsValidMod(mod)) {
                SPDLOG_ERROR("[Mods] Skipping {}: missing \"cvars\" object", file.string());
                continue;
            }
            for (const auto& [name, value] : mod["cvars"].items()) {
                if (!ApplyCVar(name, value)) {
                    SPDLOG_WARN("[Mods] {}: unsupported value for {}", file.string(), name);
                }
            }
            const std::string name = mod.value("name", file.stem().string());
            sLocalMods.push_back({ { "name", name }, { "cvars", mod["cvars"] } });
            loaded += (loaded.empty() ? "" : ", ") + name;
        } catch (const std::exception& e) {
            SPDLOG_ERROR("[Mods] Skipping {}: {}", file.string(), e.what());
        }
    }

    if (!loaded.empty()) {
        // Muted: this runs on boot, possibly before audio is ready.
        Notification::Emit({ .prefix = "Mods:", .message = loaded, .mute = true });
    }
}

} // namespace

const nlohmann::json& ModLoader_GetLocalMods() {
    return sLocalMods;
}

const nlohmann::json& ModLoader_GetRoomMods() {
    return sRoomMods;
}

void ModLoader_ApplyRoomMods(const nlohmann::json& mods) {
    // The room state is re-sent on every room settings change.
    if (mods == sRoomMods) {
        return;
    }
    // shortcut: the backup lives in memory, so quitting or crashing while in a room keeps the room values once
    // the config is saved; persist the backup if that bites.
    RestoreRoomBackup();
    sRoomMods = mods;

    if (!mods.is_array()) {
        return;
    }

    std::string applied;
    for (const auto& mod : mods) {
        if (!IsValidMod(mod)) {
            continue;
        }
        for (const auto& [name, value] : mod["cvars"].items()) {
            if (!IsRoomCVar(name)) {
                SPDLOG_WARN("[Mods] Ignoring room mod CVar {}: not a gameplay setting", name);
                continue;
            }
            if (!sRoomBackup.contains(name)) {
                std::optional<nlohmann::json> backup = ReadCVar(name);
                if (!backup.has_value()) {
                    SPDLOG_WARN("[Mods] Ignoring room mod CVar {}: unsupported type", name);
                    continue;
                }
                sRoomBackup[name] = *backup;
            }
            ApplyCVar(name, value);
        }
        const bool hasName = mod.contains("name") && mod["name"].is_string();
        applied += (applied.empty() ? "" : ", ") + (hasName ? mod["name"].get<std::string>() : std::string("?"));
    }

    if (!applied.empty()) {
        Notification::Emit({ .prefix = "Room mods:", .message = applied });
    }
}

static RegisterShipInitFunc initFunc(LoadMods);
