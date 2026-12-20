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
constexpr int kScreenW = 360;
constexpr int kScreenH = 480;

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
    sukebo_requested_ = false;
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
    sukebo_requested_ = false;
    app_ = App::Home;
    home_cursor_ = 0;
    list_cursor_ = 0;
    viewing_detail_ = false;
    scroll_y_ = 0;
    if (assets_) {
        assets_->play_fx("call_vibe");
    }
}

void PhoneMode::load_all_tables() {
    news_.clear();
    mails_.clear();
    calls_.clear();
    objects_.clear();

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

int PhoneMode::count_unlocked_objects(const std::vector<std::size_t>& vis_objs) const {
    int count = 0;
    for (std::size_t idx : vis_objs) {
        if (unlocked_objects_.find(objects_[idx].id) != unlocked_objects_.end()) {
            ++count;
        }
    }
    return count;
}

bool PhoneMode::update(float dt, const InputManager& input) {
    anim_timer_ += dt;

    if (app_ == App::Home) {
        if (!midnight_phase_ &&
            (input.just_pressed(InputAction::Cancel) ||
             input.just_pressed(InputAction::Menu))) {
            if (assets_) assets_->play_fx("call_end");
            return false;
        }

        const int item_count = midnight_phase_ ? 5 : 4;
        if (input.just_pressed(InputAction::Left)) {
            if (home_cursor_ < 4) {
                home_cursor_ = (home_cursor_ + 3) % 4;
            }
        } else if (input.just_pressed(InputAction::Right)) {
            if (home_cursor_ < 4) {
                home_cursor_ = (home_cursor_ + 1) % 4;
            }
        } else if (input.just_pressed(InputAction::Up)) {
            if (home_cursor_ == 4) {
                home_cursor_ = 2;
            } else if (home_cursor_ >= 2) {
                home_cursor_ -= 2;
            } else if (item_count == 5) {
                home_cursor_ = 4;
            } else {
                home_cursor_ += 2;
            }
        } else if (input.just_pressed(InputAction::Down)) {
            if (home_cursor_ < 2) {
                home_cursor_ += 2;
            } else if (home_cursor_ < 4) {
                home_cursor_ = (item_count == 5) ? 4 : (home_cursor_ - 2);
            } else {
                home_cursor_ = 0;
            }
        } else if (input.just_pressed(InputAction::Confirm)) {
            if (home_cursor_ == 4 && midnight_phase_) {
                sukebo_requested_ = true;
                return false;
            }
            list_cursor_ = 0;
            viewing_detail_ = false;
            scroll_y_ = 0;
            if (home_cursor_ == 0) app_ = App::News;
            else if (home_cursor_ == 1) app_ = App::Mail;
            else if (home_cursor_ == 2) app_ = App::Calls;
            else app_ = App::Objects;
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
    } else if (app_ == App::Calls) {
        count = visible_calls().size();
    } else if (app_ == App::Objects) {
        count = visible_objects().size();
    }

    if (viewing_detail_) {
        if (input.just_pressed(InputAction::Cancel) ||
            input.just_pressed(InputAction::Confirm)) {
            viewing_detail_ = false;
            scroll_y_ = 0;
        } else if (input.just_pressed(InputAction::Down) ||
                   input.is_held(InputAction::Down)) {
            scroll_y_ += 4;
        } else if (input.just_pressed(InputAction::Up) ||
                   input.is_held(InputAction::Up)) {
            scroll_y_ = std::max(0, scroll_y_ - 4);
        }
        return true;
    }

    if (input.just_pressed(InputAction::Cancel)) {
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
        } else if (input.just_pressed(InputAction::Down)) {
            list_cursor_ = (list_cursor_ + 1) % count;
        } else if (input.just_pressed(InputAction::Confirm)) {
            if (app_ == App::News || app_ == App::Mail || app_ == App::Objects) {
                viewing_detail_ = true;
                scroll_y_ = 0;
                if (app_ == App::Mail && list_cursor_ < vis_mail.size()) {
                    mails_[vis_mail[list_cursor_]].read = true; bool all_r = !mails_.empty(); for (const auto& m : mails_) if (!m.read) all_r = false; if (all_r) TrophySystem::unlock("READ_ALL_MAILS");
                }
            }
        }
    }

    return true;
}

void PhoneMode::render(SDL_Renderer* renderer) const {
    if (!renderer) return;

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, midnight_phase_ ? 235 : 175);
    SDL_Rect full{0, 0, kCanvasW, kCanvasH};
    SDL_RenderFillRect(renderer, &full);

    const int sx = (kCanvasW - kScreenW) / 2;
    const int sy = (kCanvasH - kScreenH) / 2;

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer, 18, 20, 28, 255);
    SDL_Rect screen_rect{sx, sy, kScreenW, kScreenH};
    SDL_RenderFillRect(renderer, &screen_rect);

    SDL_RenderSetClipRect(renderer, &screen_rect);

    // Barra superior del movil
    SDL_SetRenderDrawColor(renderer, 10, 12, 18, 255);
    SDL_Rect top_bar{sx, sy, kScreenW, 28};
    SDL_RenderFillRect(renderer, &top_bar);

    char day_buf[48];
    if (midnight_phase_) {
        std::snprintf(day_buf, sizeof(day_buf), "DAY %d  00:00", current_day_);
    } else {
        std::snprintf(day_buf, sizeof(day_buf), "DAY %d", current_day_);
    }
    TextRenderer::draw_text(renderer, day_buf, sx + 12, sy + 7, 2,
                            SDL_Color{210, 215, 230, 255});
    TextRenderer::draw_text(renderer, "SAEKO-OS", sx + kScreenW - 108, sy + 7, 2,
                            SDL_Color{130, 185, 255, 255});

    if (app_ == App::Home) {
        render_home(renderer, sx, sy);
    } else if (app_ == App::News) {
        render_news(renderer, sx, sy);
    } else if (app_ == App::Mail) {
        render_mail(renderer, sx, sy);
    } else if (app_ == App::Calls) {
        render_calls(renderer, sx, sy);
    } else {
        render_objects(renderer, sx, sy);
    }

    // Barra inferior
    SDL_SetRenderDrawColor(renderer, 10, 12, 18, 255);
    SDL_Rect bot_bar{sx, sy + kScreenH - 26, kScreenW, 26};
    SDL_RenderFillRect(renderer, &bot_bar);
    const char* footer = nullptr;
    if (app_ == App::Home) {
        footer = midnight_phase_
            ? "D-Pad: Select   Confirm: Open"
            : "Confirm: Open   Cancel/Tri: Close";
    } else {
        footer = viewing_detail_
            ? "Up/Down: Scroll   Cancel: Back"
            : "Confirm: View   Cancel: Home";
    }
    TextRenderer::draw_text(renderer, footer, sx + kScreenW / 2, sy + kScreenH - 19, 1,
                            SDL_Color{170, 175, 190, 255}, 0, true);

    SDL_RenderSetClipRect(renderer, nullptr);

    if (assets_) {
        int fw = 0;
        int fh = 0;
        if (SDL_Texture* frame_tex = assets_->load_texture("images/midnight/bg/phone.png", &fw, &fh)) {
            SDL_Rect dst{(kCanvasW - fw) / 2, (kCanvasH - fh) / 2, fw, fh};
            SDL_RenderCopy(renderer, frame_tex, nullptr, &dst);
        } else {
            SDL_SetRenderDrawColor(renderer, 140, 145, 165, 255);
            SDL_RenderDrawRect(renderer, &screen_rect);
        }
    }
}

