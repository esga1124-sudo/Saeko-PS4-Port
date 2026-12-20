#pragma once

// save_system.hpp - Persistencia en /data/SaekoPS4/ para SAEKO (PS4).
//
// Reglas (AGENTS.md 3.1, 3.2 y 3.4):
//   - Directorio exclusivo: /data/SaekoPS4/ (verificado con stat() + mkdir()).
//   - settings.json: idioma, volumenes BGM/FX, velocidad, fondo y ConfirmCircle.
//   - save_slot0.json: progreso completo de GameState + script/skit actual.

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
    GameState state;
};

class SaveSystem {
public:
    static constexpr const char* kSaveDir = "/data/SaekoPS4";
    static constexpr const char* kSettingsPath = "/data/SaekoPS4/settings.json";
    static constexpr const char* kSaveSlotPath = "/data/SaekoPS4/save_slot0.json";

    // Garantiza que /data/SaekoPS4 exista usando stat() + mkdir(..., 0777).
    static bool ensure_save_dir();

    // Configuracion de usuario (/data/SaekoPS4/settings.json).
    static bool load_settings(GameSettings& out_cfg);
    static bool save_settings(const GameSettings& cfg);

    // Progreso de partida (/data/SaekoPS4/save_slot0.json).
    static bool has_save_data();
    static bool save_game(const SaveData& data);
    static bool load_game(SaveData& out_data);
};

}  // namespace saeko