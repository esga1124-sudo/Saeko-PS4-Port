#include "phone_mode.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "csv_parser.hpp"
#include "text_renderer.hpp"
#include "trophy_system.hpp"

namespace saeko {

namespace {

constexpr int kCanvasW = 1280;
constexpr int kCanvasH = 720;

// Area interna de la pantalla LCD dentro del lienzo 1280x720 (equivalente a 640x360 * 2).
constexpr int kLcdX = 432;
constexpr int kLcdY = 124;
constexpr int kLcdW = 416;
constexpr int kLcdH = 384;

std::string pad4(int n) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%04d", n);
    return std::string(buf);
}

std::string table_path_with_fallback(const std::string& lang, const char* filename) {
    const std::string primary =
        AssetManager::full_path("scripts/prod/" + lang + "/" + filename);
    std::string bytes;
    if (read_file_bytes(primary.c_str(), bytes)) {
        return primary;
    }
    return AssetManager::full_path(std::string("scripts/prod/en/") + filename);
}

}  // namespace

bool PhoneMode::init(AssetManager* assets, const std::string& language) {
    assets_ = assets;
    language_ = language.empty() ? "en" : language;
    load_all_tables();
    midnight_phase_ = false;
    pending_action_ = ExternalAction::None;
    app_ = App::Home;
    home_cursor_ = 0;
    return true;
}

void PhoneMode::set_language(const std::string& language) {
    const std::string next = language.empty() ? "en" : language;
    if (next == language_ && !news_.empty()) {
        return;
    }
    language_ = next;
    load_all_tables();
}

void PhoneMode::sync_with_game_state(const GameState& state, int active_day) {
    if (!state.language.empty() && state.language != language_) {
        set_language(state.language);
    }
    unlocked_objects_ = state.objects;
    object_variants_ = state.variants;
    current_day_ = (active_day > 0) ? active_day : std::max(1, state.chapter);
}

void PhoneMode::open(bool midnight_phase) {
    midnight_phase_ = midnight_phase;
    pending_action_ = ExternalAction::None;
    app_ = App::Home;
    home_cursor_ = 0;
    list_cursor_ = 0;
    viewing_detail_ = false;
    scroll_y_ = 0;
    rin_dir_ = 0;
    rin_dir_timer_ = 0.0f;
    if (assets_) {
        assets_->play_fx("call_vibe");
    }
}

void PhoneMode::load_all_tables() {
    news_.clear();
    mails_.clear();
    calls_.clear();
    objects_.clear();
    novels_.clear();

    {
        CsvTable tbl;
        const std::string path = table_path_with_fallback(language_, "news.csv");
        if (load_csv_table(path.c_str(), tbl, true)) {
            for (const auto& row : tbl.rows) {
                if (row.size() < 4) continue;
                NewsEntry e;
                e.id = row[0];
                e.day = std::max(1, std::atoi(row[1].c_str()));
                e.title = row[2];
                e.body = row[3];
                news_.push_back(std::move(e));
            }
        }
    }

    {
        CsvTable tbl;
        const std::string path = table_path_with_fallback(language_, "received_box.csv");
        if (load_csv_table(path.c_str(), tbl, true)) {
            for (const auto& row : tbl.rows) {
                if (row.size() < 6) continue;
                MailEntry e;
                e.id = row[0];
                e.day = std::max(1, std::atoi(row[1].c_str()));
                e.sent_at = row[2];
                e.address = row[3];
                e.subject = row[4];
                e.body = row[5];
                e.read = false;
                mails_.push_back(std::move(e));
            }
        }
    }

    {
        CsvTable tbl;
        const std::string path = table_path_with_fallback(language_, "incoming_calls.csv");
        if (load_csv_table(path.c_str(), tbl, true)) {
            for (const auto& row : tbl.rows) {
                if (row.size() < 5) continue;
                CallEntry e;
                e.day = std::max(1, std::atoi(row[0].c_str()));
                e.emoji = row[1];
                e.received_at = row[2];
                e.address = row[3];
                e.length = row[4];
                calls_.push_back(std::move(e));
            }
        }
    }

    {
        CsvTable tbl;
        const std::string path = table_path_with_fallback(language_, "objects.csv");
        if (load_csv_table(path.c_str(), tbl, true)) {
            for (const auto& row : tbl.rows) {
                if (row.size() < 7) continue;
                ObjectEntry e;
                e.id = row[0];
                e.variant = row[1];
                e.order = std::atoi(row[2].c_str());
                e.name = row[3];
                e.condition = row[4];
                e.description = row[5];
                e.quote = row[6];
                objects_.push_back(std::move(e));
            }
            std::sort(objects_.begin(), objects_.end(),
                      [](const ObjectEntry& a, const ObjectEntry& b) {
                          if (a.order != b.order) return a.order < b.order;
                          return a.id < b.id;
                      });
        }
    }

    {
        CsvTable tbl;
        const std::string path = table_path_with_fallback(language_, "novelpages.csv");
        if (load_csv_table(path.c_str(), tbl, true)) {
            for (const auto& row : tbl.rows) {
                if (row.size() < 3) continue;
                NovelEntry e;
                e.section = row[0];
                e.from_day = std::max(1, std::atoi(row[1].c_str()));
                e.body = row[2];
                novels_.push_back(std::move(e));
            }
        }
    }
}