void PhoneMode::render_home(SDL_Renderer* renderer, int sx, int sy) const {
    const int frame = (static_cast<int>(anim_timer_ * 4.0f)) % 3;
    const std::string suffix = "_" + pad4(frame) + ".png";

    const char* icon_paths[3] = {
        "images/midnight/root/icons/news/icon_news",
        "images/midnight/root/icons/mail/icon_mail",
        "images/midnight/root/icons/call/icon_phone"
    };
    const char* cursor_paths[3] = {
        "images/midnight/root/cursors/news.png",
        "images/midnight/root/cursors/mail.png",
        "images/midnight/root/cursors/call.png"
    };
    const char* badge_paths[3] = {
        "images/midnight/root/badges/news.png",
        "images/midnight/root/badges/mail.png",
        "images/midnight/root/badges/call.png"
    };

    const std::string labels[4] = {
        assets_ ? assets_->ui_text("cellphone", "news", "News") : "News",
        assets_ ? assets_->ui_text("cellphone", "mail", "Mail") : "Mail",
        assets_ ? assets_->ui_text("cellphone", "call", "Calls") : "Calls",
        assets_ ? assets_->ui_text("dictionary", "title", "Objects") : "Objects"
    };

    const auto vis_news = visible_news();
    const auto vis_calls = visible_calls();
    const auto vis_objs = visible_objects();

    const int cell_cx[2] = {sx + 102, sx + 258};
    const int cell_cy[2] = {
        midnight_phase_ ? (sy + 124) : (sy + 145),
        midnight_phase_ ? (sy + 266) : (sy + 305)
    };
    const int card_h = midnight_phase_ ? 104 : 116;

    for (int i = 0; i < 4; ++i) {
        const int col = i % 2;
        const int row = i / 2;
        const int cx = cell_cx[col];
        const int cy = cell_cy[row];
        const bool sel = (i == home_cursor_);

        SDL_Rect card{cx - 64, cy - card_h / 2, 128, card_h};
        SDL_SetRenderDrawColor(renderer, sel ? 42 : 26, sel ? 50 : 30, sel ? 74 : 42, 255);
        SDL_RenderFillRect(renderer, &card);
        SDL_SetRenderDrawColor(renderer, sel ? 225 : 70, sel ? 235 : 78, sel ? 255 : 98, 255);
        SDL_RenderDrawRect(renderer, &card);

        if (i < 3 && assets_) {
            int iw = 0, ih = 0;
            if (SDL_Texture* itex = assets_->load_texture(std::string(icon_paths[i]) + suffix, &iw, &ih)) {
                SDL_Rect idst{cx - iw, cy - ih - 8, iw * 2, ih * 2};
                SDL_RenderCopy(renderer, itex, nullptr, &idst);
            }
            if (sel) {
                int cw = 0, ch = 0;
                if (SDL_Texture* ctex = assets_->load_texture(cursor_paths[i], &cw, &ch)) {
                    SDL_Rect cdst{cx - cw, cy - ch - 8, cw * 2, ch * 2};
                    SDL_RenderCopy(renderer, ctex, nullptr, &cdst);
                }
            }
            const bool show_badge = (i == 0 && !vis_news.empty()) ||
                                    (i == 1 && has_unread_mail()) ||
                                    (i == 2 && !vis_calls.empty());
            if (show_badge) {
                int bw = 0, bh = 0;
                if (SDL_Texture* btex = assets_->load_texture(badge_paths[i], &bw, &bh)) {
                    SDL_Rect bdst{cx + 22, cy - card_h / 2 + 6, bw * 2, bh * 2};
                    SDL_RenderCopy(renderer, btex, nullptr, &bdst);
                }
            }
        } else {
            char count_buf[32];
            std::snprintf(count_buf, sizeof(count_buf), "%d/%d",
                          count_unlocked_objects(vis_objs),
                          static_cast<int>(vis_objs.size()));
            TextRenderer::draw_text_shadow(
                renderer, count_buf, cx, cy - 22, 2,
                sel ? SDL_Color{255, 225, 130, 255} : SDL_Color{180, 165, 110, 255},
                0, true);
        }

        TextRenderer::draw_text_shadow(
            renderer, labels[i], cx, cy + (card_h / 2 - 24), 2,
            sel ? SDL_Color{255, 255, 255, 255} : SDL_Color{175, 180, 195, 255},
            120, true);
    }

    // 5a opcion en modo medianoche: iniciar minijuego Sukebo / pasar al dia siguiente
    if (midnight_phase_) {
        const bool sel = (home_cursor_ == 4);
        SDL_Rect btn{sx + 38, sy + 354, kScreenW - 76, 56};
        SDL_SetRenderDrawColor(renderer, sel ? 78 : 38, sel ? 42 : 28, sel ? 96 : 52, 255);
        SDL_RenderFillRect(renderer, &btn);
        SDL_SetRenderDrawColor(renderer, sel ? 255 : 130, sel ? 215 : 110, sel ? 255 : 165, 255);
        SDL_RenderDrawRect(renderer, &btn);

        const std::string sukebo_lbl =
            assets_ ? assets_->ui_text("sukebo", "title", "SUKEBO (Next Day)") : "SUKEBO (Next Day)";
        TextRenderer::draw_text_shadow(
            renderer, sukebo_lbl, sx + kScreenW / 2, sy + 374, 2,
            sel ? SDL_Color{255, 245, 255, 255} : SDL_Color{200, 185, 220, 255},
            kScreenW - 92, true);
    }
}

