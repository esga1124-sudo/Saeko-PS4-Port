// main.cpp - Punto de entrada del port de SAEKO para PS4 (OpenOrbis + SDL2).

#include <SDL2/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "assets.hpp"
#include "csv_parser.hpp"
#include "day_mode.hpp"
#include "input.hpp"
#include "midnight_mode.hpp"
#include "night_mode.hpp"
#include "phone_mode.hpp"
#include "save_system.hpp"
#include "text_renderer.hpp"
#include "trophy_system.hpp"

namespace {

constexpr int ANCHO_NATIVO = 1280;
constexpr int ALTO_NATIVO = 720;
constexpr Uint32 MS_POR_FRAME = 16;

struct LanguageOption {
    const char* code;
    const char* label;
};

constexpr LanguageOption kLanguages[5] = {
    {"ja",    "Japanese (Nihongo)"},
    {"en",    "English"},
    {"ko",    "Korean (Hangugeo)"},
    {"zh-cn", "Simplified Chinese"},
    {"zh-tw", "Traditional Chinese"}
};
constexpr int kLanguageCount = 5;

enum class AppState {
    Launch = 0,
    Preface,
    Intro,
    Novel,
    Title,
    Settings,
    SaveSlots,
    Playing,
    Endroll
};

struct IntroSlideDef {
    const char* folder;
    const char* prefix;
    int frame_count;
    float duration;
    int text_index;
};

constexpr IntroSlideDef kIntroSlides[8] = {
    {"1",   "1_",   3, 4.0f,  0},
    {"2",   "2_",   3, 4.0f,  1},
    {"3-1", "3-1_", 3, 3.2f, -1},
    {"3-2", "3-2_", 3, 3.2f, -1},
    {"4",   "4-1_", 3, 3.4f, -1},
    {"5",   "4-2_", 3, 3.4f, -1},
    {"6",   "4-3_", 3, 3.4f, -1},
    {"7",   "4-4_", 3, 4.0f, -1}
};
constexpr int kIntroSlideCount = 8;

std::string pad4(int n) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%04d", n);
    return std::string(buf);
}

void abortar(const char* mensaje) {
    std::printf("[SAEKO] ERROR: %s\n", mensaje);
    std::printf("[SAEKO] SDL_GetError(): %s\n", SDL_GetError());
    SDL_Quit();
    std::exit(EXIT_FAILURE);
}

int clamp_vol_10(int v) {
    if (v < 0) return 0;
    if (v > 10) return 10;
    return v;
}

void apply_audio_settings(saeko::AssetManager& assets, const saeko::GameSettings& cfg) {
    assets.set_music_volume(static_cast<float>(clamp_vol_10(cfg.music_volume)) / 10.0f);
    assets.set_fx_volume(static_cast<float>(clamp_vol_10(cfg.fx_volume)) / 10.0f);
}

void load_intro_texts(const saeko::AssetManager& assets, std::string out_texts[2]) {
    out_texts[0] = assets.ui_text(
        "intro", "frame0",
        "The rain was cold that night.\nI didn't see anyone on the street.");
    out_texts[1] = assets.ui_text(
        "intro", "frame1",
        "The moon was bright that night.\nThe streetlamps' shadows flickered in the puddles...");
}

struct NovelPageEntry {
    std::string section;
    std::string from;
    std::string body;
};

struct StaffEntry {
    std::string role;
    std::string name;
};

std::vector<NovelPageEntry> load_novel_pages(const std::string& lang) {
    std::vector<NovelPageEntry> out;
    saeko::CsvTable tbl;
    std::string path = saeko::AssetManager::full_path("scripts/prod/" + lang + "/novelpages.csv");
    if (!saeko::load_csv_table(path.c_str(), tbl, true)) {
        path = saeko::AssetManager::full_path("scripts/prod/en/novelpages.csv");
        saeko::load_csv_table(path.c_str(), tbl, true);
    }
    for (const auto& row : tbl.rows) {
        if (row.size() < 3) continue;
        out.push_back(NovelPageEntry{row[0], row[1], row[2]});
    }
    return out;
}

std::vector<StaffEntry> load_staff_credits(const std::string& lang) {
    std::vector<StaffEntry> out;
    saeko::CsvTable tbl;
    std::string path = saeko::AssetManager::full_path("scripts/prod/" + lang + "/staffs.csv");
    if (!saeko::load_csv_table(path.c_str(), tbl, true)) {
        path = saeko::AssetManager::full_path("scripts/prod/en/staffs.csv");
        saeko::load_csv_table(path.c_str(), tbl, true);
    }
    for (const auto& row : tbl.rows) {
        if (row.empty()) continue;
        out.push_back(StaffEntry{row[0], (row.size() >= 2) ? row[1] : ""});
    }
    return out;
}

void render_novel_screen(SDL_Renderer* renderer, const std::vector<NovelPageEntry>& pages,
                         std::size_t idx, int scroll_y) {
    SDL_SetRenderDrawColor(renderer, 6, 6, 10, 255);
    SDL_RenderClear(renderer);
    if (idx >= pages.size()) return;
    const NovelPageEntry& p = pages[idx];
    SDL_SetRenderDrawColor(renderer, 55, 58, 72, 255);
    SDL_Rect frame{140, 64, ANCHO_NATIVO - 280, ALTO_NATIVO - 128};
    SDL_RenderDrawRect(renderer, &frame);
    if (!p.from.empty()) {
        saeko::TextRenderer::draw_text_shadow(renderer, p.from, frame.x + 36, frame.y + 24, 2,
                                              SDL_Color{255, 225, 140, 255}, frame.w - 72, false);
    }
    SDL_Rect body_clip{frame.x + 28, frame.y + 68, frame.w - 56, frame.h - 116};
    SDL_RenderSetClipRect(renderer, &body_clip);
    saeko::TextRenderer::draw_text_shadow(renderer, p.body, frame.x + 36, frame.y + 72 - scroll_y, 2,
                                          SDL_Color{235, 238, 245, 255}, frame.w - 72, false);
    SDL_RenderSetClipRect(renderer, nullptr);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%zu / %zu", idx + 1, pages.size());
    saeko::TextRenderer::draw_text(renderer, buf, ANCHO_NATIVO / 2, frame.y + frame.h - 34, 2,
                                   SDL_Color{150, 155, 175, 255}, 0, true);
}

void render_endroll_screen(SDL_Renderer* renderer, const std::vector<StaffEntry>& staff, float scroll_y) {
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    const int base_y = ALTO_NATIVO - static_cast<int>(scroll_y);
    for (std::size_t i = 0; i < staff.size(); ++i) {
        const int y = base_y + static_cast<int>(i) * 68;
        if (y < -80 || y > ALTO_NATIVO + 40) continue;
        if (!staff[i].role.empty()) {
            saeko::TextRenderer::draw_text(renderer, staff[i].role, ANCHO_NATIVO / 2, y, 1, SDL_Color{165, 175, 200, 255}, 0, true);
        }
        if (!staff[i].name.empty()) {
            saeko::TextRenderer::draw_text_shadow(renderer, staff[i].name, ANCHO_NATIVO / 2, y + 18, 2, SDL_Color{245, 245, 250, 255}, 0, true);
        }
    }
}