std::vector<std::size_t> PhoneMode::visible_news() const {
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < news_.size(); ++i) {
        if (news_[i].day <= current_day_) {
            out.push_back(i);
        }
    }
    return out;
}

std::vector<std::size_t> PhoneMode::visible_mails() const {
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < mails_.size(); ++i) {
        if (mails_[i].day <= current_day_) {
            out.push_back(i);
        }
    }
    return out;
}

std::vector<std::size_t> PhoneMode::visible_calls() const {
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < calls_.size(); ++i) {
        if (calls_[i].day <= current_day_) {
            out.push_back(i);
        }
    }
    return out;
}

std::vector<std::size_t> PhoneMode::visible_novels() const {
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < novels_.size(); ++i) {
        if (novels_[i].from_day <= current_day_) {
            out.push_back(i);
        }
    }
    return out;
}

std::vector<std::size_t> PhoneMode::visible_objects() const {
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < objects_.size(); ++i) {
        const auto& obj = objects_[i];
        bool already = false;
        for (std::size_t prev : out) {
            if (objects_[prev].id == obj.id) {
                already = true;
                break;
            }
        }
        if (already) continue;

        auto it = object_variants_.find(obj.id);
        if (it != object_variants_.end() && !it->second.empty()) {
            bool found_exact = false;
            for (std::size_t j = i; j < objects_.size(); ++j) {
                if (objects_[j].id == obj.id && objects_[j].variant == it->second) {
                    out.push_back(j);
                    found_exact = true;
                    break;
                }
            }
            if (!found_exact) {
                out.push_back(i);
            }
        } else {
            out.push_back(i);
        }
    }
    return out;
}

bool PhoneMode::has_unread_mail() const {
    for (const auto& m : mails_) {
        if (m.day <= current_day_ && !m.read) {
            return true;
        }
    }
    return false;
}

void PhoneMode::draw_layer(SDL_Renderer* renderer, const std::string& rel_path) const {
    if (!assets_) return;
    int w = 0, h = 0;
    if (SDL_Texture* tex = assets_->load_texture(rel_path, &w, &h)) {
        SDL_Rect dst{0, 0, kCanvasW, kCanvasH};
        SDL_RenderCopy(renderer, tex, nullptr, &dst);
    }
}

