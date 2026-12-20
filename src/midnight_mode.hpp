#pragma once

// midnight_mode.hpp - Minijuego "sukebo" / fase de medianoche de SAEKO (PS4).
//
// Carga niveles JSON desde /app0/assets/full_cmp/data/sukebo/ (normal.json / index.json),
// renderiza en el area de telefono 360x480 centrada en el lienzo 1280x720 y gestiona
// fisicas 2D de plataformas, obstaculos, coleccionables, vidas y condiciones de fin.

#include <SDL2/SDL.h>

#include <cstdint>
#include <string>
#include <vector>

#include "assets.hpp"
#include "input.hpp"

namespace saeko {

struct SukeboPlatform {
    int segment = 0;
    int top = 0;
    int bottom = 0;
};

struct SukeboPoint {
    int left = 0;
    int top = 0;
    bool collected = false;
};

struct SukeboLevel {
    int height = 1850;
    std::vector<SukeboPlatform> platforms;
    std::vector<SukeboPlatform> obstacles;
    std::vector<SukeboPoint> flowers;
    std::vector<SukeboPoint> papers;
    int saeko_left = 999;
    int saeko_top = 9999;
};

class MidnightMode {
public:
    enum class Phase : std::uint8_t {
        Title = 0,
        Playing,
        StageClear,
        GameOver
    };

    MidnightMode() = default;

    // Inicializa el minijuego cargando data/sukebo/normal.json (o index.json).
    bool init(AssetManager* assets, const std::string& level_name = "normal");

    void update(float dt, const InputManager& input);
    void render(SDL_Renderer* renderer);

    bool is_finished() const { return finished_; }
    bool was_cleared() const { return cleared_; }

private:
    bool load_level(const std::string& rel_path);
    void reset_run();

    AssetManager* assets_ = nullptr;
    SukeboLevel level_;
    std::string level_path_;

    Phase phase_ = Phase::Title;
    bool finished_ = false;
    bool cleared_ = false;

    // Estado del jugador en coordenadas del telefono (ancho 360, Y mundo hacia arriba).
    float player_x_ = 180.0f;
    float player_y_ = 20.0f;
    float vel_x_ = 0.0f;
    float vel_y_ = 0.0f;
    bool on_ground_ = false;
    bool facing_right_ = true;

    int lives_ = 3;
    int score_papers_ = 0;
    int score_flowers_ = 0;
    float invuln_timer_ = 0.0f;
    float anim_timer_ = 0.0f;
    float camera_y_ = 0.0f;
};

}  // namespace saeko