void draw_centered_scaled_texture(SDL_Renderer* renderer,
                                  SDL_Texture* tex,
                                  int w,
                                  int h,
                                  int max_scale = 4,
                                  int offset_y = 0) {
    if (!renderer || !tex || w <= 0 || h <= 0) {
        return;
    }
    int scale = max_scale;
    while (scale > 1 && (w * scale > ANCHO_NATIVO || h * scale > ALTO_NATIVO)) {
        --scale;
    }
    const int draw_w = w * scale;
    const int draw_h = h * scale;
    SDL_Rect dst{
        (ANCHO_NATIVO - draw_w) / 2,
        (ALTO_NATIVO - draw_h) / 2 + offset_y,
        draw_w,
        draw_h
    };
    SDL_RenderCopy(renderer, tex, nullptr, &dst);
}

void render_launch_screen(SDL_Renderer* renderer, int cursor, bool confirm_circle) {
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);

    saeko::TextRenderer::draw_text_shadow(
        renderer, "SELECT LANGUAGE", ANCHO_NATIVO / 2, 85, 3,
        SDL_Color{245, 245, 250, 255}, 0, true);

    const int start_y = 215;
    const int step_y = 74;
    const int box_w = 420;
    const int box_h = 50;

    for (int i = 0; i < kLanguageCount; ++i) {
        const int y = start_y + i * step_y;
        const bool selected = (i == cursor);

        SDL_Rect box{(ANCHO_NATIVO - box_w) / 2, y, box_w, box_h};
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        if (selected) {
            SDL_SetRenderDrawColor(renderer, 45, 50, 75, 220);
            SDL_RenderFillRect(renderer, &box);
            SDL_SetRenderDrawColor(renderer, 220, 230, 255, 255);
            SDL_RenderDrawRect(renderer, &box);
        } else {
            SDL_SetRenderDrawColor(renderer, 20, 20, 28, 180);
            SDL_RenderFillRect(renderer, &box);
            SDL_SetRenderDrawColor(renderer, 90, 95, 115, 180);
            SDL_RenderDrawRect(renderer, &box);
        }

        const SDL_Color col = selected ? SDL_Color{255, 255, 255, 255}
                                       : SDL_Color{165, 170, 185, 255};
        saeko::TextRenderer::draw_text_shadow(
            renderer, kLanguages[i].label, ANCHO_NATIVO / 2, y + 17, 2, col, 0, true);
    }

    const char* hint = confirm_circle
        ? "Arriba/Abajo: Elegir   |   Circulo (O): Confirmar"
        : "Arriba/Abajo: Elegir   |   Cruz (X): Confirmar";
    saeko::TextRenderer::draw_text_shadow(
        renderer, hint, ANCHO_NATIVO / 2, ALTO_NATIVO - 64, 2,
        SDL_Color{150, 155, 170, 255}, 0, true);
}

void render_preface_screen(SDL_Renderer* renderer,
                           saeko::AssetManager& assets,
                           int stage,
                           float timer) {
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);

    std::string rel;
    if (stage == 0) {
        const int idx = static_cast<int>(timer * 12.0f);
        if (idx < 20) {
            rel = "images/title/safehavnstudio/intro/safehavn_appear_" + pad4(idx) + ".png";
        } else {
            rel = "images/title/safehavnstudio/loop/safehavn_static_0000.png";
        }
    } else if (stage == 1) {
        const int idx = static_cast<int>(timer * 12.0f);
        if (idx < 15) {
            rel = "images/title/hyperreal/intro/hr_custom_appear_" + pad4(idx) + ".png";
        } else {
            const int loop_idx = (static_cast<int>((timer - 1.25f) * 6.0f)) % 3;
            rel = "images/title/hyperreal/loop/hr_custom_loop_" + pad4(loop_idx) + ".png";
        }
    } else {
        const int idx = std::min(19, static_cast<int>(timer * 8.0f));
        rel = "images/effects/preface/preface_" + pad4(idx) + ".png";
    }

    int w = 0;
    int h = 0;
    SDL_Texture* tex = assets.load_texture(rel, &w, &h);
    if (!tex && stage == 0) {
        tex = assets.load_texture("images/title/savehavnstudio.png", &w, &h);
    } else if (!tex && stage == 1) {
        tex = assets.load_texture("images/title/hyperreal.png", &w, &h);
    }
    draw_centered_scaled_texture(renderer, tex, w, h, 4, 0);
}

void render_intro_screen(SDL_Renderer* renderer,
                         saeko::AssetManager& assets,
                         int slide_idx,
                         float slide_timer,
                         const std::string intro_texts[2]) {
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);

    if (slide_idx < 0 || slide_idx >= kIntroSlideCount) {
        return;
    }

    const IntroSlideDef& def = kIntroSlides[slide_idx];
    const int frame = (static_cast<int>(slide_timer * 4.0f)) % def.frame_count;
    const std::string rel = std::string("images/intro/") + def.folder + "/" +
                            def.prefix + pad4(frame) + ".png";

    int w = 0;
    int h = 0;
    if (SDL_Texture* tex = assets.load_texture(rel, &w, &h)) {
        draw_centered_scaled_texture(renderer, tex, w, h, 4, 0);
    }

    if (def.text_index >= 0 && def.text_index < 2 && !intro_texts[def.text_index].empty()) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 175);
        SDL_Rect bar{80, ALTO_NATIVO - 135, ANCHO_NATIVO - 160, 100};
        SDL_RenderFillRect(renderer, &bar);
        saeko::TextRenderer::draw_text_shadow(
            renderer, intro_texts[def.text_index],
            ANCHO_NATIVO / 2, ALTO_NATIVO - 118, 2,
            SDL_Color{245, 245, 250, 255}, ANCHO_NATIVO - 220, true);
    }
}

