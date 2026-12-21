#include "midnight_mode.hpp"

#include <cctype>
#include <cstdio>
#include <cstdlib>

#include "csv_parser.hpp"
#include "text_renderer.hpp"

namespace saeko {

namespace {

constexpr int kLogicalW = 1280;
constexpr int kLogicalH = 720;
constexpr int kPhoneW = 360;
constexpr int kPhoneH = 480;
constexpr int kMaxSegments = 51;

constexpr float kSegWidth = static_cast<float>(kPhoneW) / static_cast<float>(kMaxSegments);
constexpr float kPlayerHalfW = 10.0f;
constexpr float kPlayerHeight = 20.0f;
constexpr float kMoveSpeed = 165.0f;
constexpr float kGravity = -620.0f;
constexpr float kJumpVel = 340.0f;

// Busca el entero tras '"Key":' dentro de un objeto JSON simple.
bool extract_int_field(const std::string& obj, const char* key, int& out_val) {
    const std::string needle = std::string("\"") + key + "\"";
    std::size_t pos = obj.find(needle);
    if (pos == std::string::npos) {
        return false;
    }
    pos = obj.find(':', pos + needle.size());
    if (pos == std::string::npos) {
        return false;
    }
    ++pos;
    while (pos < obj.size() && std::isspace(static_cast<unsigned char>(obj[pos]))) {
        ++pos;
    }
    if (pos >= obj.size()) {
        return false;
    }
    char* endptr = nullptr;
    const long v = std::strtol(obj.c_str() + pos, &endptr, 10);
    if (endptr == obj.c_str() + pos) {
        return false;
    }
    out_val = static_cast<int>(v);
    return true;
}

std::vector<std::string> extract_object_array(const std::string& json, const char* key) {
    std::vector<std::string> objects;
    const std::string needle = std::string("\"") + key + "\"";
    std::size_t pos = json.find(needle);
    if (pos == std::string::npos) {
        return objects;
    }
    pos = json.find('[', pos + needle.size());
    if (pos == std::string::npos) {
        return objects;
    }
    ++pos;
    while (pos < json.size()) {
        while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) {
            ++pos;
        }
        if (pos >= json.size() || json[pos] == ']') {
            break;
        }
        if (json[pos] == '{') {
            const std::size_t end = json.find('}', pos + 1);
            if (end == std::string::npos) {
                break;
            }
            objects.push_back(json.substr(pos, end - pos + 1));
            pos = end + 1;
        } else {
            ++pos;
        }
    }
    return objects;
}

}  // namespace

bool MidnightMode::load_level(const std::string& rel_path) {
    std::string json;
    if (!read_file_bytes(AssetManager::full_path(rel_path).c_str(), json)) {
        std::printf("[SAEKO][Midnight] No se pudo cargar %s\n", rel_path.c_str());
        return false;
    }

    level_ = SukeboLevel{};
    extract_int_field(json, "Height", level_.height);

    for (const std::string& obj : extract_object_array(json, "Platforms")) {
        SukeboPlatform p;
        if (extract_int_field(obj, "Segment", p.segment) &&
            extract_int_field(obj, "Top", p.top) &&
            extract_int_field(obj, "Bottom", p.bottom)) {
            level_.platforms.push_back(p);
        }
    }
    for (const std::string& obj : extract_object_array(json, "Obstacles")) {
        SukeboPlatform o;
        if (extract_int_field(obj, "Segment", o.segment) &&
            extract_int_field(obj, "Top", o.top) &&
            extract_int_field(obj, "Bottom", o.bottom)) {
            level_.obstacles.push_back(o);
        }
    }
    for (const std::string& obj : extract_object_array(json, "Flowers")) {
        SukeboPoint pt;
        if (extract_int_field(obj, "Left", pt.left) &&
            extract_int_field(obj, "Top", pt.top)) {
            level_.flowers.push_back(pt);
        }
    }
    for (const std::string& obj : extract_object_array(json, "Papers")) {
        SukeboPoint pt;
        if (extract_int_field(obj, "Left", pt.left) &&
            extract_int_field(obj, "Top", pt.top)) {
            level_.papers.push_back(pt);
        }
    }

    const std::size_t saeko_pos = json.find("\"Saeko\"");
    if (saeko_pos != std::string::npos) {
        const std::size_t open = json.find('{', saeko_pos);
        const std::size_t close = (open != std::string::npos) ? json.find('}', open) : std::string::npos;
        if (open != std::string::npos && close != std::string::npos) {
            const std::string sub = json.substr(open, close - open + 1);
            extract_int_field(sub, "Left", level_.saeko_left);
            extract_int_field(sub, "Top", level_.saeko_top);
        }
    }

    level_path_ = rel_path;
    std::printf("[SAEKO][Midnight] Nivel %s cargado (H=%d, plat=%zu, obs=%zu)\n",
                rel_path.c_str(), level_.height,
                level_.platforms.size(), level_.obstacles.size());
    return true;
}