void PhoneMode::render_news(SDL_Renderer* renderer, int sx, int sy) const {
    const std::string title = assets_ ? assets_->ui_text("cellphone", "news", "NEWS") : "NEWS";
    TextRenderer::draw_text_shadow(renderer, title, sx + 14, sy + 36, 2,
                                   SDL_Color{135, 205, 255, 255});

    const auto vis = visible_news();
    if (vis.empty()) {
        TextRenderer::draw_text(renderer, "No articles.", sx + 14, sy + 72, 2,
                                SDL_Color{160, 160, 175, 255});
        return;
    }

    if (viewing_detail_ && list_cursor_ < vis.size()) {
        const NewsEntry& n = news_[vis[list_cursor_]];
        const int y0 = sy + 64 - scroll_y_;
        char day_lbl[32];
        std::snprintf(day_lbl, sizeof(day_lbl), "Day %d", n.day);
        TextRenderer::draw_text(renderer, day_lbl, sx + 14, y0, 1,
                                SDL_Color{150, 160, 180, 255});
        TextRenderer::draw_text_shadow(renderer, n.title, sx + 14, y0 + 16, 2,
                                       SDL_Color{255, 255, 255, 255}, kScreenW - 28, false);
        TextRenderer::draw_text(renderer, n.body, sx + 14, y0 + 76, 1,
                                SDL_Color{220, 225, 235, 255}, kScreenW - 28, false);
        return;
    }

    const std::size_t visible = 5;
    const std::size_t start = (list_cursor_ >= visible) ? (list_cursor_ - visible + 1) : 0;
    for (std::size_t i = 0; i < visible && (start + i) < vis.size(); ++i) {
        const std::size_t idx = vis[start + i];
        const bool sel = ((start + i) == list_cursor_);
        const int y = sy + 66 + static_cast<int>(i) * 74;

        SDL_Rect row_r{sx + 10, y, kScreenW - 20, 66};
        SDL_SetRenderDrawColor(renderer, sel ? 44 : 26, sel ? 54 : 30, sel ? 78 : 42, 255);
        SDL_RenderFillRect(renderer, &row_r);
        if (sel) {
            SDL_SetRenderDrawColor(renderer, 210, 225, 255, 255);
            SDL_RenderDrawRect(renderer, &row_r);
        }

        char day_lbl[32];
        std::snprintf(day_lbl, sizeof(day_lbl), "DAY %d", news_[idx].day);
        TextRenderer::draw_text(renderer, day_lbl, sx + 18, y + 6, 1,
                                SDL_Color{145, 165, 195, 255});
        TextRenderer::draw_text(renderer, news_[idx].title, sx + 18, y + 22, 1,
                                sel ? SDL_Color{255, 255, 255, 255}
                                    : SDL_Color{200, 205, 215, 255},
                                kScreenW - 36, false);
    }
}