void render_title_overlay(SDL_Renderer* renderer,
                          saeko::AssetManager& assets,
                          float title_timer,
                          const std::string& lang,
                          int cursor,
                          bool has_save) {
    (void)lang;
    const int logo_frame = (static_cast<int>(title_timer * 4.0f)) % 3;
    const std::string logo_rel =
        "images/title/gamelogo/logo_" + pad4(logo_frame) + ".png";
    int lw = 0;
    int lh = 0;
    if (SDL_Texture* logo_tex = assets.load_texture(logo_rel, &lw, &lh)) {
        const int draw_w = (lw <= 320) ? ((lw * 3) / 2) : ((lw * 3) / 4);
        const int draw_h = (lw <= 320) ? ((lh * 3) / 2) : ((lh * 3) / 4);
        SDL_Rect dst{52, 260, draw_w, draw_h};
        SDL_RenderCopy(renderer, logo_tex, nullptr, &dst);
    }

    const std::string options[4] = {
        assets.ui_text("title", "start", "Start"),
        assets.ui_text("title", "continue", "Continue"),
        assets.ui_text("title", "settings", "Settings"),
        assets.ui_text("title", "exit", "Quit")
    };

    const int col_x[2] = {415, 565};
    const int row_y[2] = {276, 326};
    for (int i = 0; i < 4; ++i) {
        const bool sel = (i == cursor);
        const int col_idx = i % 2;
        const int row_idx = i / 2;
        SDL_Color col = sel ? SDL_Color{245, 245, 245, 255}
                            : SDL_Color{130, 130, 130, 255};
        if (i == 1 && !has_save) {
            col = sel ? SDL_Color{160, 160, 160, 255}
                      : SDL_Color{75, 75, 75, 255};
        }
        saeko::TextRenderer::draw_text_shadow(
            renderer, options[i], col_x[col_idx], row_y[row_idx], 2, col);
    }
}

void draw_tri_arrow(SDL_Renderer* renderer, int cx, int cy, bool point_right, SDL_Color col) {
    const int half_h = 6;
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_Rect clear_r{cx - half_h, cy - half_h, half_h * 2 + 1, half_h * 2 + 1};
    SDL_RenderFillRect(renderer, &clear_r);

    SDL_SetRenderDrawColor(renderer, col.r, col.g, col.b, col.a);
    for (int dy = -half_h; dy <= half_h; ++dy) {
        const int width = (half_h - (dy < 0 ? -dy : dy)) * 2;
        if (point_right) {
            SDL_RenderDrawLine(renderer, cx - half_h, cy + dy, cx - half_h + width, cy + dy);
        } else {
            SDL_RenderDrawLine(renderer, cx + half_h - width, cy + dy, cx + half_h, cy + dy);
        }
    }
}

void draw_volume_blocks(SDL_Renderer* renderer, int start_x, int center_y, int vol_0_to_10) {
    const int v = clamp_vol_10(vol_0_to_10);
    const int block_w = 10;
    const int block_h = 14;
    const int gap = 5;
    for (int i = 0; i < 10; ++i) {
        SDL_Rect r{start_x + i * (block_w + gap), center_y - block_h / 2, block_w, block_h};
        if (i < v) {
            SDL_SetRenderDrawColor(renderer, 240, 240, 240, 255);
        } else {
            SDL_SetRenderDrawColor(renderer, 55, 55, 55, 255);
        }
        SDL_RenderFillRect(renderer, &r);
    }
}

std::string wrap_two_lines(const std::string& raw, std::size_t max_chars) {
    if (raw.find('\n') != std::string::npos || raw.size() <= max_chars) {
        return raw;
    }
    const std::size_t sp = raw.find(' ');
    if (sp == std::string::npos) {
        return raw;
    }
    std::string out = raw;
    out[sp] = '\n';
    return out;
}

void render_settings_overlay(SDL_Renderer* renderer,
                             saeko::AssetManager& assets,
                             const saeko::GameSettings& cfg,
                             int cursor) {
    const int panel_x = 340;
    const int panel_y = 42;
    const int panel_w = 600;
    const int panel_h = 636;

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_Rect panel{panel_x, panel_y, panel_w, panel_h};
    SDL_RenderFillRect(renderer, &panel);

    SDL_SetRenderDrawColor(renderer, 95, 95, 95, 255);
    SDL_RenderDrawRect(renderer, &panel);

    std::string header = assets.ui_text("title", "settings", "SETTINGS");
    for (char& c : header) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - ('a' - 'A'));
    }
    saeko::TextRenderer::draw_text(
        renderer, header, panel_x + 32, panel_y + 22, 2,
        SDL_Color{235, 235, 235, 255});

    const char* lang_label = cfg.lang.c_str();
    for (int i = 0; i < kLanguageCount; ++i) {
        if (cfg.lang == kLanguages[i].code) {
            lang_label = kLanguages[i].label;
            break;
        }
    }

    const std::string labels[6] = {
        "Language",
        wrap_two_lines(assets.ui_text("settings", "volume_bgm", "Music Volume"), 14),
        wrap_two_lines(assets.ui_text("settings", "volume_fx", "Sound Volume"), 14),
        wrap_two_lines(assets.ui_text("settings", "whisper_speed", "Night Dialogue Speed"), 12),
        wrap_two_lines(assets.ui_text("settings", "dialogue_background", "Text Background"), 12),
        "Confirm\nButton"
    };

    const int left_x = panel_x + 36;
    const int arrow_l_x = panel_x + 266;
    const int content_center_x = panel_x + 408;
    const int arrow_r_x = panel_x + 550;
    const int row_start_y = panel_y + 96;
    const int row_step_y = 78;

    const SDL_Color col_active{245, 245, 245, 255};
    const SDL_Color col_dim{95, 95, 95, 255};

    for (int i = 0; i < 6; ++i) {
        const int y = row_start_y + i * row_step_y;
        const bool sel = (i == cursor);
        const int center_y = y + 7;

        const SDL_Color lbl_col = sel ? col_active : SDL_Color{185, 185, 185, 255};
        const std::size_t nl = labels[i].find('\n');
        if (nl == std::string::npos) {
            saeko::TextRenderer::draw_text(renderer, labels[i], left_x, y, 2, lbl_col);
        } else {
            saeko::TextRenderer::draw_text(
                renderer, labels[i].substr(0, nl), left_x, y - 11, 2, lbl_col);
            saeko::TextRenderer::draw_text(
                renderer, labels[i].substr(nl + 1), left_x, y + 11, 2, lbl_col);
        }

        const SDL_Color arrow_col = sel ? col_active : col_dim;
        draw_tri_arrow(renderer, arrow_l_x, center_y, false, arrow_col);
        draw_tri_arrow(renderer, arrow_r_x, center_y, true, arrow_col);

        if (i == 0) {
            saeko::TextRenderer::draw_text(
                renderer, lang_label, content_center_x, y, 2,
                sel ? col_active : SDL_Color{200, 200, 200, 255}, 0, true);
        } else if (i == 1) {
            draw_volume_blocks(renderer, content_center_x - 72, center_y, cfg.music_volume);
        } else if (i == 2) {
            draw_volume_blocks(renderer, content_center_x - 72, center_y, cfg.fx_volume);
        } else if (i == 3) {
            const std::string n_lbl = assets.ui_text("settings", "speed_normal", "Normal");
            const std::string s_lbl = assets.ui_text("settings", "speed_slow", "Slow");
            const bool is_norm = (cfg.answer_speed == "speed_normal");
            saeko::TextRenderer::draw_text(
                renderer, n_lbl, content_center_x - 65, y, 2,
                is_norm ? col_active : col_dim, 0, true);
            saeko::TextRenderer::draw_text(
                renderer, s_lbl, content_center_x + 65, y, 2,
                !is_norm ? col_active : col_dim, 0, true);
        } else if (i == 4) {
            const std::string n_lbl = assets.ui_text("settings", "effect_normal", "Normal");
            std::string h_lbl = assets.ui_text("settings", "effect_readability", "High");
            if (h_lbl == "High Visibility") {
                h_lbl = "High Vis.";
            }
            const bool is_norm = (cfg.dialogue_background == "effect_normal");
            saeko::TextRenderer::draw_text(
                renderer, n_lbl, content_center_x - 65, y, 2,
                is_norm ? col_active : col_dim, 0, true);
            saeko::TextRenderer::draw_text(
                renderer, h_lbl, content_center_x + 65, y, 2,
                !is_norm ? col_active : col_dim, 0, true);
        } else if (i == 5) {
            saeko::TextRenderer::draw_text(
                renderer, "Cross", content_center_x - 65, y, 2,
                !cfg.confirm_circle ? col_active : col_dim, 0, true);
            saeko::TextRenderer::draw_text(
                renderer, "Circle", content_center_x + 65, y, 2,
                cfg.confirm_circle ? col_active : col_dim, 0, true);
        }
    }

    // Boton cerrar abajo a la derecha dentro del panel (fila 6 = cerrar/guardar)
    const int close_x = panel_x + panel_w - 42;
    const int close_y = panel_y + panel_h - 38;
    const SDL_Color x_col = (cursor == 6) ? col_active : SDL_Color{120, 120, 120, 255};
    SDL_SetRenderDrawColor(renderer, x_col.r, x_col.g, x_col.b, 255);
    for (int d = -8; d <= 8; ++d) {
        SDL_RenderDrawPoint(renderer, close_x + d, close_y + d);
        SDL_RenderDrawPoint(renderer, close_x + d + 1, close_y + d);
        SDL_RenderDrawPoint(renderer, close_x + d, close_y - d);
        SDL_RenderDrawPoint(renderer, close_x + d + 1, close_y - d);
    }
}


