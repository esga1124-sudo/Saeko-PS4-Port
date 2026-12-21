#pragma once

#include <string>
#include "script_engine.hpp"

namespace saeko {

struct GameSettings {
    bool fullscreen = true;
    std::string lang = "en";
    int fx_volume = 5;       // 0..10
    int music_volume = 5;    // 0..10
    bool confirm_circle = false;
    std::string resolution = "1280x720";
    std::string windowed_resolution = "1280x720";
    std::string answer_speed = "speed_normal";
    std::string dialogue_background = "effect_normal";
};

struct SaveData {
    std::string script_path;
    std::string skit;
    std::string saved_at;
    GameState state;
};

struct SaveSlotInfo {
    int slot = 0;            // 0 = AUTO, 1..5 = Manual
    bool occupied = false;
    int chapter = 1;
    std::string script_path;
    std::string skit;
    std::string saved_at;
};

class SaveSystem {
public:
    static constexpr int kSlotCount = 6;  // 0 (Auto) + 1..5 (Manual)
    static constexpr const char* kSaveDir = "/data/SaekoPS4";
    static constexpr const char* kSettingsPath = "/data/SaekoPS4/settings.json";

    static std::string slot_path(int slot);
    static bool ensure_save_dir();

    static bool load_settings(GameSettings& out_cfg);
    static bool save_settings(const GameSettings& cfg);

    static bool has_save_data(int slot = -1);  // -1 = cualquier slot ocupado
    static bool save_game(const SaveData& data, int slot = 0);
    static bool load_game(SaveData& out_data, int slot = 0);
    static SaveSlotInfo get_slot_info(int slot);
};

}  // namespace saeko