void PhoneMode::render_mail(SDL_Renderer* renderer, int sx, int sy) const {
    const std::string title = assets_ ? assets_->ui_text("cellphone", "mail", "MAILBOX") : "MAILBOX";
    TextRenderer::draw_text_shadow(renderer, title, sx + 14, sy + 36, 2,
                                   SDL_Color{255, 210, 135, 255});

    const auto vis = visible_mails();
    if (vis.empty()) {
        TextRenderer::draw_text(renderer, "No messages yet.", sx + 14, sy + 72, 2,
                                SDL_Color{160, 160, 175, 255});
        return;
    }

    if (viewing_detail_ && list_cursor_ < vis.size()) {
        const MailEntry& m = mails_[vis[list_cursor_]];
        const int y0 = sy + 64 - scroll_y_;

        if (assets_) {
            int iw = 0, ih = 0;
            if (SDL_Texture* t = assets_->load_texture("images/midnight/inline/mail_from.png", &iw, &ih)) {
                SDL_Rect r{sx + 14, y0, iw, ih};
                SDL_RenderCopy(renderer, t, nullptr, &r);
            }
            if (SDL_Texture* t = assets_->load_texture("images/midnight/inline/mail_clock.png", &iw, &ih)) {
                SDL_Rect r{sx + 14, y0 + 20, iw, ih};
                SDL_RenderCopy(renderer, t, nullptr, &r);
            }
            if (SDL_Texture* t = assets_->load_texture("images/midnight/inline/mail_sub.png", &iw, &ih)) {
                SDL_Rect r{sx + 14, y0 + 40, iw, ih};
                SDL_RenderCopy(renderer, t, nullptr, &r);
            }
        }

        TextRenderer::draw_text(renderer, m.address, sx + 34, y0, 1,
                                SDL_Color{200, 220, 255, 255}, kScreenW - 48, false);
        TextRenderer::draw_text(renderer, m.sent_at, sx + 34, y0 + 20, 1,
                                SDL_Color{155, 165, 185, 255});
        TextRenderer::draw_text_shadow(renderer, m.subject, sx + 34, y0 + 40, 1,
                                       SDL_Color{255, 255, 255, 255}, kScreenW - 48, false);
        TextRenderer::draw_text(renderer, m.body, sx + 14, y0 + 78, 1,
                                SDL_Color{225, 230, 240, 255}, kScreenW - 28, false);
        return;
    }

    const std::size_t visible = 5;
    const std::size_t start = (list_cursor_ >= visible) ? (list_cursor_ - visible + 1) : 0;
    for (std::size_t i = 0; i < visible && (start + i) < vis.size(); ++i) {
        const std::size_t idx = vis[start + i];
        const bool sel = ((start + i) == list_cursor_);
        const int y = sy + 66 + static_cast<int>(i) * 74;

        SDL_Rect row_r{sx + 10, y, kScreenW - 20, 66};
        SDL_SetRenderDrawColor(renderer, sel ? 44 : 26, sel ? 54 : 30, sel ? 78 : 42, 255);
        SDL_RenderFillRect(renderer, &row_r);
        if (sel) {
            SDL_SetRenderDrawColor(renderer, 210, 225, 255, 255);
            SDL_RenderDrawRect(renderer, &row_r);
        }

        if (assets_) {
            const char* icon_rel = mails_[idx].read
                ? "images/midnight/inline/mail_read.png"
                : "images/midnight/inline/mail_unread.png";
            int iw = 0, ih = 0;
            if (SDL_Texture* t = assets_->load_texture(icon_rel, &iw, &ih)) {
                SDL_Rect r{sx + 16, y + 8, iw, ih};
                SDL_RenderCopy(renderer, t, nullptr, &r);
            }
        }

        TextRenderer::draw_text(renderer, mails_[idx].address + "  " + mails_[idx].sent_at,
                                sx + 36, y + 8, 1, SDL_Color{165, 185, 215, 255},
                                kScreenW - 50, false);
        TextRenderer::draw_text(renderer, mails_[idx].subject, sx + 18, y + 28, 1,
                                sel ? SDL_Color{255, 255, 255, 255}
                                    : SDL_Color{210, 215, 225, 255},
                                kScreenW - 36, false);
    }
}