bool MidnightMode::init(AssetManager* assets, const std::string& level_name) {
    assets_ = assets;
    finished_ = false;
    cleared_ = false;

    const std::string rel = "data/sukebo/" +
                            (level_name.empty() ? std::string("normal") : level_name) +
                            ".json";
    if (!load_level(rel)) {
        load_level("data/sukebo/index.json");
    }
    reset_run();
    phase_ = Phase::Title;

    if (assets_) {
        assets_->play_music("midnight", "normal", true);
    }
    return true;
}

void MidnightMode::reset_run() {
    player_x_ = static_cast<float>(kPhoneW) * 0.5f;
    player_y_ = 20.0f;
    vel_x_ = 0.0f;
    vel_y_ = 0.0f;
    on_ground_ = true;
    facing_right_ = true;
    lives_ = 3;
    score_papers_ = 0;
    score_flowers_ = 0;
    invuln_timer_ = 0.0f;
    camera_y_ = 0.0f;

    for (auto& f : level_.flowers) f.collected = false;
    for (auto& p : level_.papers) p.collected = false;
}

void MidnightMode::update(float dt, const InputManager& input) {
    anim_timer_ += dt;

    if (phase_ == Phase::Title) {
        if (input.just_pressed(InputAction::Confirm) ||
            input.just_pressed(InputAction::Start)) {
            phase_ = Phase::Playing;
        }
        return;
    }

    if (phase_ == Phase::StageClear) {
        if (input.just_pressed(InputAction::Confirm)) {
            cleared_ = true;
            finished_ = true;
        }
        return;
    }

    if (phase_ == Phase::GameOver) {
        if (input.just_pressed(InputAction::Confirm)) {
            reset_run();
            phase_ = Phase::Playing;
        } else if (input.just_pressed(InputAction::Cancel)) {
            cleared_ = false;
            finished_ = true;
        }
        return;
    }

    if (invuln_timer_ > 0.0f) {
        invuln_timer_ -= dt;
        if (invuln_timer_ < 0.0f) invuln_timer_ = 0.0f;
    }

    // Movimiento horizontal.
    float move_dir = input.left_stick_x();
    if (input.is_held(InputAction::Left)) move_dir = -1.0f;
    if (input.is_held(InputAction::Right)) move_dir = 1.0f;
    vel_x_ = move_dir * kMoveSpeed;
    if (vel_x_ > 1.0f) facing_right_ = true;
    if (vel_x_ < -1.0f) facing_right_ = false;

    if (on_ground_ &&
        (input.just_pressed(InputAction::Confirm) || input.just_pressed(InputAction::Up))) {
        vel_y_ = kJumpVel;
        on_ground_ = false;
        if (assets_) {
            assets_->play_fx("sukebo_jump");
        }
    }

    const float prev_y = player_y_;
    player_x_ += vel_x_ * dt;
    if (player_x_ < kPlayerHalfW) player_x_ = kPlayerHalfW;
    if (player_x_ > static_cast<float>(kPhoneW) - kPlayerHalfW) {
        player_x_ = static_cast<float>(kPhoneW) - kPlayerHalfW;
    }

    vel_y_ += kGravity * dt;
    player_y_ += vel_y_ * dt;
    on_ground_ = false;

    // Colision con plataformas al caer.
    if (vel_y_ <= 0.0f) {
        const int seg_min = static_cast<int>((player_x_ - kPlayerHalfW) / kSegWidth);
        const int seg_max = static_cast<int>((player_x_ + kPlayerHalfW) / kSegWidth);
        for (const SukeboPlatform& p : level_.platforms) {
            if (p.segment < seg_min || p.segment > seg_max) {
                continue;
            }
            const float top_y = static_cast<float>(p.bottom);
            if (prev_y >= top_y - 2.0f && player_y_ <= top_y) {
                player_y_ = top_y;
                vel_y_ = 0.0f;
                on_ground_ = true;
                break;
            }
        }
    }

    if (player_y_ < 20.0f) {
        player_y_ = 20.0f;
        vel_y_ = 0.0f;
        on_ground_ = true;
    }

    // Coleccionables (flores y papeles).
    for (SukeboPoint& fl : level_.flowers) {
        if (fl.collected) continue;
        const float fx = static_cast<float>(fl.left) * kSegWidth * 0.45f;
        const float fy = static_cast<float>(fl.top);
        if (player_x_ + kPlayerHalfW >= fx - 12.0f &&
            player_x_ - kPlayerHalfW <= fx + 12.0f &&
            player_y_ + kPlayerHeight >= fy - 12.0f &&
            player_y_ <= fy + 16.0f) {
            fl.collected = true;
            ++score_flowers_;
            if (assets_) assets_->play_fx("sukebo_paper");
        }
    }
    for (SukeboPoint& pp : level_.papers) {
        if (pp.collected) continue;
        const float px = static_cast<float>(pp.left) * kSegWidth * 0.45f;
        const float py = static_cast<float>(pp.top);
        if (player_x_ + kPlayerHalfW >= px - 12.0f &&
            player_x_ - kPlayerHalfW <= px + 12.0f &&
            player_y_ + kPlayerHeight >= py - 12.0f &&
            player_y_ <= py + 16.0f) {
            pp.collected = true;
            ++score_papers_;
            if (assets_) assets_->play_fx("sukebo_paper");
        }
    }

    // Colision con obstaculos.
    if (invuln_timer_ <= 0.0f) {
        const int seg_min = static_cast<int>((player_x_ - kPlayerHalfW * 0.7f) / kSegWidth);
        const int seg_max = static_cast<int>((player_x_ + kPlayerHalfW * 0.7f) / kSegWidth);
        for (const SukeboPlatform& o : level_.obstacles) {
            if (o.segment < seg_min || o.segment > seg_max) {
                continue;
            }
            if (player_y_ + kPlayerHeight > static_cast<float>(o.top) &&
                player_y_ < static_cast<float>(o.bottom)) {
                --lives_;
                invuln_timer_ = 1.2f;
                vel_y_ = 220.0f;
                if (assets_) {
                    assets_->play_fx(lives_ <= 0 ? "sukebo_dead" : "sukebo_collide");
                }
                if (lives_ <= 0) {
                    phase_ = Phase::GameOver;
                }
                break;
            }
        }
    }

    // Meta en la parte superior del nivel.
    if (player_y_ >= static_cast<float>(level_.height - 70)) {
        phase_ = Phase::StageClear;
        if (assets_) {
            assets_->play_fx("sukebo_clear");
        }
    }

    // Camara vertical suave.
    const float target_cam = player_y_ - 160.0f;
    const float max_cam = static_cast<float>(level_.height - kPhoneH);
    camera_y_ = target_cam;
    if (camera_y_ < 0.0f) camera_y_ = 0.0f;
    if (max_cam > 0.0f && camera_y_ > max_cam) camera_y_ = max_cam;
}

