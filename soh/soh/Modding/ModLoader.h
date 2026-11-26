#pragma once

#ifdef __cplusplus

#include <nlohmann/json.hpp>

// Mods loaded from ocarina-mods on boot, as an array of { "name", "cvars" }.
const nlohmann::json& ModLoader_GetLocalMods();

// Mods the room host applied on this player, same format; empty when not in a room with mods.
const nlohmann::json& ModLoader_GetRoomMods();

// Applies the room host's mods (same format) on top of the player's own settings, restoring the values the
// previous room mods changed first. An empty array just restores them.
void ModLoader_ApplyRoomMods(const nlohmann::json& mods);

#endif