bool PhoneMode::update(float dt, const InputManager& input) {
    anim_timer_ += dt;
    if (rin_dir_timer_ > 0.0f) {
        rin_dir_timer_ -= dt;
        if (rin_dir_timer_ <= 0.0f) {
            rin_dir_ = 0;
        }
    }

    // Atajos globales en la esquina superior derecha ([R1] Ajustes, [Options] Salir)
    if (input.just_pressed(InputAction::R1)) {
        if (assets_) assets_->play_fx("ui_submit");
        pending_action_ = ExternalAction::OpenSettings;
        return false;
    }
    if (input.just_pressed(InputAction::Start)) {
        if (assets_) assets_->play_fx("ui_cancel");
        pending_action_ = ExternalAction::ExitToTitle;
        return false;
    }

    if (app_ == App::Home) {
        if (!midnight_phase_ &&
            (input.just_pressed(InputAction::Cancel) ||
             input.just_pressed(InputAction::Menu))) {
            if (assets_) assets_->play_fx("call_end");
            return false;
        }

        // Navegacion en cuadricula 3x3 (0..8)
        int col = home_cursor_ % 3;
        int row = home_cursor_ / 3;
        bool moved = false;
        if (input.just_pressed(InputAction::Left)) {
            col = (col + 2) % 3;
            rin_dir_ = 3;
            moved = true;
        } else if (input.just_pressed(InputAction::Right)) {
            col = (col + 1) % 3;
            rin_dir_ = 4;
            moved = true;
        } else if (input.just_pressed(InputAction::Up)) {
            row = (row + 2) % 3;
            rin_dir_ = 1;
            moved = true;
        } else if (input.just_pressed(InputAction::Down)) {
            row = (row + 1) % 3;
            rin_dir_ = 2;
            moved = true;
        }
        if (moved) {
            home_cursor_ = row * 3 + col;
            rin_dir_timer_ = 0.22f;
            if (assets_) assets_->play_fx("ui_select");
            return true;
        }

        if (input.just_pressed(InputAction::Confirm)) {
            if (assets_) assets_->play_fx("ui_submit");
            list_cursor_ = 0;
            viewing_detail_ = false;
            scroll_y_ = 0;

            switch (home_cursor_) {
                case 0: app_ = App::Mail; break;
                case 1: app_ = App::JLand; break;
                case 2: app_ = App::Calls; break;
                case 3: app_ = App::News; break;
                case 4:  // Sukebo (Game)
                case 8:  // Next Day
                    if (midnight_phase_) {
                        pending_action_ = ExternalAction::StartSukebo;
                        return false;
                    } else if (home_cursor_ == 4) {
                        pending_action_ = ExternalAction::StartSukebo;
                        return false;
                    } else {
                        // En consulta libre, Next cierra el telefono para volver a la escena
                        return false;
                    }
                case 5: app_ = App::Objects; break;
                case 6:
                    pending_action_ = ExternalAction::OpenSave;
                    return false;
                case 7:
                    pending_action_ = ExternalAction::OpenLoad;
                    return false;
                default:
                    break;
            }
        }
        return true;
    }

    std::size_t count = 0;
    std::vector<std::size_t> vis_mail;
    if (app_ == App::News) {
        count = visible_news().size();
    } else if (app_ == App::Mail) {
        vis_mail = visible_mails();
        count = vis_mail.size();
    } else if (app_ == App::JLand) {
        count = visible_novels().size();
    } else if (app_ == App::Calls) {
        count = visible_calls().size();
    } else if (app_ == App::Objects) {
        count = visible_objects().size();
    }

    if (viewing_detail_) {
        if (input.just_pressed(InputAction::Cancel) ||
            input.just_pressed(InputAction::Confirm)) {
            if (assets_) assets_->play_fx("ui_cancel");
            viewing_detail_ = false;
            scroll_y_ = 0;
        } else if (input.just_pressed(InputAction::Down) ||
                   input.is_held(InputAction::Down)) {
            scroll_y_ += 4;
            rin_dir_ = 2;
            rin_dir_timer_ = 0.15f;
        } else if (input.just_pressed(InputAction::Up) ||
                   input.is_held(InputAction::Up)) {
            scroll_y_ = std::max(0, scroll_y_ - 4);
            rin_dir_ = 1;
            rin_dir_timer_ = 0.15f;
        }
        return true;
    }

    if (input.just_pressed(InputAction::Cancel)) {
        if (assets_) assets_->play_fx("ui_cancel");
        app_ = App::Home;
        return true;
    }
    if (!midnight_phase_ && input.just_pressed(InputAction::Menu)) {
        if (assets_) assets_->play_fx("call_end");
        return false;
    }

    if (count > 0) {
        if (input.just_pressed(InputAction::Up)) {
            list_cursor_ = (list_cursor_ == 0) ? (count - 1) : (list_cursor_ - 1);
            rin_dir_ = 1;
            rin_dir_timer_ = 0.2f;
            if (assets_) assets_->play_fx("ui_select");
        } else if (input.just_pressed(InputAction::Down)) {
            list_cursor_ = (list_cursor_ + 1) % count;
            rin_dir_ = 2;
            rin_dir_timer_ = 0.2f;
            if (assets_) assets_->play_fx("ui_select");
        } else if (input.just_pressed(InputAction::Confirm)) {
            if (app_ == App::News || app_ == App::Mail ||
                app_ == App::JLand || app_ == App::Objects) {
                if (assets_) assets_->play_fx("ui_submit");
                viewing_detail_ = true;
                scroll_y_ = 0;
                if (app_ == App::Mail && list_cursor_ < vis_mail.size()) {
                    mails_[vis_mail[list_cursor_]].read = true;
                    bool all_r = !mails_.empty();
                    for (const auto& m : mails_) {
                        if (!m.read) all_r = false;
                    }
                    if (all_r) TrophySystem::unlock("READ_ALL_MAILS");
                }
            }
        }
    }

    return true;
}