std::string format_script_label(const std::string& script_path) {
    if (script_path.empty()) return "---";
    const std::size_t slash = script_path.find_last_of('/');
    std::string base = (slash != std::string::npos) ? script_path.substr(slash + 1) : script_path;
    const std::size_t dot = base.find_last_of('.');
    if (dot != std::string::npos) base = base.substr(0, dot);
    return base;
}

void render_save_slots_overlay(SDL_Renderer* renderer,
                               const std::vector<saeko::SaveSlotInfo>& slots,
                               int cursor,
                               bool is_saving_mode,
                               bool confirm_circle) {
    const int panel_x = 290;
    const int panel_y = 56;
    const int panel_w = 700;
    const int panel_h = 608;

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 6, 6, 10, 240);
    SDL_Rect panel{panel_x, panel_y, panel_w, panel_h};
    SDL_RenderFillRect(renderer, &panel);
    SDL_SetRenderDrawColor(renderer, 120, 125, 145, 255);
    SDL_RenderDrawRect(renderer, &panel);

    const char* title = is_saving_mode ? "SAVE DATA (SELECT SLOT)" : "LOAD DATA (CONTINUE)";
    saeko::TextRenderer::draw_text_shadow(
        renderer, title, panel_x + 32, panel_y + 22, 2,
        SDL_Color{245, 245, 250, 255});

    for (int i = 0; i < saeko::SaveSystem::kSlotCount; ++i) {
        const int y = panel_y + 76 + i * 78;
        const bool sel = (i == cursor);
        const bool locked_auto = (is_saving_mode && i == 0);
        const saeko::SaveSlotInfo& info = slots[i];

        SDL_Rect row{panel_x + 28, y, panel_w - 56, 64};
        if (sel) {
            SDL_SetRenderDrawColor(renderer, 45, 50, 75, 230);
            SDL_RenderFillRect(renderer, &row);
            SDL_SetRenderDrawColor(renderer, 235, 240, 255, 255);
            SDL_RenderDrawRect(renderer, &row);
        } else {
            SDL_SetRenderDrawColor(renderer, 18, 20, 28, 200);
            SDL_RenderFillRect(renderer, &row);
            SDL_SetRenderDrawColor(renderer, 75, 80, 95, 200);
            SDL_RenderDrawRect(renderer, &row);
        }

        char slot_lbl[32];
        if (i == 0) {
            std::snprintf(slot_lbl, sizeof(slot_lbl), "AUTO");
        } else {
            std::snprintf(slot_lbl, sizeof(slot_lbl), "SLOT %d", i);
        }

        SDL_Color name_col = sel ? SDL_Color{255, 230, 140, 255} : SDL_Color{180, 185, 200, 255};
        if (locked_auto) name_col = SDL_Color{95, 95, 105, 255};
        saeko::TextRenderer::draw_text_shadow(renderer, slot_lbl, row.x + 20, row.y + 22, 2, name_col);

        char detail[128];
        if (locked_auto) {
            std::snprintf(detail, sizeof(detail), "Automatic slot only");
        } else if (info.occupied) {
            std::snprintf(detail, sizeof(detail), "Chapter %d  -  %s (skit %s)",
                          info.chapter,
                          format_script_label(info.script_path).c_str(),
                          info.skit.empty() ? "-" : info.skit.c_str());
        } else {
            std::snprintf(detail, sizeof(detail), "Empty");
        }

        SDL_Color det_col = info.occupied ? (sel ? SDL_Color{245, 245, 250, 255} : SDL_Color{170, 175, 190, 255})
                                          : SDL_Color{105, 110, 125, 255};
        saeko::TextRenderer::draw_text_shadow(renderer, detail, row.x + 150, row.y + 22, 2, det_col);
    }

    const char* hint = confirm_circle
        ? "O: Confirmar   |   X: Volver"
        : "X: Confirmar   |   O: Volver";
    saeko::TextRenderer::draw_text_shadow(
        renderer, hint, panel_x + panel_w / 2, panel_y + panel_h - 32, 2,
        SDL_Color{160, 165, 180, 255}, 0, true);
}

}  // namespace