void MidnightMode::render(SDL_Renderer* renderer) {
    if (!renderer) {
        return;
    }

    if (assets_) {
        if (SDL_Texture* bg = assets_->load_texture("images/midnight/bg/background.png")) {
            SDL_Rect full{0, 0, kLogicalW, kLogicalH};
            SDL_RenderCopy(renderer, bg, nullptr, &full);
        }
    }

    const int phone_x = (kLogicalW - kPhoneW) / 2;
    const int phone_y = (kLogicalH - kPhoneH) / 2;

    SDL_Rect screen_rect{phone_x, phone_y, kPhoneW, kPhoneH};
    SDL_SetRenderDrawColor(renderer, 18, 22, 34, 255);
    SDL_RenderFillRect(renderer, &screen_rect);

    SDL_RenderSetClipRect(renderer, &screen_rect);

    auto world_to_screen_y = [&](int wy) -> int {
        return phone_y + kPhoneH - (wy - static_cast<int>(camera_y_));
    };

    // Plataformas.
    SDL_SetRenderDrawColor(renderer, 120, 145, 180, 255);
    for (const SukeboPlatform& p : level_.platforms) {
        const int sy_top = world_to_screen_y(p.bottom);
        const int sy_bot = world_to_screen_y(p.top);
        if (sy_bot < phone_y || sy_top > phone_y + kPhoneH) continue;
        SDL_Rect r{
            phone_x + static_cast<int>(static_cast<float>(p.segment) * kSegWidth),
            sy_top,
            static_cast<int>(kSegWidth) + 1,
            (sy_bot - sy_top > 2) ? (sy_bot - sy_top) : 3
        };
        SDL_RenderFillRect(renderer, &r);
    }

    // Obstaculos.
    SDL_SetRenderDrawColor(renderer, 220, 65, 70, 255);
    for (const SukeboPlatform& o : level_.obstacles) {
        const int sy_top = world_to_screen_y(o.bottom);
        const int sy_bot = world_to_screen_y(o.top);
        if (sy_bot < phone_y || sy_top > phone_y + kPhoneH) continue;
        SDL_Rect r{
            phone_x + static_cast<int>(static_cast<float>(o.segment) * kSegWidth),
            sy_top,
            static_cast<int>(kSegWidth) + 1,
            (sy_bot - sy_top > 4) ? (sy_bot - sy_top) : 4
        };
        SDL_RenderFillRect(renderer, &r);
    }

    // Meta superior.
    if (assets_) {
        if (SDL_Texture* goal = assets_->load_texture("images/midnight/sukebo/goal.png")) {
            const int gy = world_to_screen_y(level_.height - 30);
            SDL_Rect gr{phone_x + kPhoneW / 2 - 32, gy - 24, 64, 24};
            SDL_RenderCopy(renderer, goal, nullptr, &gr);
        }
    }

    // Flores y papeles.
    SDL_Texture* flower_tex =
        assets_ ? assets_->load_texture("images/midnight/sukebo/flower_alive.png") : nullptr;
    for (const SukeboPoint& fl : level_.flowers) {
        if (fl.collected) continue;
        const int fx = phone_x + static_cast<int>(static_cast<float>(fl.left) * kSegWidth * 0.45f);
        const int fy = world_to_screen_y(fl.top);
        SDL_Rect r{fx - 8, fy - 16, 16, 16};
        if (flower_tex) {
            SDL_RenderCopy(renderer, flower_tex, nullptr, &r);
        } else {
            SDL_SetRenderDrawColor(renderer, 255, 210, 90, 255);
            SDL_RenderFillRect(renderer, &r);
        }
    }

    const int paper_frame = static_cast<int>(anim_timer_ * 6.0f) % 4;
    char paper_buf[64];
    std::snprintf(paper_buf, sizeof(paper_buf),
                  "images/midnight/sukebo/paper/paper_%04d.png", paper_frame);
    SDL_Texture* paper_tex = assets_ ? assets_->load_texture(paper_buf) : nullptr;
    for (const SukeboPoint& pp : level_.papers) {
        if (pp.collected) continue;
        const int px = phone_x + static_cast<int>(static_cast<float>(pp.left) * kSegWidth * 0.45f);
        const int py = world_to_screen_y(pp.top);
        SDL_Rect r{px - 8, py - 16, 16, 16};
        if (paper_tex) {
            SDL_RenderCopy(renderer, paper_tex, nullptr, &r);
        } else {
            SDL_SetRenderDrawColor(renderer, 235, 235, 255, 255);
            SDL_RenderFillRect(renderer, &r);
        }
    }

    // Jugador.
    if (invuln_timer_ <= 0.0f || (static_cast<int>(anim_timer_ * 16.0f) % 2) == 0) {
        const int px = phone_x + static_cast<int>(player_x_);
        const int py = world_to_screen_y(static_cast<int>(player_y_));
        SDL_Texture* ptex =
            assets_ ? assets_->load_texture("images/midnight/sukebo/player.png") : nullptr;
        SDL_Rect pr{px - 12, py - 24, 24, 24};
        if (ptex) {
            SDL_RenderCopyEx(renderer, ptex, nullptr, &pr, 0.0, nullptr,
                             facing_right_ ? SDL_FLIP_NONE : SDL_FLIP_HORIZONTAL);
        } else {
            SDL_SetRenderDrawColor(renderer, 110, 230, 170, 255);
            SDL_RenderFillRect(renderer, &pr);
        }
    }

    // HUD vidas dentro del telefono.
    for (int i = 0; i < 3; ++i) {
        const char* lpath = (i < lives_)
                                ? "images/midnight/sukebo/life_alive.png"
                                : "images/midnight/sukebo/life_dead.png";
        SDL_Texture* ltex = assets_ ? assets_->load_texture(lpath) : nullptr;
        SDL_Rect lr{phone_x + 12 + i * 24, phone_y + 10, 20, 20};
        if (ltex) {
            SDL_RenderCopy(renderer, ltex, nullptr, &lr);
        } else {
            SDL_SetRenderDrawColor(renderer, (i < lives_) ? 240 : 70, 70, 90, 255);
            SDL_RenderFillRect(renderer, &lr);
        }
    }

    // Overlays de estado.
    if (phase_ == Phase::Title) {
        TextRenderer::draw_text_shadow(
            renderer, "MIDNIGHT SUKEBO", phone_x + kPhoneW / 2, phone_y + 160, 2,
            SDL_Color{255, 240, 180, 255}, kPhoneW - 24, true);
        TextRenderer::draw_text_shadow(
            renderer, "Press Confirm to Start", phone_x + kPhoneW / 2, phone_y + 220, 1,
            SDL_Color{230, 230, 255, 255}, kPhoneW - 24, true);
    } else if (phase_ == Phase::StageClear) {
        TextRenderer::draw_text_shadow(
            renderer, "STAGE CLEAR!", phone_x + kPhoneW / 2, phone_y + 180, 2,
            SDL_Color{140, 255, 160, 255}, kPhoneW - 24, true);
        TextRenderer::draw_text_shadow(
            renderer, "Press Confirm to Continue", phone_x + kPhoneW / 2, phone_y + 230, 1,
            SDL_Color{255, 255, 255, 255}, kPhoneW - 24, true);
    } else if (phase_ == Phase::GameOver) {
        TextRenderer::draw_text_shadow(
            renderer, "GAME OVER", phone_x + kPhoneW / 2, phone_y + 180, 2,
            SDL_Color{255, 100, 100, 255}, kPhoneW - 24, true);
        TextRenderer::draw_text_shadow(
            renderer, "Confirm: Retry  |  Cancel: Skip", phone_x + kPhoneW / 2, phone_y + 230, 1,
            SDL_Color{255, 255, 255, 255}, kPhoneW - 24, true);
    }

    SDL_RenderSetClipRect(renderer, nullptr);

    // Marco del telefono encima.
    if (assets_) {
        int pw = 0;
        int ph = 0;
        if (SDL_Texture* phone_tex = assets_->load_texture("images/midnight/bg/phone.png", &pw, &ph)) {
            SDL_Rect pr{(kLogicalW - pw) / 2, (kLogicalH - ph) / 2, pw, ph};
            SDL_RenderCopy(renderer, phone_tex, nullptr, &pr);
        }
    }
}

}  // namespace saeko