void PhoneMode::render(SDL_Renderer* renderer) const {
    if (!renderer) return;

    const int cal_day = std::max(1, std::min(7, current_day_));
    const int frame = (static_cast<int>(anim_timer_ * 4.0f)) % 3;

    // 1. Fondo del escritorio y calendario del dia (320x180 -> 1280x720)
    draw_layer(renderer, "images/midnight/bg/background.png");
    draw_layer(renderer, "images/midnight/calendar/calendar_" + std::to_string(cal_day) + ".png");

    // 2. Fondo de la pantalla LCD y barra de estado superior (640x360 -> 1280x720)
    if (app_ == App::JLand) {
        draw_layer(renderer, "images/midnight/display/jland_bg.png");
    } else {
        draw_layer(renderer, "images/midnight/display/bg.png");
    }
    render_status_bar(renderer, kLcdX, kLcdY);

    // 3. Contenido de la aplicacion activa dentro de la pantalla LCD
    if (app_ == App::Home) {
        render_home(renderer, kLcdX, kLcdY);
    } else if (app_ == App::Mail) {
        render_mail(renderer, kLcdX, kLcdY);
    } else if (app_ == App::JLand) {
        render_jland(renderer, kLcdX, kLcdY);
    } else if (app_ == App::Calls) {
        render_calls(renderer, kLcdX, kLcdY);
    } else if (app_ == App::News) {
        render_news(renderer, kLcdX, kLcdY);
    } else {
        render_objects(renderer, kLcdX, kLcdY);
    }

    // 4. Cristal/overlay de la pantalla, carcasa rosa del telefono y LED
    draw_layer(renderer, "images/midnight/display/overlay.png");
    draw_layer(renderer, "images/midnight/bg/phone.png");

    if (app_ == App::JLand) {
        draw_layer(renderer, "images/midnight/light/jland/pink_" + pad4(frame) + ".png");
    } else if (midnight_phase_) {
        draw_layer(renderer, "images/midnight/light/sukebo/white_" + pad4(frame) + ".png");
    } else {
        draw_layer(renderer, "images/midnight/light/default/blue_" + pad4(frame) + ".png");
    }

    // 5. Rin chibi sentado de espaldas sobre el teclado del telefono
    const char* rin_sprite = "images/midnight/rin/rin_idle.png";
    if (rin_dir_ == 1) rin_sprite = "images/midnight/rin/rin_up.png";
    else if (rin_dir_ == 2) rin_sprite = "images/midnight/rin/rin_down.png";
    else if (rin_dir_ == 3) rin_sprite = "images/midnight/rin/rin_left.png";
    else if (rin_dir_ == 4) rin_sprite = "images/midnight/rin/rin_right.png";
    draw_layer(renderer, rin_sprite);

    // 6. Accesos rapidos en la esquina superior derecha (como en el escritorio original)
    TextRenderer::draw_text_shadow(renderer, "[R1] CFG   [OP] EXIT", 1045, 16, 2,
                                   SDL_Color{225, 225, 235, 220});
}

void PhoneMode::render_status_bar(SDL_Renderer* renderer, int sx, int sy) const {
    draw_layer(renderer, "images/midnight/display/battery.png");
    draw_layer(renderer, "images/midnight/display/date.png");
    draw_layer(renderer, "images/midnight/display/clock.png");

    // Fecha: 10/01..10/07 y dia de la semana (Sunday..Saturday)
    const int day_num = std::max(1, std::min(7, current_day_));
    static const char* kWeekdays[7] = {
        "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"
    };
    char date_str[16];
    std::snprintf(date_str, sizeof(date_str), "10/%02d", day_num);
    TextRenderer::draw_text(renderer, date_str, sx + 148, sy + 16, 2,
                            SDL_Color{32, 36, 48, 255});
    TextRenderer::draw_text(renderer, kWeekdays[day_num - 1], sx + 220, sy + 18, 1,
                            SDL_Color{48, 54, 70, 255});

    // Hora: 22:09 en modo libre, 00:00 en fase de medianoche
    const char* clock_str = midnight_phase_ ? "00:00" : "22:09";
    TextRenderer::draw_text(renderer, clock_str, sx + 324, sy + 16, 2,
                            SDL_Color{32, 36, 48, 255});
}