int main(int /*argc*/, char* /*argv*/[]) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("[SAEKO] Iniciando port PS4 (lienzo %dx%d)\n",
                ANCHO_NATIVO, ALTO_NATIVO);

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        abortar("SDL_Init fallo");
    }

    SDL_Window* ventana = SDL_CreateWindow("SAEKO", 0, 0, 1920, 1080, SDL_WINDOW_FULLSCREEN);
    if (!ventana) {
        ventana = SDL_CreateWindow("SAEKO", SDL_WINDOWPOS_UNDEFINED,
                                   SDL_WINDOWPOS_UNDEFINED, ANCHO_NATIVO,
                                   ALTO_NATIVO, SDL_WINDOW_FULLSCREEN_DESKTOP);
    }
    if (!ventana) {
        abortar("SDL_CreateWindow fallo");
    }

    SDL_Renderer* renderer = SDL_CreateRenderer(ventana, -1, SDL_RENDERER_ACCELERATED);
    if (!renderer) {
        std::printf("[SAEKO] Renderer acelerado no disponible (%s); usando software.\n",
                    SDL_GetError());
        renderer = SDL_CreateRenderer(ventana, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!renderer) {
        abortar("SDL_CreateRenderer fallo");
    }

    if (SDL_RenderSetLogicalSize(renderer, ANCHO_NATIVO, ALTO_NATIVO) != 0) {
        abortar("SDL_RenderSetLogicalSize fallo");
    }

    saeko::SaveSystem::ensure_save_dir(); saeko::TrophySystem::init();

    saeko::InputManager input;
    input.init();

    saeko::AssetManager assets;
    assets.init(renderer);

    saeko::NightMode night_mode;
    saeko::DayMode day_mode;

    saeko::GameSettings game_settings;
    std::string current_lang = "en";
    std::string intro_texts[2];
    int launch_cursor = 1;
    int preface_stage = 0;
    float preface_timer = 0.0f;
    int intro_slide = 0;
    float intro_timer = 0.0f;
    std::vector<NovelPageEntry> novel_pages;
    std::size_t novel_page_idx = 0;
    int novel_scroll_y = 0;
    std::vector<StaffEntry> endroll_staff;
    float endroll_scroll_y = 0.0f;
    int title_cursor = 0;
    float title_timer = 0.0f;
    int settings_cursor = 0;
    int slot_cursor = 0;
    bool slot_saving_mode = false;
    bool return_to_playing = false;
    std::vector<saeko::SaveSlotInfo> cached_slots(saeko::SaveSystem::kSlotCount);
    AppState app_state = AppState::Launch;
    saeko::MidnightMode midnight_mode;
    saeko::PhoneMode phone_mode;
    bool modo_dia_activo = false;
    bool modo_medianoche_activo = false;
    bool telefono_activo = false;
    bool auto_drawer_open = false;
    bool has_saved_game = saeko::SaveSystem::has_save_data();
    std::string last_saved_script;
    std::string last_saved_skit;

    auto refresh_slots = [&]() {
        for (int i = 0; i < saeko::SaveSystem::kSlotCount; ++i) {
            cached_slots[i] = saeko::SaveSystem::get_slot_info(i);
        }
        has_saved_game = saeko::SaveSystem::has_save_data(-1);
    };

    auto persist_progress = [&](int slot = 0) {
        if (app_state != AppState::Playing && slot == 0) {
            return;
        }
        saeko::SaveData sd;
        sd.script_path = night_mode.current_script();
        sd.skit = night_mode.current_skit();
        sd.state = night_mode.state();
        if (!sd.script_path.empty() && saeko::SaveSystem::save_game(sd, slot)) {
            has_saved_game = true;
            if (slot == 0) {
                last_saved_script = sd.script_path;
                last_saved_skit = sd.skit;
            }
        }
    };

    auto start_preface_stage = [&](int stage) {
        preface_stage = stage;
        preface_timer = 0.0f;
        app_state = AppState::Preface;
        if (stage == 0) {
            assets.stop_music();
            assets.play_fx("logo_safehavnstudio");
            std::printf("[SAEKO] Escena cambiada: preface (SafeHavn Studio)\n");
        } else if (stage == 1) {
            assets.play_fx("ui_change");
            std::printf("[SAEKO] Escena cambiada: preface (HYPER REAL)\n");
        } else {
            assets.play_music("preface", "noise", true);
            std::printf("[SAEKO] Escena cambiada: preface (advertencia)\n");
        }
    };

    auto enter_intro = [&]() {
        assets.load_ui_language(current_lang);
        load_intro_texts(assets, intro_texts);
        intro_slide = 0;
        intro_timer = 0.0f;
        assets.play_music("intro", "intro", false);
        app_state = AppState::Intro;
        std::printf("[SAEKO] Escena cambiada: intro\n");
    };
    auto enter_title = [&](const std::string& lang) {
        assets.clear_textures();
        current_lang = lang;
        assets.load_ui_language(current_lang);
        day_mode.init(&assets, current_lang);
        day_mode.load_cake("title");
        assets.play_music("title", "title", true);
        has_saved_game = saeko::SaveSystem::has_save_data();
        title_cursor = 0;
        title_timer = 0.0f;
        app_state = AppState::Title;
        std::printf("[SAEKO] Escena cambiada: title (lang=%s)\n", current_lang.c_str());
    };


    auto enter_novel = [&]() {
        novel_pages = load_novel_pages(current_lang);
        novel_page_idx = 0;
        if (novel_pages.empty()) {
            enter_title(current_lang);
        } else {
            app_state = AppState::Novel;
            std::printf("[SAEKO] Escena cambiada: novelpages (%zu paginas)\n", novel_pages.size());
        }
    };

    auto enter_endroll = [&](const std::string& variant) {
        endroll_staff = load_staff_credits(current_lang);
        endroll_scroll_y = 0.0f;
        modo_dia_activo = false;
        modo_medianoche_activo = false;
        telefono_activo = false;
        assets.play_music("ending", variant.empty() ? "g" : variant, false);
        app_state = AppState::Endroll;
        std::printf("[SAEKO] Escena cambiada: endroll (%s)\n", variant.c_str());
    };

    

    auto resolve_current_day = [&]() -> int {
        const std::string& scr = night_mode.current_script();
        for (int d = 1; d <= 7; ++d) {
            char pat1[24], pat2[24];
            std::snprintf(pat1, sizeof(pat1), "day_%d", d);
            std::snprintf(pat2, sizeof(pat2), "night_%d", d);
            if (scr.find(pat1) != std::string::npos || scr.find(pat2) != std::string::npos) {
                return d;
            }
        }
        return std::max(1, night_mode.state().chapter);
    };

    auto start_script = [&](const std::string& rel_script,
                            const saeko::GameState* restored_state = nullptr) {
        assets.stop_music();
        assets.clear_textures();
        day_mode.init(&assets, current_lang);
        phone_mode.init(&assets, current_lang);
        night_mode.init(&assets, current_lang, rel_script);
        if (restored_state) {
            night_mode.restore_state(*restored_state);
        }
        night_mode.set_answer_speed(game_settings.answer_speed);
        night_mode.set_dialogue_background(game_settings.dialogue_background);
        modo_dia_activo = false;
        telefono_activo = false;
        auto_drawer_open = false;
        app_state = AppState::Playing;
        persist_progress();
        std::printf("[SAEKO] Iniciando guion: %s\n", rel_script.c_str());
    };

    if (saeko::SaveSystem::load_settings(game_settings)) {
        current_lang = game_settings.lang;
        input.set_confirm_circle(game_settings.confirm_circle);
        apply_audio_settings(assets, game_settings);
        assets.load_ui_language(current_lang);
        for (int i = 0; i < kLanguageCount; ++i) {
            if (current_lang == kLanguages[i].code) {
                launch_cursor = i;
                break;
            }
        }
        start_preface_stage(0);
    } else {
        input.set_confirm_circle(game_settings.confirm_circle);
        apply_audio_settings(assets, game_settings);
        std::printf("[SAEKO] Escena cambiada: launch (seleccion de idioma)\n");
    }

    bool ejecutando = true;
    Uint32 ultimo = SDL_GetTicks();
    while (ejecutando) {
        const Uint32 ahora = SDL_GetTicks();
        const float dt = static_cast<float>(ahora - ultimo) / 1000.0f;
        ultimo = ahora;

        input.begin_frame();
        SDL_Event evento;
        while (SDL_PollEvent(&evento)) {
            input.handle_event(evento);
        }
        if (input.quit_requested()) {
            ejecutando = false;
        }

        const float clamped_dt = dt > 0.1f ? 0.1f : dt;
        if (app_state == AppState::Launch) {
            if (input.just_pressed(saeko::InputAction::Up)) {
                launch_cursor = (launch_cursor == 0) ? (kLanguageCount - 1) : (launch_cursor - 1);
                assets.play_fx("ui_hover");
            } else if (input.just_pressed(saeko::InputAction::Down)) {
                launch_cursor = (launch_cursor + 1) % kLanguageCount;
                assets.play_fx("ui_hover");
            } else if (input.just_pressed(saeko::InputAction::Confirm)) {
                assets.play_fx("ui_submit");
                const std::string chosen = kLanguages[launch_cursor].code;
                game_settings.lang = chosen;
                assets.play_fx("ui_cancel");
                saeko::SaveSystem::save_settings(game_settings);
                night_mode.set_answer_speed(game_settings.answer_speed);
                night_mode.set_dialogue_background(game_settings.dialogue_background);
                current_lang = chosen;
                assets.load_ui_language(current_lang);
                start_preface_stage(0);
            }
        } else if (app_state == AppState::Preface) {
            preface_timer += clamped_dt;
            const float stage_dur = (preface_stage == 2) ? 4.5f : 3.2f;
            if (preface_timer >= stage_dur || input.just_pressed(saeko::InputAction::Confirm)) {
                if (preface_stage < 2) {
                    start_preface_stage(preface_stage + 1);
                } else {
                    enter_intro();
                }
            }
        } else if (app_state == AppState::Intro) {
            intro_timer += clamped_dt;
            const float slide_dur = kIntroSlides[intro_slide].duration;
            if (intro_timer >= slide_dur || input.just_pressed(saeko::InputAction::Confirm)) {
                if (intro_slide + 1 < kIntroSlideCount) {
                    ++intro_slide;
                    intro_timer = 0.0f;
                } else {
                    enter_title(current_lang);
                }
            } else if (input.just_pressed(saeko::InputAction::Menu)) {
                enter_title(current_lang);
            }
        } else if (app_state == AppState::Novel) {
            if (input.just_pressed(saeko::InputAction::Confirm)) {
                if (novel_page_idx + 1 < novel_pages.size()) {
                    ++novel_page_idx;
                } else {
                    enter_title(current_lang);
                }
            } else if (input.just_pressed(saeko::InputAction::Cancel) && novel_page_idx > 0) {
                --novel_page_idx;
            } else if (input.just_pressed(saeko::InputAction::Menu)) {
                enter_title(current_lang);
            }
        } else if (app_state == AppState::Endroll) {
            const float speed = input.is_held(saeko::InputAction::Confirm) ? 140.0f : 42.0f;
            endroll_scroll_y += clamped_dt * speed;
            const float total_h = static_cast<float>(endroll_staff.size() * 68 + ALTO_NATIVO + 120);
            if (endroll_scroll_y >= total_h || input.just_pressed(saeko::InputAction::Menu)) {
                enter_title(current_lang);
            }
        } else if (app_state == AppState::Title) {
            title_timer += clamped_dt;
            day_mode.compositor().update(clamped_dt);
            if (input.just_pressed(saeko::InputAction::Up) || input.just_pressed(saeko::InputAction::Down)) {
                title_cursor ^= 2;
                assets.play_fx("ui_hover");
            } else if (input.just_pressed(saeko::InputAction::Left) || input.just_pressed(saeko::InputAction::Right)) {
                title_cursor ^= 1;
                assets.play_fx("ui_hover");
            } else if (input.just_pressed(saeko::InputAction::Confirm)) {
                if (title_cursor == 0) {
                    assets.play_fx("ui_submit");
                    start_script("scripts/prod/" + current_lang + "/basic/prologue.csv", nullptr);
                } else if (title_cursor == 1) {
                    refresh_slots();
                    if (has_saved_game) {
                        assets.play_fx("ui_submit");
                        slot_cursor = 0;
                        slot_saving_mode = false;
                        app_state = AppState::SaveSlots;
                        std::printf("[SAEKO] Escena cambiada: save_slots (load)\n");
                    } else {
                        assets.play_fx("ui_cancel");
                    }
                } else if (title_cursor == 2) {
                    assets.play_fx("ui_submit");
                    settings_cursor = 0;
                    app_state = AppState::Settings;
                    std::printf("[SAEKO] Escena cambiada: settings\n");
                } else {
                    assets.play_fx("ui_cancel");
                    ejecutando = false;
                }
            }
        } else if (app_state == AppState::SaveSlots) {
            if (!slot_saving_mode) {
                title_timer += clamped_dt;
                day_mode.compositor().update(clamped_dt);
            }
            const int min_slot = slot_saving_mode ? 1 : 0;
            if (input.just_pressed(saeko::InputAction::Up)) {
                slot_cursor = (slot_cursor <= min_slot) ? (saeko::SaveSystem::kSlotCount - 1) : (slot_cursor - 1);
                assets.play_fx("ui_hover");
            } else if (input.just_pressed(saeko::InputAction::Down)) {
                slot_cursor = (slot_cursor + 1 >= saeko::SaveSystem::kSlotCount) ? min_slot : (slot_cursor + 1);
                assets.play_fx("ui_hover");
            } else if (input.just_pressed(saeko::InputAction::Cancel)) {
                assets.play_fx("ui_cancel");
                app_state = (slot_saving_mode || return_to_playing) ? AppState::Playing : AppState::Title; return_to_playing = false;
            } else if (input.just_pressed(saeko::InputAction::Confirm)) {
                if (slot_saving_mode) {
                    assets.play_fx("ui_submit");
                    persist_progress(slot_cursor);
                    refresh_slots();
                    app_state = AppState::Playing;
                } else {
                    saeko::SaveData loaded;
                    if (saeko::SaveSystem::load_game(loaded, slot_cursor)) {
                        assets.play_fx("ui_submit");
                        current_lang = loaded.state.language;
                        game_settings.lang = current_lang;
                        assets.load_ui_language(current_lang);
                        start_script(loaded.script_path, &loaded.state);
                    } else {
                        assets.play_fx("ui_cancel");
                    }
                }
            }
        } else if (app_state == AppState::Settings) {
            title_timer += clamped_dt;
            day_mode.compositor().update(clamped_dt);

            auto cycle_language = [&](int delta) {
                int idx = 1;
                for (int i = 0; i < kLanguageCount; ++i) {
                    if (game_settings.lang == kLanguages[i].code) {
                        idx = i;
                        break;
                    }
                }
                idx = (idx + delta + kLanguageCount) % kLanguageCount;
                game_settings.lang = kLanguages[idx].code;
                current_lang = game_settings.lang;
                assets.load_ui_language(current_lang);
            };

            auto toggle_confirm_button = [&]() {
                game_settings.confirm_circle = !game_settings.confirm_circle;
                input.set_confirm_circle(game_settings.confirm_circle);
            };

            if (input.just_pressed(saeko::InputAction::Up)) {
                settings_cursor = (settings_cursor == 0) ? 6 : (settings_cursor - 1);
                assets.play_fx("ui_hover");
            } else if (input.just_pressed(saeko::InputAction::Down)) {
                settings_cursor = (settings_cursor + 1) % 7;
                assets.play_fx("ui_hover");
            } else if (input.just_pressed(saeko::InputAction::Left)) {
                if (settings_cursor == 0) {
                    cycle_language(-1);
                } else if (settings_cursor == 1) {
                    game_settings.music_volume = clamp_vol_10(game_settings.music_volume - 1);
                    apply_audio_settings(assets, game_settings);
                } else if (settings_cursor == 2) {
                    game_settings.fx_volume = clamp_vol_10(game_settings.fx_volume - 1);
                    apply_audio_settings(assets, game_settings);
                    assets.play_fx("ui_change");
                } else if (settings_cursor == 3) {
                    game_settings.answer_speed =
                        (game_settings.answer_speed == "speed_normal") ? "speed_slow" : "speed_normal";
                } else if (settings_cursor == 4) {
                    game_settings.dialogue_background =
                        (game_settings.dialogue_background == "effect_normal") ? "effect_readability" : "effect_normal";
                } else if (settings_cursor == 5) {
                    toggle_confirm_button();
                }
            } else if (input.just_pressed(saeko::InputAction::Right)) {
                if (settings_cursor == 0) {
                    cycle_language(1);
                } else if (settings_cursor == 1) {
                    game_settings.music_volume = clamp_vol_10(game_settings.music_volume + 1);
                    apply_audio_settings(assets, game_settings);
                } else if (settings_cursor == 2) {
                    game_settings.fx_volume = clamp_vol_10(game_settings.fx_volume + 1);
                    apply_audio_settings(assets, game_settings);
                    assets.play_fx("ui_change");
                } else if (settings_cursor == 3) {
                    game_settings.answer_speed =
                        (game_settings.answer_speed == "speed_normal") ? "speed_slow" : "speed_normal";
                } else if (settings_cursor == 4) {
                    game_settings.dialogue_background =
                        (game_settings.dialogue_background == "effect_normal") ? "effect_readability" : "effect_normal";
                } else if (settings_cursor == 5) {
                    toggle_confirm_button();
                }
            } else if (input.just_pressed(saeko::InputAction::Cancel) ||
                       (input.just_pressed(saeko::InputAction::Confirm) && settings_cursor == 6)) {
                assets.play_fx("ui_cancel");
                saeko::SaveSystem::save_settings(game_settings);
                night_mode.set_answer_speed(game_settings.answer_speed);
                night_mode.set_dialogue_background(game_settings.dialogue_background);
                if (return_to_playing) { return_to_playing = false; app_state = AppState::Playing; } else { app_state = AppState::Title; std::printf("[SAEKO] Escena cambiada: title (lang=%s)\n", current_lang.c_str()); }
            } else if (input.just_pressed(saeko::InputAction::Confirm)) {
                if (settings_cursor == 0) {
                    cycle_language(1);
                } else if (settings_cursor == 3) {
                    game_settings.answer_speed =
                        (game_settings.answer_speed == "speed_normal") ? "speed_slow" : "speed_normal";
                } else if (settings_cursor == 4) {
                    game_settings.dialogue_background =
                        (game_settings.dialogue_background == "effect_normal") ? "effect_readability" : "effect_normal";
                } else if (settings_cursor == 5) {
                    toggle_confirm_button();
                }
            }
        } else {
            if (!modo_medianoche_activo && !telefono_activo && !auto_drawer_open) {
                if (input.just_pressed(saeko::InputAction::Cancel)) {
                    assets.play_fx("ui_submit");
                    refresh_slots();
                    slot_cursor = 1;
                    slot_saving_mode = true;
                    return_to_playing = true;
                    app_state = AppState::SaveSlots;
                } else if (input.just_pressed(saeko::InputAction::L1)) {
                    assets.play_fx("ui_submit");
                    refresh_slots();
                    slot_cursor = 0;
                    slot_saving_mode = false;
                    return_to_playing = true;
                    app_state = AppState::SaveSlots;
                } else if (input.just_pressed(saeko::InputAction::R1)) {
                    assets.play_fx("ui_submit");
                    settings_cursor = 0;
                    return_to_playing = true;
                    app_state = AppState::Settings;
                } else if (input.just_pressed(saeko::InputAction::Start)) {
                    assets.play_fx("ui_cancel");
                    persist_progress();
                    app_state = AppState::Title;
                }
            }
            if (!modo_medianoche_activo && !telefono_activo && !auto_drawer_open &&
                input.just_pressed(saeko::InputAction::Menu)) {
                assets.play_fx("ui_submit");
                telefono_activo = true;
                phone_mode.sync_with_game_state(night_mode.state(), resolve_current_day());
                phone_mode.open();
            }

            if (telefono_activo) {
                if (!phone_mode.update(clamped_dt, input)) {
                    telefono_activo = false;
                    switch (phone_mode.consume_action()) {
                        case saeko::PhoneMode::ExternalAction::StartSukebo:
                            midnight_mode.init(&assets, "normal");
                            modo_medianoche_activo = true;
                            modo_dia_activo = false;
                            auto_drawer_open = false;
                            break;
                        case saeko::PhoneMode::ExternalAction::OpenSave:
                            refresh_slots();
                            slot_cursor = 1;
                            slot_saving_mode = true;
                            return_to_playing = true;
                            app_state = AppState::SaveSlots;
                            break;
                        case saeko::PhoneMode::ExternalAction::OpenLoad:
                            refresh_slots();
                            slot_cursor = 0;
                            slot_saving_mode = false;
                            return_to_playing = true;
                            app_state = AppState::SaveSlots;
                            break;
                        case saeko::PhoneMode::ExternalAction::OpenSettings:
                            settings_cursor = 0;
                            return_to_playing = true;
                            app_state = AppState::Settings;
                            break;
                        case saeko::PhoneMode::ExternalAction::ExitToTitle:
                            persist_progress();
                            app_state = AppState::Title;
                            break;
                        default:
                            break;
                    }
                }
            } else if (night_mode.pending_endroll_request()) {
                enter_endroll(night_mode.consume_endroll_request());
            } else if (!modo_medianoche_activo && night_mode.pending_midnight_request()) {
                night_mode.consume_midnight_request();
                telefono_activo = true;
                modo_dia_activo = false;
                auto_drawer_open = false;
                phone_mode.sync_with_game_state(night_mode.state(), resolve_current_day());
                phone_mode.open(true);
            }
            if (modo_medianoche_activo) {
                midnight_mode.update(clamped_dt, input);
                if (midnight_mode.is_finished()) {
                    modo_medianoche_activo = false;
                    assets.clear_textures();
                    const std::string& prev = night_mode.current_script();
                    int next_day = night_mode.state().chapter + 1;
                    for (int d = 1; d <= 6; ++d) {
                        char pat[32];
                        std::snprintf(pat, sizeof(pat), "night_%d.csv", d);
                        if (prev.find(pat) != std::string::npos) {
                            next_day = d + 1;
                            break;
                        }
                    }
                    if (next_day < 2) next_day = 2;
                    if (next_day > 7) next_day = 7;
                    std::string next_script = "scripts/prod/" + current_lang + "/day_" +
                                              std::to_string(next_day) + ".csv";
                    if (next_day == 7) {
                        next_script = "scripts/prod/" + current_lang + "/day_7g.csv";
                    }
                    night_mode.load_script(next_script);
                    persist_progress();
                }
            } else {
                const saeko::NightMode::DrawerRequest req = night_mode.pending_drawer_request();
                if (req != saeko::NightMode::DrawerRequest::None && !auto_drawer_open) {
                    auto_drawer_open = true;
                    modo_dia_activo = true;
                    if (req == saeko::NightMode::DrawerRequest::SelectCharacter) {
                        day_mode.begin_interaction(saeko::DayMode::InteractionMode::SelectCharacter,
                                                   night_mode.state());
                    } else if (req == saeko::NightMode::DrawerRequest::PickItemAndCharacter) {
                        day_mode.begin_interaction(saeko::DayMode::InteractionMode::PickItemAndCharacter,
                                                   night_mode.state());
                    } else if (req == saeko::NightMode::DrawerRequest::JudgeCharacter) {
                        day_mode.begin_interaction(saeko::DayMode::InteractionMode::JudgeCharacter,
                                                   night_mode.state());
                    }
                }
                if (!auto_drawer_open && input.just_pressed(saeko::InputAction::Select)) {
                    modo_dia_activo = !modo_dia_activo;
                    if (modo_dia_activo) {
                        day_mode.sync_with_game_state(night_mode.state());
                    }
                }
                if (modo_dia_activo) {
                    day_mode.update(clamped_dt, input);
                    if (auto_drawer_open) {
                        const saeko::DrawerSelectionResult sel = day_mode.consume_selection_result();
                        if (sel.ready) {
                            auto_drawer_open = false;
                            modo_dia_activo = false;
                            if (req == saeko::NightMode::DrawerRequest::SelectCharacter) {
                                night_mode.submit_drawer_select(sel.char_id);
                            } else if (req == saeko::NightMode::DrawerRequest::PickItemAndCharacter) {
                                night_mode.submit_drawer_pick(sel.char_id, sel.item_id);
                            } else if (req == saeko::NightMode::DrawerRequest::JudgeCharacter) {
                                night_mode.submit_drawer_judge(sel.char_id);
                            }
                            persist_progress();
                        }
                    }
                } else {
                    night_mode.update(clamped_dt, input);
                    if (night_mode.current_script() != last_saved_script ||
                        night_mode.current_skit() != last_saved_skit) {
                        persist_progress();
                    }
                }
            }
        }

        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        if (app_state == AppState::Launch) {
            render_launch_screen(renderer, launch_cursor, game_settings.confirm_circle);
        } else if (app_state == AppState::Preface) {
            render_preface_screen(renderer, assets, preface_stage, preface_timer);
        } else if (app_state == AppState::Intro) {
            render_intro_screen(renderer, assets, intro_slide, intro_timer, intro_texts);
        } else if (app_state == AppState::Novel) {
            render_novel_screen(renderer, novel_pages, novel_page_idx, novel_scroll_y);
        } else if (app_state == AppState::Endroll) {
            render_endroll_screen(renderer, endroll_staff, endroll_scroll_y);
        } else if (app_state == AppState::Title) {
            day_mode.compositor().render(renderer, 0, 0);
            render_title_overlay(renderer, assets, title_timer, current_lang, title_cursor, has_saved_game);
        } else if (app_state == AppState::Settings) {
            if (return_to_playing) { if (modo_dia_activo) day_mode.render(renderer); else night_mode.render(renderer); } else { day_mode.compositor().render(renderer, 0, 0); }
            render_settings_overlay(renderer, assets, game_settings, settings_cursor);
        } else if (app_state == AppState::SaveSlots) {
            if (slot_saving_mode) {
                if (modo_dia_activo) day_mode.render(renderer);
                else night_mode.render(renderer);
            } else {
                day_mode.compositor().render(renderer, 0, 0);
            }
            render_save_slots_overlay(renderer, cached_slots, slot_cursor, slot_saving_mode, game_settings.confirm_circle);
        } else {
            if (modo_medianoche_activo) {
                midnight_mode.render(renderer);
            } else if (modo_dia_activo) {
                day_mode.render(renderer);
            } else {
                night_mode.render(renderer);
            }
            if (telefono_activo) {
                phone_mode.render(renderer);
            }
        }
        SDL_RenderPresent(renderer);

        const Uint32 frame_ms = SDL_GetTicks() - ahora;
        if (frame_ms < MS_POR_FRAME) {
            SDL_Delay(MS_POR_FRAME - frame_ms);
        }
    }

    persist_progress();
    saeko::TrophySystem::shutdown(); saeko::TextRenderer::shutdown(); assets.shutdown();
    input.shutdown();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(ventana);
    SDL_Quit();
    std::printf("[SAEKO] Fin.\n");
    return 0;
}



