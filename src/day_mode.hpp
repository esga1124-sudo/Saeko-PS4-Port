#pragma once

// phone_mode.hpp - Interfaz del telefono movil (360x480) de SAEKO (PS4).
//
// Carga desde /app0/assets/full_cmp/scripts/prod/<lang>/:
//   - news.csv           (id,day,title,body)
//   - received_box.csv   (id,day,sent_at,address,sub,body)
//   - incoming_calls.csv (day,emoji,received_at,address,length)
//   - objects.csv        (id,variant,order,name,condition,description,quote)
// Soporta dos modos:
//   - Consulta libre (boton Triangulo durante dia/noche).
//   - Fase de medianoche (goto,midnight,...): permite revisar noticias, correo,
//     llamadas y coleccion antes de lanzar el minijuego Sukebo para pasar de dia.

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

class PhoneMode {
public:
    enum class App : std::uint8_t {
        Home = 0,
        News,
        Mail,
        Calls,
        Objects
    };

    PhoneMode() = default;

    bool init(AssetManager* assets, const std::string& language = "en");
    void set_language(const std::string& language);
    void sync_with_game_state(const GameState& state, int active_day = 0);

    // Abre el telefono en modo libre (midnight_phase = false) o fase de medianoche (true).
    void open(bool midnight_phase = false);

    // Devuelve true mientras el movil siga abierto; false cuando se cierra o lanza Sukebo.
    bool update(float dt, const InputManager& input);
    void render(SDL_Renderer* renderer) const;

    bool is_midnight_phase() const { return midnight_phase_; }
    bool consume_sukebo_request() {
        const bool req = sukebo_requested_;
        sukebo_requested_ = false;
        return req;
    }

    App current_app() const { return app_; }

private:
    void load_all_tables();
    std::vector<std::size_t> visible_news() const;
    std::vector<std::size_t> visible_mails() const;
    std::vector<std::size_t> visible_calls() const;
    std::vector<std::size_t> visible_objects() const;
    bool has_unread_mail() const;
    int count_unlocked_objects(const std::vector<std::size_t>& vis_objs) const;

    void render_home(SDL_Renderer* renderer, int sx, int sy) const;
    void render_news(SDL_Renderer* renderer, int sx, int sy) const;
    void render_mail(SDL_Renderer* renderer, int sx, int sy) const;
    void render_calls(SDL_Renderer* renderer, int sx, int sy) const;
    void render_objects(SDL_Renderer* renderer, int sx, int sy) const;

    AssetManager* assets_ = nullptr;
    std::string language_ = "en";

    bool midnight_phase_ = false;
    bool sukebo_requested_ = false;

    App app_ = App::Home;
    int home_cursor_ = 0;      // 0: News, 1: Mail, 2: Calls, 3: Objects, 4: Sukebo (medianoche)
    std::size_t list_cursor_ = 0;
    bool viewing_detail_ = false;
    int scroll_y_ = 0;
    float anim_timer_ = 0.0f;

    std::vector<NewsEntry> news_;
    std::vector<MailEntry> mails_;
    std::vector<CallEntry> calls_;
    std::vector<ObjectEntry> objects_;

    std::unordered_set<std::string> unlocked_objects_;
    std::unordered_map<std::string, std::string> object_variants_;
    int current_day_ = 1;
};

}  // namespace saeko