void PhoneMode::render_home(SDL_Renderer* renderer, int sx, int sy) const {
    draw_layer(renderer, "images/midnight/display/menu.png");

    const int frame = (static_cast<int>(anim_timer_ * 4.0f)) % 3;
    const std::string suffix = "_" + pad4(frame) + ".png";

    // Orden exacto 3x3 de izquierda a derecha, arriba a abajo:
    // Fila 0: Mail, j-Land, Call
    // Fila 1: News, Sukebo (Game), Dictionary
    // Fila 2: Save, Load, Next
    static const char* kIconPrefixes[9] = {
        "images/midnight/root/icons/mail/icon_mail",
        "images/midnight/root/icons/jland/icon_j-land",
        "images/midnight/root/icons/call/icon_phone",
        "images/midnight/root/icons/news/icon_news",
        "images/midnight/root/icons/sukebo/icon_game",
        "images/midnight/root/icons/dictionary/icon_dictionary",
        "images/midnight/root/icons/save/icon_save",
        "images/midnight/root/icons/load/icon_load",
        "images/midnight/root/icons/next/icon_nextday"
    };
    static const char* kCursorPaths[9] = {
        "images/midnight/root/cursors/mail.png",
        "images/midnight/root/cursors/jland.png",
        "images/midnight/root/cursors/call.png",
        "images/midnight/root/cursors/news.png",
        "images/midnight/root/cursors/sukebo.png",
        "images/midnight/root/cursors/dictionary.png",
        "images/midnight/root/cursors/save.png",
        "images/midnight/root/cursors/load.png",
        "images/midnight/root/cursors/next.png"
    };
    static const char* kBadgePaths[9] = {
        "images/midnight/root/badges/mail.png",
        "images/midnight/root/badges/jland.png",
        "images/midnight/root/badges/call.png",
        "images/midnight/root/badges/news.png",
        "images/midnight/root/badges/sukebo.png",
        "images/midnight/root/badges/dictionary.png",
        "images/midnight/root/badges/save.png",
        "images/midnight/root/badges/load.png",
        "images/midnight/root/badges/next.png"
    };
    static const char* kUiKeys[9] = {
        "menu_mail", "menu_jland", "menu_call",
        "menu_news", "menu_sukebo", "menu_dictionary",
        "menu_save", "menu_load", "menu_next"
    };
    static const char* kFallbackLabels[9] = {
        "Email", "j-Land", "Phone",
        "News", "Game", "Dictionary",
        "Save", "Load", "Next"
    };

    const auto vis_news = visible_news();
    const auto vis_calls = visible_calls();
    const auto vis_novels = visible_novels();

    // Centros de etiquetas debajo de cada icono en la cuadricula 3x3 dentro de kLcd
    const int col_cx[3] = {sx + 84, sx + 208, sx + 332};
    const int row_ly[3] = {sy + 142, sy + 244, sy + 346};

    for (int i = 0; i < 9; ++i) {
        const bool sel = (i == home_cursor_);
        if (sel) {
            draw_layer(renderer, kCursorPaths[i]);
        }
        draw_layer(renderer, std::string(kIconPrefixes[i]) + suffix);

        const bool show_badge =
            (i == 0 && has_unread_mail()) ||
            (i == 1 && !vis_novels.empty()) ||
            (i == 2 && !vis_calls.empty()) ||
            (i == 3 && !vis_news.empty()) ||
            (i == 4 && midnight_phase_) ||
            (i == 5 && !unlocked_objects_.empty());

        if (show_badge) {
            draw_layer(renderer, kBadgePaths[i]);
        }

        const std::string lbl = assets_
            ? assets_->ui_text("cellphone", kUiKeys[i], kFallbackLabels[i])
            : kFallbackLabels[i];

        const int col = i % 3;
        const int row = i / 3;
        TextRenderer::draw_text(
            renderer, lbl, col_cx[col], row_ly[row], 1,
            sel ? SDL_Color{24, 48, 120, 255} : SDL_Color{45, 52, 68, 255},
            116, true);
    }
}

void PhoneMode::render_news(SDL_Renderer* renderer, int sx, int sy) const {
    draw_layer(renderer, "images/midnight/display/header.png");
    const std::string title = assets_ ? assets_->ui_text("cellphone", "menu_news", "News") : "News";
    TextRenderer::draw_text(renderer, title, sx + 20, sy + 50, 2,
                            SDL_Color{28, 34, 48, 255});

    const auto vis = visible_news();
    if (vis.empty()) {
        TextRenderer::draw_text(renderer, "No articles.", sx + 24, sy + 96, 2,
                                SDL_Color{70, 78, 95, 255});
        return;
    }

    SDL_Rect clip{sx + 12, sy + 82, kLcdW - 24, kLcdH - 94};
    SDL_RenderSetClipRect(renderer, &clip);

    if (viewing_detail_ && list_cursor_ < vis.size()) {
        const NewsEntry& n = news_[vis[list_cursor_]];
        const int y0 = sy + 90 - scroll_y_;
        char day_lbl[32];
        std::snprintf(day_lbl, sizeof(day_lbl), "10/%02d", std::max(1, std::min(7, n.day)));
        TextRenderer::draw_text(renderer, day_lbl, sx + 20, y0, 1,
                                SDL_Color{85, 95, 118, 255});
        TextRenderer::draw_text(renderer, n.title, sx + 20, y0 + 18, 2,
                                SDL_Color{22, 28, 42, 255}, kLcdW - 40, false);
        TextRenderer::draw_text(renderer, n.body, sx + 20, y0 + 74, 1,
                                SDL_Color{38, 44, 58, 255}, kLcdW - 40, false);
        SDL_RenderSetClipRect(renderer, nullptr);
        return;
    }

    const std::size_t visible = 4;
    const std::size_t start = (list_cursor_ >= visible) ? (list_cursor_ - visible + 1) : 0;
    for (std::size_t i = 0; i < visible && (start + i) < vis.size(); ++i) {
        const std::size_t idx = vis[start + i];
        const bool sel = ((start + i) == list_cursor_);
        const int y = sy + 88 + static_cast<int>(i) * 70;

        SDL_Rect row_r{sx + 16, y, kLcdW - 32, 62};
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, sel ? 255 : 232, sel ? 255 : 238, sel ? 255 : 246, 235);
        SDL_RenderFillRect(renderer, &row_r);
        SDL_SetRenderDrawColor(renderer, sel ? 42 : 130, sel ? 82 : 142, sel ? 175 : 165, 255);
        SDL_RenderDrawRect(renderer, &row_r);

        char day_lbl[32];
        std::snprintf(day_lbl, sizeof(day_lbl), "10/%02d", std::max(1, std::min(7, news_[idx].day)));
        TextRenderer::draw_text(renderer, day_lbl, sx + 24, y + 6, 1,
                                SDL_Color{85, 100, 130, 255});
        TextRenderer::draw_text(renderer, news_[idx].title, sx + 24, y + 22, 1,
                                SDL_Color{25, 30, 44, 255}, kLcdW - 48, false);
    }
    SDL_RenderSetClipRect(renderer, nullptr);
}