void PhoneMode::render_calls(SDL_Renderer* renderer, int sx, int sy) const {
    const std::string title = assets_ ? assets_->ui_text("cellphone", "call", "CALL HISTORY") : "CALL HISTORY";
    TextRenderer::draw_text_shadow(renderer, title, sx + 14, sy + 36, 2,
                                   SDL_Color{145, 240, 175, 255});

    const auto vis = visible_calls();
    if (vis.empty()) {
        TextRenderer::draw_text(renderer, "No call records yet.", sx + 14, sy + 72, 2,
                                SDL_Color{160, 160, 175, 255});
        return;
    }

    const std::size_t visible = 5;
    const std::size_t start = (list_cursor_ >= visible) ? (list_cursor_ - visible + 1) : 0;
    for (std::size_t i = 0; i < visible && (start + i) < vis.size(); ++i) {
        const std::size_t idx = vis[start + i];
        const bool sel = ((start + i) == list_cursor_);
        const int y = sy + 66 + static_cast<int>(i) * 74;

        SDL_Rect row_r{sx + 10, y, kScreenW - 20, 66};
        SDL_SetRenderDrawColor(renderer, sel ? 44 : 26, sel ? 54 : 30, sel ? 78 : 42, 255);
        SDL_RenderFillRect(renderer, &row_r);
        if (sel) {
            SDL_SetRenderDrawColor(renderer, 210, 225, 255, 255);
            SDL_RenderDrawRect(renderer, &row_r);
        }

        TextRenderer::draw_text_shadow(renderer, calls_[idx].address, sx + 18, y + 10, 2,
                                       sel ? SDL_Color{255, 255, 255, 255}
                                           : SDL_Color{205, 225, 210, 255},
                                       kScreenW - 36, false);
        TextRenderer::draw_text(renderer, calls_[idx].received_at + "  (" + calls_[idx].length + ")",
                                sx + 18, y + 38, 1, SDL_Color{155, 175, 165, 255});
    }
}

