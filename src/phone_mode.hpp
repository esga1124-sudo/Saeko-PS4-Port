#pragma once

// phone_mode.hpp - Interfaz fiel al original de SAEKO (PS4, 1280x720).

#include <SDL2/SDL.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "assets.hpp"
#include "input.hpp"
#include "script_engine.hpp"

namespace saeko {

struct NewsEntry {
    std::string id;
    int day = 1;
    std::string title;
    std::string body;
};

struct MailEntry {
    std::string id;
    int day = 1;
    std::string sent_at;
    std::string address;
    std::string subject;
    std::string body;
    bool read = false;
};

struct CallEntry {
    int day = 1;
    std::string emoji;
    std::string received_at;
    std::string address;
    std::string length;
};

struct ObjectEntry {
    std::string id;
    std::string variant;
    int order = 0;
    std::string name;
    std::string condition;
    std::string description;
    std::string quote;
};

struct NovelEntry {
    std::string section;
    int from_day = 1;
    std::string body;
};

class PhoneMode {
public:
    enum class App : std::uint8_t {
        Home = 0,
        Mail,
        JLand,
        Calls,
        News,
        Objects
    };

    enum class ExternalAction : std::uint8_t {
        None = 0,
        StartSukebo,
        OpenSave,
        OpenLoad,
        OpenSettings,
        ExitToTitle
    };

    PhoneMode() = default;

    bool init(AssetManager* assets, const std::string& language = "en");
    void set_language(const std::string& language);
    void sync_with_game_state(const GameState& state, int active_day = 0);

    void open(bool midnight_phase = false);

    // Devuelve true mientras el movil siga abierto; false cuando se cierra o dispara una accion externa.
    bool update(float dt, const InputManager& input);
    void render(SDL_Renderer* renderer) const;

    bool is_midnight_phase() const { return midnight_phase_; }
    ExternalAction consume_action() {
        const ExternalAction act = pending_action_;
        pending_action_ = ExternalAction::None;
        return act;
    }

    App current_app() const { return app_; }

private:
    void load_all_tables();
    std::vector<std::size_t> visible_news() const;
    std::vector<std::size_t> visible_mails() const;
    std::vector<std::size_t> visible_calls() const;
    std::vector<std::size_t> visible_objects() const;
    std::vector<std::size_t> visible_novels() const;
    bool has_unread_mail() const;

    void draw_layer(SDL_Renderer* renderer, const std::string& rel_path) const;
    void render_status_bar(SDL_Renderer* renderer, int sx, int sy) const;
    void render_home(SDL_Renderer* renderer, int sx, int sy) const;
    void render_news(SDL_Renderer* renderer, int sx, int sy) const;
    void render_mail(SDL_Renderer* renderer, int sx, int sy) const;
    void render_jland(SDL_Renderer* renderer, int sx, int sy) const;
    void render_calls(SDL_Renderer* renderer, int sx, int sy) const;
    void render_objects(SDL_Renderer* renderer, int sx, int sy) const;

    AssetManager* assets_ = nullptr;
    std::string language_ = "en";

    bool midnight_phase_ = false;
    ExternalAction pending_action_ = ExternalAction::None;

    App app_ = App::Home;
    int home_cursor_ = 0;      // Cuadricula 3x3: 0..8
    std::size_t list_cursor_ = 0;
    bool viewing_detail_ = false;
    int scroll_y_ = 0;
    float anim_timer_ = 0.0f;

    int rin_dir_ = 0;          // 0: idle, 1: up, 2: down, 3: left, 4: right
    float rin_dir_timer_ = 0.0f;

    std::vector<NewsEntry> news_;
    std::vector<MailEntry> mails_;
    std::vector<CallEntry> calls_;
    std::vector<ObjectEntry> objects_;
    std::vector<NovelEntry> novels_;

    std::unordered_set<std::string> unlocked_objects_;
    std::unordered_map<std::string, std::string> object_variants_;
    int current_day_ = 1;
};

}  // namespace saeko