void PhoneMode::render_mail(SDL_Renderer* renderer, int sx, int sy) const {
    draw_layer(renderer, "images/midnight/display/header.png");
    const std::string title = assets_ ? assets_->ui_text("cellphone", "menu_mail", "Email") : "Email";
    TextRenderer::draw_text(renderer, title, sx + 20, sy + 50, 2,
                            SDL_Color{28, 34, 48, 255});

    const auto vis = visible_mails();
    if (vis.empty()) {
        TextRenderer::draw_text(renderer, "No messages yet.", sx + 24, sy + 96, 2,
                                SDL_Color{70, 78, 95, 255});
        return;
    }

    SDL_Rect clip{sx + 12, sy + 82, kLcdW - 24, kLcdH - 94};
    SDL_RenderSetClipRect(renderer, &clip);

    if (viewing_detail_ && list_cursor_ < vis.size()) {
        const MailEntry& m = mails_[vis[list_cursor_]];
        const int y0 = sy + 90 - scroll_y_;

        if (assets_) {
            int iw = 0, ih = 0;
            if (SDL_Texture* t = assets_->load_texture("images/midnight/inline/mail_from.png", &iw, &ih)) {
                SDL_Rect r{sx + 20, y0, iw * 2, ih * 2};
                SDL_RenderCopy(renderer, t, nullptr, &r);
            }
            if (SDL_Texture* t = assets_->load_texture("images/midnight/inline/mail_clock.png", &iw, &ih)) {
                SDL_Rect r{sx + 20, y0 + 22, iw * 2, ih * 2};
                SDL_RenderCopy(renderer, t, nullptr, &r);
            }
            if (SDL_Texture* t = assets_->load_texture("images/midnight/inline/mail_sub.png", &iw, &ih)) {
                SDL_Rect r{sx + 20, y0 + 44, iw * 2, ih * 2};
                SDL_RenderCopy(renderer, t, nullptr, &r);
            }
        }

        TextRenderer::draw_text(renderer, m.address, sx + 48, y0, 1,
                                SDL_Color{40, 62, 115, 255}, kLcdW - 68, false);
        TextRenderer::draw_text(renderer, m.sent_at, sx + 48, y0 + 22, 1,
                                SDL_Color{75, 85, 105, 255});
        TextRenderer::draw_text(renderer, m.subject, sx + 48, y0 + 44, 1,
                                SDL_Color{22, 26, 38, 255}, kLcdW - 68, false);
        TextRenderer::draw_text(renderer, m.body, sx + 20, y0 + 82, 1,
                                SDL_Color{34, 40, 54, 255}, kLcdW - 40, false);
        SDL_RenderSetClipRect(renderer, nullptr);
        return;
    }

    const std::size_t visible = 4;
    const std::size_t start = (list_cursor_ >= visible) ? (list_cursor_ - visible + 1) : 0;
    for (std::size_t i = 0; i < visible && (start + i) < vis.size(); ++i) {
        const std::size_t idx = vis[start + i];
        const bool sel = ((start + i) == list_cursor_);
        const int y = sy + 88 + static_cast<int>(i) * 70;

        SDL_Rect row_r{sx + 16, y, kLcdW - 32, 62};
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, sel ? 255 : 232, sel ? 255 : 238, sel ? 255 : 246, 235);
        SDL_RenderFillRect(renderer, &row_r);
        SDL_SetRenderDrawColor(renderer, sel ? 42 : 130, sel ? 82 : 142, sel ? 175 : 165, 255);
        SDL_RenderDrawRect(renderer, &row_r);

        if (assets_) {
            const char* icon_rel = mails_[idx].read
                ? "images/midnight/inline/mail_read.png"
                : "images/midnight/inline/mail_unread.png";
            int iw = 0, ih = 0;
            if (SDL_Texture* t = assets_->load_texture(icon_rel, &iw, &ih)) {
                SDL_Rect r{sx + 22, y + 8, iw * 2, ih * 2};
                SDL_RenderCopy(renderer, t, nullptr, &r);
            }
        }

        TextRenderer::draw_text(renderer, mails_[idx].address + "  " + mails_[idx].sent_at,
                                sx + 50, y + 8, 1, SDL_Color{55, 75, 118, 255},
                                kLcdW - 72, false);
        TextRenderer::draw_text(renderer, mails_[idx].subject, sx + 24, y + 30, 1,
                                SDL_Color{25, 30, 44, 255}, kLcdW - 48, false);
    }
    SDL_RenderSetClipRect(renderer, nullptr);
}