void PhoneMode::render_objects(SDL_Renderer* renderer, int sx, int sy) const {
    const std::string title = assets_ ? assets_->ui_text("dictionary", "title", "COLLECTION") : "COLLECTION";
    TextRenderer::draw_text_shadow(renderer, title, sx + 14, sy + 36, 2,
                                   SDL_Color{255, 225, 130, 255});

    const auto vis = visible_objects();
    if (vis.empty()) {
        TextRenderer::draw_text(renderer, "No objects.", sx + 14, sy + 72, 2,
                                SDL_Color{160, 160, 175, 255});
        return;
    }

    if (viewing_detail_ && list_cursor_ < vis.size()) {
        const ObjectEntry& obj = objects_[vis[list_cursor_]];
        const bool unlocked = (unlocked_objects_.find(obj.id) != unlocked_objects_.end());
        const int y0 = sy + 68 - scroll_y_;

        TextRenderer::draw_text_shadow(
            renderer, unlocked ? obj.name : "???", sx + 14, y0, 2,
            unlocked ? SDL_Color{255, 235, 150, 255} : SDL_Color{130, 130, 140, 255},
            kScreenW - 28, false);
        TextRenderer::draw_text(
            renderer, unlocked ? obj.description : obj.condition,
            sx + 14, y0 + 36, 1, SDL_Color{220, 225, 235, 255}, kScreenW - 28, false);
        if (unlocked && !obj.quote.empty()) {
            TextRenderer::draw_text(
                renderer, "\"" + obj.quote + "\"",
                sx + 14, y0 + 130, 1, SDL_Color{180, 200, 235, 255}, kScreenW - 28, false);
        }
        return;
    }

    const std::size_t visible = 6;
    const std::size_t start = (list_cursor_ >= visible) ? (list_cursor_ - visible + 1) : 0;
    for (std::size_t i = 0; i < visible && (start + i) < vis.size(); ++i) {
        const std::size_t idx = vis[start + i];
        const bool sel = ((start + i) == list_cursor_);
        const bool unlocked = (unlocked_objects_.find(objects_[idx].id) != unlocked_objects_.end());
        const int y = sy + 66 + static_cast<int>(i) * 60;

        SDL_Rect row_r{sx + 10, y, kScreenW - 20, 52};
        SDL_SetRenderDrawColor(renderer, sel ? 44 : 26, sel ? 54 : 30, sel ? 78 : 42, 255);
        SDL_RenderFillRect(renderer, &row_r);
        if (sel) {
            SDL_SetRenderDrawColor(renderer, 210, 225, 255, 255);
            SDL_RenderDrawRect(renderer, &row_r);
        }

        const std::string label = unlocked ? objects_[idx].name : "??? (Locked)";
        TextRenderer::draw_text(
            renderer, label, sx + 18, y + 18, 2,
            unlocked ? (sel ? SDL_Color{255, 245, 190, 255} : SDL_Color{220, 210, 165, 255})
                     : SDL_Color{110, 115, 125, 255},
            kScreenW - 36, false);
    }
}

}  // namespace saeko