void PhoneMode::render_jland(SDL_Renderer* renderer, int sx, int sy) const {
    draw_layer(renderer, "images/midnight/display/jland_header.png");
    draw_layer(renderer, "images/midnight/display/jland_decoration.png");

    const std::string title = assets_ ? assets_->ui_text("cellphone", "menu_jland", "j-Land") : "j-Land";
    TextRenderer::draw_text(renderer, title, sx + 24, sy + 52, 2,
                            SDL_Color{150, 35, 95, 255});

    const auto vis = visible_novels();
    if (vis.empty()) {
        TextRenderer::draw_text(renderer, "No stories available.", sx + 24, sy + 96, 2,
                                SDL_Color{95, 55, 75, 255});
        return;
    }

    SDL_Rect clip{sx + 12, sy + 84, kLcdW - 24, kLcdH - 96};
    SDL_RenderSetClipRect(renderer, &clip);

    if (viewing_detail_ && list_cursor_ < vis.size()) {
        const NovelEntry& nv = novels_[vis[list_cursor_]];
        const int y0 = sy + 92 - scroll_y_;
        TextRenderer::draw_text(renderer, nv.section, sx + 20, y0, 1,
                                SDL_Color{155, 45, 100, 255});
        TextRenderer::draw_text(renderer, nv.body, sx + 20, y0 + 22, 1,
                                SDL_Color{45, 28, 38, 255}, kLcdW - 40, false);
        SDL_RenderSetClipRect(renderer, nullptr);
        return;
    }

    const std::size_t visible = 4;
    const std::size_t start = (list_cursor_ >= visible) ? (list_cursor_ - visible + 1) : 0;
    for (std::size_t i = 0; i < visible && (start + i) < vis.size(); ++i) {
        const std::size_t idx = vis[start + i];
        const bool sel = ((start + i) == list_cursor_);
        const int y = sy + 90 + static_cast<int>(i) * 68;

        SDL_Rect row_r{sx + 16, y, kLcdW - 32, 60};
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, sel ? 255 : 252, sel ? 245 : 232, sel ? 250 : 242, 235);
        SDL_RenderFillRect(renderer, &row_r);
        SDL_SetRenderDrawColor(renderer, sel ? 205 : 175, sel ? 55 : 115, sel ? 130 : 145, 255);
        SDL_RenderDrawRect(renderer, &row_r);

        TextRenderer::draw_text(renderer, novels_[idx].section, sx + 24, y + 8, 1,
                                SDL_Color{165, 45, 105, 255});
        TextRenderer::draw_text(renderer, novels_[idx].body, sx + 24, y + 26, 1,
                                SDL_Color{55, 32, 46, 255}, kLcdW - 48, false);
    }
    SDL_RenderSetClipRect(renderer, nullptr);
}

void PhoneMode::render_calls(SDL_Renderer* renderer, int sx, int sy) const {
    draw_layer(renderer, "images/midnight/display/header.png");
    const std::string title = assets_ ? assets_->ui_text("cellphone", "menu_call", "Phone") : "Phone";
    TextRenderer::draw_text(renderer, title, sx + 20, sy + 50, 2,
                            SDL_Color{28, 34, 48, 255});

    const auto vis = visible_calls();
    if (vis.empty()) {
        TextRenderer::draw_text(renderer, "No call records yet.", sx + 24, sy + 96, 2,
                                SDL_Color{70, 78, 95, 255});
        return;
    }

    const std::size_t visible = 4;
    const std::size_t start = (list_cursor_ >= visible) ? (list_cursor_ - visible + 1) : 0;
    for (std::size_t i = 0; i < visible && (start + i) < vis.size(); ++i) {
        const std::size_t idx = vis[start + i];
        const bool sel = ((start + i) == list_cursor_);
        const int y = sy + 88 + static_cast<int>(i) * 70;

        SDL_Rect row_r{sx + 16, y, kLcdW - 32, 62};
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, sel ? 255 : 232, sel ? 255 : 238, sel ? 255 : 246, 235);
        SDL_RenderFillRect(renderer, &row_r);
        SDL_SetRenderDrawColor(renderer, sel ? 42 : 130, sel ? 82 : 142, sel ? 175 : 165, 255);
        SDL_RenderDrawRect(renderer, &row_r);

        TextRenderer::draw_text(renderer, calls_[idx].address, sx + 24, y + 10, 2,
                                SDL_Color{25, 30, 44, 255}, kLcdW - 48, false);
        TextRenderer::draw_text(renderer, calls_[idx].received_at + "  (" + calls_[idx].length + ")",
                                sx + 24, y + 38, 1, SDL_Color{75, 88, 112, 255});
    }
}

void PhoneMode::render_objects(SDL_Renderer* renderer, int sx, int sy) const {
    draw_layer(renderer, "images/midnight/display/header.png");
    const std::string title = assets_
        ? assets_->ui_text("cellphone", "menu_dictionary", "Dictionary")
        : "Dictionary";
    TextRenderer::draw_text(renderer, title, sx + 20, sy + 50, 2,
                            SDL_Color{28, 34, 48, 255});

    const auto vis = visible_objects();
    if (vis.empty()) {
        TextRenderer::draw_text(renderer, "No objects.", sx + 24, sy + 96, 2,
                                SDL_Color{70, 78, 95, 255});
        return;
    }

    SDL_Rect clip{sx + 12, sy + 82, kLcdW - 24, kLcdH - 94};
    SDL_RenderSetClipRect(renderer, &clip);

    if (viewing_detail_ && list_cursor_ < vis.size()) {
        const ObjectEntry& obj = objects_[vis[list_cursor_]];
        const bool unlocked = (unlocked_objects_.find(obj.id) != unlocked_objects_.end());
        const int y0 = sy + 90 - scroll_y_;

        if (unlocked && assets_) {
            const std::string icon_rel = "images/midnight/inline/dictionary_" + obj.id + ".png";
            int iw = 0, ih = 0;
            if (SDL_Texture* t = assets_->load_texture(icon_rel, &iw, &ih)) {
                SDL_Rect r{sx + kLcdW - iw * 2 - 22, y0, iw * 2, ih * 2};
                SDL_RenderCopy(renderer, t, nullptr, &r);
            }
        }

        TextRenderer::draw_text(
            renderer, unlocked ? obj.name : "???", sx + 20, y0, 2,
            unlocked ? SDL_Color{22, 28, 42, 255} : SDL_Color{110, 115, 130, 255},
            kLcdW - 40, false);
        TextRenderer::draw_text(
            renderer, unlocked ? obj.description : obj.condition,
            sx + 20, y0 + 38, 1, SDL_Color{42, 48, 64, 255}, kLcdW - 40, false);
        if (unlocked && !obj.quote.empty()) {
            TextRenderer::draw_text(
                renderer, "\"" + obj.quote + "\"",
                sx + 20, y0 + 132, 1, SDL_Color{55, 78, 128, 255}, kLcdW - 40, false);
        }
        SDL_RenderSetClipRect(renderer, nullptr);
        return;
    }

    const std::size_t visible = 5;
    const std::size_t start = (list_cursor_ >= visible) ? (list_cursor_ - visible + 1) : 0;
    for (std::size_t i = 0; i < visible && (start + i) < vis.size(); ++i) {
        const std::size_t idx = vis[start + i];
        const bool sel = ((start + i) == list_cursor_);
        const bool unlocked = (unlocked_objects_.find(objects_[idx].id) != unlocked_objects_.end());
        const int y = sy + 88 + static_cast<int>(i) * 56;

        SDL_Rect row_r{sx + 16, y, kLcdW - 32, 48};
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, sel ? 255 : 232, sel ? 255 : 238, sel ? 255 : 246, 235);
        SDL_RenderFillRect(renderer, &row_r);
        SDL_SetRenderDrawColor(renderer, sel ? 42 : 130, sel ? 82 : 142, sel ? 175 : 165, 255);
        SDL_RenderDrawRect(renderer, &row_r);

        const std::string label = unlocked ? objects_[idx].name : "???";
        TextRenderer::draw_text(
            renderer, label, sx + 24, y + 14, 2,
            unlocked ? SDL_Color{25, 30, 44, 255} : SDL_Color{120, 125, 140, 255},
            kLcdW - 48, false);
    }
    SDL_RenderSetClipRect(renderer, nullptr);
}

}  // namespace saeko
