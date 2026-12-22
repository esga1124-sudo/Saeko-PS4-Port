#include "night_mode.hpp"

#include <cstdio>
#include <cstdlib>

#include "text_renderer.hpp"

namespace saeko {

namespace {

constexpr int kLogicalW = 1280;
constexpr int kLogicalH = 720;

std::string pad4(int n) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%04d", n);
    return std::string(buf);
}

std::string resolve_goto_script(const std::string& lang,
                                const std::string& mode,
                                const std::string& name,
                                const std::string& variant) {
    const std::string base = "scripts/prod/" + lang + "/";
    if (mode == "basic") {
        return base + "basic/" + name + ".csv";
    }
    if (mode == "day" || mode == "night") {
        if (!variant.empty() &&
            (variant == "7g" || variant == "7p" ||
             variant == "kina" || variant == "yui" || variant == "shimon")) {
            if (variant == "7g" || variant == "7p") {
                return base + mode + "_" + variant + ".csv";
            }
            return base + mode + "_" + name + "_" + variant + ".csv";
        }
        return base + mode + "_" + name + ".csv";
    }
    return "";
}

}  // namespace

bool NightMode::init(AssetManager* assets,
                     const std::string& language,
                     const std::string& initial_script) {
    assets_ = assets;
    state_.reset_defaults();
    state_.language = language.empty() ? "en" : language;

    const std::string sp_path =
        AssetManager::full_path("scripts/prod/" + state_.language + "/speakers.csv");
    if (load_speakers_csv(sp_path.c_str(), speakers_)) {
        engine_.set_speakers(speakers_);
    } else {
        std::printf("[SAEKO][Night] Aviso: no se pudo cargar %s\n", sp_path.c_str());
    }

    const std::string cand_path =
        AssetManager::full_path("scripts/prod/" + state_.language + "/candidates.csv");
    CsvTable cand_table;
    if (load_csv_table(cand_path.c_str(), cand_table, true)) {
        candidates_.clear();
        for (const auto& row : cand_table.rows) {
            if (row.size() >= 2 && !row.at(0).empty()) {
                candidates_[row.at(0)] = row.at(1);
            }
        }
    }

    return load_script(initial_script);
}

bool NightMode::load_script(const std::string& rel_path) {
    if (!engine_.load_script(rel_path, state_)) {
        return false;
    }
    finished_ = false;
    mode_ = Mode::Idle;
    cake_compositor_.reset();
    use_cake_bg_ = false;
    bg_name_ = "black";
    bg_path_.clear();
    slots_[0] = CharacterSlot{};
    slots_[1] = CharacterSlot{};
    cutin_path_.clear();
    advance_until_blocking();
    return true;
}

NightMode::DrawerRequest NightMode::pending_drawer_request() const {
    if (mode_ == Mode::DrawerSelect) return DrawerRequest::SelectCharacter;
    if (mode_ == Mode::DrawerPick) return DrawerRequest::PickItemAndCharacter;
    if (mode_ == Mode::DrawerJudge) return DrawerRequest::JudgeCharacter;
    return DrawerRequest::None;
}

void NightMode::submit_drawer_select(const std::string& char_id) {
    if (mode_ != Mode::DrawerSelect || char_id.empty()) return;
    engine_.select_choice(char_id);
    advance_until_blocking();
}

void NightMode::submit_drawer_pick(const std::string& char_id, const std::string& item_id) {
    if (mode_ != Mode::DrawerPick || char_id.empty()) return;
    engine_.select_pick_choice(char_id, item_id);
    advance_until_blocking();
}

void NightMode::submit_drawer_judge(const std::string& char_id) {
    if (mode_ != Mode::DrawerJudge || char_id.empty()) return;
    engine_.select_choice(char_id);
    advance_until_blocking();
}

void NightMode::set_answer_speed(const std::string& speed) { chars_per_sec_ = (speed == "speed_slow") ? 22.0f : 45.0f; }
void NightMode::set_dialogue_background(const std::string& bg) { high_readability_bg_ = (bg == "effect_readability"); }

const SpeakerEntry* NightMode::find_speaker(const std::string& id) const {
    for (const SpeakerEntry& sp : speakers_) {
        if (sp.id == id) {
            return &sp;
        }
    }
    return nullptr;
}

std::string NightMode::resolve_candidate_text(const std::string& id) const {
    auto it = candidates_.find(id);
    if (it != candidates_.end() && !it->second.empty()) {
        return it->second;
    }
    return id;
}

void NightMode::set_character_slot(CharacterSlot& slot,
                                   const std::string& char_id,
                                   const std::string& expr) {
    if (!slot.visible || slot.char_id != char_id || slot.expression != expr) {
        slot.visible = true;
        slot.char_id = char_id;
        slot.expression = expr;
        slot.slide_x = 0.0f;
        slot.target_slide_x = 0.0f;
        load_counts_for_slot(slot);
    }
}

void NightMode::load_counts_for_slot(CharacterSlot& slot) {
    slot.start_frame = 0;
    slot.frame_count = 1;
    slot.fps = 2;
    slot.anim_timer = 0.0f;
    slot.current_offset = 0;

    std::string base = "images/characters/" + slot.char_id + "/";
    auto vit = state_.variants.find(slot.char_id);
    if (vit != state_.variants.end() && !vit->second.empty()) {
        const std::string var_counts = AssetManager::full_path(
            base + vit->second + "/" + slot.expression + "/counts.csv");
        std::vector<std::vector<std::string>> rows;
        if (load_csv_file(var_counts.c_str(), rows, true) && !rows.empty() &&
            rows.at(0).size() >= 3) {
            slot.start_frame = std::atoi(rows.at(0).at(0).c_str());
            slot.frame_count = std::atoi(rows.at(0).at(1).c_str());
            slot.fps = std::atoi(rows.at(0).at(2).c_str());
            if (slot.frame_count < 1) slot.frame_count = 1;
            if (slot.fps < 1) slot.fps = 1;
            return;
        }
    }

    const std::string counts_path =
        AssetManager::full_path(base + slot.expression + "/counts.csv");
    std::vector<std::vector<std::string>> rows;
    if (load_csv_file(counts_path.c_str(), rows, true) && !rows.empty() &&
        rows.at(0).size() >= 3) {
        slot.start_frame = std::atoi(rows.at(0).at(0).c_str());
        slot.frame_count = std::atoi(rows.at(0).at(1).c_str());
        slot.fps = std::atoi(rows.at(0).at(2).c_str());
        if (slot.frame_count < 1) slot.frame_count = 1;
        if (slot.fps < 1) slot.fps = 1;
    }
}

std::string NightMode::resolve_bg_path(const std::string& name) const {

if (name.empty() || name == "black") {
return "";
}
if (name == "room") {
const std::string room_bg = "images/room/background.png";
std::FILE* f = std::fopen(AssetManager::full_path(room_bg).c_str(), "rb");
if (f) {
std::fclose(f);
return room_bg;
}
}
const std::string candidates[] = {
"images/" + name + "/background.png",
"images/cakes/" + name + "/bg/default/default_0000.png",
"images/cakes/" + name + "/bg/normal/normal_0000.png",
"images/" + name + ".png",
"images/night/" + name + ".png"
};
for (const std::string& rel : candidates) {
std::FILE* f = std::fopen(AssetManager::full_path(rel).c_str(), "rb");
if (f) {
std::fclose(f);
return rel;
}
}
return "";
}
std::string NightMode::resolve_cutin_path(const std::string& name) const {
if (name.empty()) {
return "";
}
const std::string direct = "images/cutins/" + name + ".png";
std::FILE* f = std::fopen(AssetManager::full_path(direct).c_str(), "rb");
if (f) {
std::fclose(f);
return direct;
}
const std::string folder_frame =
"images/cutins/" + name + "/" + name + "_0000.png";
f = std::fopen(AssetManager::full_path(folder_frame).c_str(), "rb");
if (f) {
std::fclose(f);
return folder_frame;
}
return direct;
}
void NightMode::handle_scene_command(const ScriptCommand& cmd) {
const std::string& tok = cmd.token;
if (tok == "show") {
if (cmd.args.empty()) {
slots_[0].visible = false;
slots_[1].visible = false;
} else if (cmd.args.size() >= 4) {
set_character_slot(slots_[0], cmd.args.at(0), cmd.args.at(1));
set_character_slot(slots_[1], cmd.args.at(2), cmd.args.at(3));
} else if (cmd.args.size() >= 2) {
set_character_slot(slots_[0], cmd.args.at(0), cmd.args.at(1));
slots_[1].visible = false;
}
} else if (tok == "hide") {
if (cmd.args.empty()) {
slots_[0].visible = false;
slots_[1].visible = false;
} else {
for (CharacterSlot& s : slots_) {
if (s.visible && s.char_id == cmd.args.at(0)) {
s.visible = false;
}
}
}
} else if (tok == "slide") {
if (cmd.args.size() >= 3 &&
(cmd.args.at(1) == "in" || cmd.args.at(1) == "out")) {
const std::string& char_id = cmd.args.at(0);
const bool is_in = (cmd.args.at(1) == "in");
const float dir = (cmd.args.at(2) == "left") ? -1.0f : 1.0f;
CharacterSlot& s = slots_[0];
s.char_id = char_id;
if (is_in) {
s.visible = true;
s.slide_x = dir * 360.0f;
s.target_slide_x = 0.0f;
} else {
s.target_slide_x = dir * 640.0f;
}
} else if (!cmd.args.empty()) {
const std::string& cam = cmd.args.at(0);
const int px = (cmd.args.size() >= 2) ? std::atoi(cmd.args.at(1).c_str()) : 0;
if (cam == "reset") {
camera_offset_x_ = 0;
camera_offset_y_ = 0;
} else if (cam == "right") {
camera_offset_x_ = -px;
} else if (cam == "top") {
camera_offset_y_ = px;
} else if (cam == "bottom") {
camera_offset_y_ = -px;
}
}
} else if (tok == "cake") {
if (!cmd.args.empty() && !cmd.args.at(0).empty()) {
if (cake_compositor_.load_scene(assets_, cmd.args.at(0))) {
use_cake_bg_ = true;
}
} else {
cake_compositor_.reset();
use_cake_bg_ = false;
}
} else if (tok == "open") {
if (cake_compositor_.load_scene(assets_, "open")) {
use_cake_bg_ = true;
slots_[0].visible = false;
slots_[1].visible = false;
}
} else if (tok == "pose") {
if (!use_cake_bg_ || cake_compositor_.scene_id() != "open") {
if (cake_compositor_.load_scene(assets_, "open")) {
use_cake_bg_ = true;
}
}
std::string spec;
for (const std::string& arg : cmd.args) {
if (!arg.empty()) {
if (!spec.empty()) spec += "|";
spec += arg;
}
}
cake_compositor_.apply_action(spec.empty() ? "default" : spec);
} else if (tok == "interrupt") {
if (use_cake_bg_ && !cmd.args.empty() && !cmd.args.at(0).empty()) {
cake_compositor_.apply_action(cmd.args.at(0));
}
} else if (tok == "action") {
if (use_cake_bg_) {
const std::string act = (!cmd.args.empty() && !cmd.args.at(0).empty())
? cmd.args.at(0)
: "default";
cake_compositor_.apply_action(act);
}
} else if (tok == "bg") {
use_cake_bg_ = false;
if (!cmd.args.empty()) {
bg_name_ = cmd.args.at(0);
bg_path_ = resolve_bg_path(bg_name_);
}
if (cmd.args.size() >= 3) {
const std::string& fx_type = cmd.args.at(1);
const std::string& param = cmd.args.at(2);
if (fx_type == "fade") {
if (param == "in") {
bg_fade_alpha_ = 1.0f;
bg_fade_target_ = 0.0f;
} else if (param == "out") {
bg_fade_alpha_ = 0.0f;
bg_fade_target_ = 1.0f;
}
} else if (fx_type == "quake") {
if (param == "light") {
quake_timer_ = 0.25f;
quake_amplitude_ = 8.0f;
} else if (param == "heavy") {
quake_timer_ = 0.45f;
quake_amplitude_ = 18.0f;
} else if (param == "long") {
quake_timer_ = 0.90f;
quake_amplitude_ = 14.0f;
}
}
} else if (bg_name_ == "black") {
bg_fade_alpha_ = 0.0f;
bg_fade_target_ = 0.0f;
}
} else if (tok == "flash") {
flash_alpha_ = 0.85f;
} else if (tok == "cutin") {
if (cmd.args.empty() || cmd.args.at(0).empty()) {
cutin_path_.clear();
} else {
cutin_path_ = resolve_cutin_path(cmd.args.at(0));
}
} else if (tok == "play" || tok == "dplay") {
if (assets_) {
if (cmd.args.size() >= 2 && !cmd.args.at(0).empty() && !cmd.args.at(1).empty()) {
assets_->play_music(cmd.args.at(0), cmd.args.at(1), true);
} else {
assets_->stop_music();
}
}
} else if (tok == "fx") {
if (assets_ && !cmd.args.empty()) {
assets_->play_fx(cmd.args.at(0));
}
}
}
void NightMode::handle_goto(const ScriptStep& step) {
if (step.goto_mode == "midnight") {
pending_midnight_ = true;
pending_midnight_level_ = step.goto_name;
mode_ = Mode::Wait;
wait_timer_ = 0.0f;
return;
}
const std::string next_path = resolve_goto_script(
state_.language, step.goto_mode, step.goto_name, step.goto_variant);
if (!next_path.empty()) {
std::FILE* f = std::fopen(AssetManager::full_path(next_path).c_str(), "rb");
if (f) {
std::fclose(f);
load_script(next_path);
return;
}
}
std::printf("[SAEKO][Night] goto modo='%s' nombre='%s' pendiente de escena.\n",
step.goto_mode.c_str(), step.goto_name.c_str());
mode_ = Mode::Finished;
finished_ = true;
}
void NightMode::advance_until_blocking() {
while (true) {
const ScriptStep st = engine_.step(state_);
switch (st.kind) {
case ScriptStep::Kind::SceneCommand:
if (st.cmd) {
handle_scene_command(*st.cmd);
}
break;
case ScriptStep::Kind::Dialogue:
mode_ = Mode::Dialogue;
dlg_speaker_id_ = st.speaker_id;
dlg_text_ = st.text;
dlg_visible_chars_ = 0;
dlg_type_timer_ = 0.0f;
dlg_complete_ = dlg_text_.empty();
return;
case ScriptStep::Kind::Choice:
mode_ = Mode::Choice;
choice_ids_ = st.options;
choice_labels_.clear();
choice_labels_.reserve(choice_ids_.size());
for (const std::string& id : choice_ids_) {
choice_labels_.push_back(resolve_candidate_text(id));
}
choice_cursor_ = 0;
if (choice_ids_.empty()) {
advance_until_blocking();
}
return;
case ScriptStep::Kind::SelectCharacter:
mode_ = Mode::DrawerSelect;
return;
case ScriptStep::Kind::PickItemAndCharacter:
mode_ = Mode::DrawerPick;
return;
case ScriptStep::Kind::JudgeCharacter:
mode_ = Mode::DrawerJudge;
return;
case ScriptStep::Kind::Wait:
mode_ = Mode::Wait;
wait_timer_ = (st.wait_seconds > 0.0f) ? st.wait_seconds : 0.5f;
return;
case ScriptStep::Kind::GoTo:
handle_goto(st);
return;
case ScriptStep::Kind::EndOfScript:
case ScriptStep::Kind::None:
mode_ = Mode::Finished;
finished_ = true;
return;
}
}
}
void NightMode::update(float dt, const InputManager& input) {
if (use_cake_bg_) {
cake_compositor_.update(dt);
}
if (flash_alpha_ > 0.0f) {
flash_alpha_ -= dt * 3.0f;
if (flash_alpha_ < 0.0f) flash_alpha_ = 0.0f;
}
if (bg_fade_alpha_ != bg_fade_target_) {
const float step = dt * 1.8f;
if (bg_fade_alpha_ < bg_fade_target_) {
bg_fade_alpha_ += step;
if (bg_fade_alpha_ > bg_fade_target_) bg_fade_alpha_ = bg_fade_target_;
} else {
bg_fade_alpha_ -= step;
if (bg_fade_alpha_ < bg_fade_target_) bg_fade_alpha_ = bg_fade_target_;
}
}
if (quake_timer_ > 0.0f) {
quake_timer_ -= dt;
if (quake_timer_ < 0.0f) quake_timer_ = 0.0f;
}
for (CharacterSlot& s : slots_) {
if (!s.visible) continue;
if (s.frame_count > 1 && s.fps > 0) {
s.anim_timer += dt;
const float frame_dur = 1.0f / static_cast<float>(s.fps);
while (s.anim_timer >= frame_dur) {
s.anim_timer -= frame_dur;
s.current_offset = (s.current_offset + 1) % s.frame_count;
}
}
if (s.slide_x != s.target_slide_x) {
const float diff = s.target_slide_x - s.slide_x;
const float delta = dt * 1800.0f;
if (diff > delta) {
s.slide_x += delta;
} else if (diff < -delta) {
s.slide_x -= delta;
} else {
s.slide_x = s.target_slide_x;
if (s.target_slide_x != 0.0f) {
s.visible = false;
}
}
}
}
if (mode_ == Mode::Wait) {
wait_timer_ -= dt;
if (wait_timer_ <= 0.0f || input.just_pressed(InputAction::Confirm)) {
advance_until_blocking();
}
return;
}
if (mode_ == Mode::Dialogue) {
if (!dlg_complete_) {
dlg_type_timer_ += dt * chars_per_sec_;
while (dlg_type_timer_ >= 1.0f && dlg_visible_chars_ < dlg_text_.size()) {
dlg_type_timer_ -= 1.0f;
TextRenderer::next_utf8(dlg_text_, dlg_visible_chars_);
}
if (dlg_visible_chars_ >= dlg_text_.size()) {
dlg_complete_ = true;
}
}
if (input.just_pressed(InputAction::Confirm) ||
input.is_held(InputAction::ActionAlt)) {
if (!dlg_complete_) {
dlg_visible_chars_ = dlg_text_.size();
dlg_complete_ = true;
} else {
advance_until_blocking();
}
}
return;
}
if (mode_ == Mode::Choice && !choice_ids_.empty()) {
if (input.just_pressed(InputAction::Up)) {
choice_cursor_ = (choice_cursor_ + static_cast<int>(choice_ids_.size()) - 1) %
static_cast<int>(choice_ids_.size());
} else if (input.just_pressed(InputAction::Down)) {
choice_cursor_ = (choice_cursor_ + 1) % static_cast<int>(choice_ids_.size());
} else if (input.just_pressed(InputAction::Confirm)) {
const std::string chosen = choice_ids_.at(static_cast<std::size_t>(choice_cursor_));
engine_.select_choice(chosen);
advance_until_blocking();
}
}
}
void NightMode::draw_character_slot(SDL_Renderer* renderer,
const CharacterSlot& slot,
int center_x,
int bottom_y) {
if (!slot.visible || !assets_) {
return;
}
const int frame_num = slot.start_frame + slot.current_offset;
const std::string frame_file = slot.expression + "_" + pad4(frame_num) + ".png";
const std::string mouth_file = slot.expression + "-mouth_" + pad4(frame_num) + ".png";
std::string rel;
int w = 0;
int h = 0;
SDL_Texture* tex = nullptr;
auto vit = state_.variants.find(slot.char_id);
if (vit != state_.variants.end() && !vit->second.empty()) {
rel = "images/characters/" + slot.char_id + "/" + vit->second + "/" +
slot.expression + "/" + frame_file;
tex = assets_->load_texture(rel, &w, &h);
if (!tex) {
rel = "images/characters/" + slot.char_id + "/" + vit->second + "/" +
slot.expression + "/" + mouth_file;
tex = assets_->load_texture(rel, &w, &h);
}
}
if (!tex) {
rel = "images/characters/" + slot.char_id + "/" + slot.expression + "/" + frame_file;
tex = assets_->load_texture(rel, &w, &h);
}
if (!tex) {
rel = "images/characters/" + slot.char_id + "/" + slot.expression + "/" + mouth_file;
tex = assets_->load_texture(rel, &w, &h);
}
if (!tex) {
return;
}
const int draw_w = w * 4;
const int draw_h = h * 4;
SDL_Rect dst{
center_x - draw_w / 2 + static_cast<int>(slot.slide_x),
bottom_y - draw_h,
draw_w,
draw_h,
};
SDL_RenderCopy(renderer, tex, nullptr, &dst);
}
void NightMode::render(SDL_Renderer* renderer) {
if (!renderer) {
return;
}
int shake_x = camera_offset_x_;
int shake_y = camera_offset_y_;
if (quake_timer_ > 0.0f) {
const int amp = static_cast<int>(quake_amplitude_);
if (amp > 0) {
shake_x += (std::rand() % (amp * 2 + 1)) - amp;
shake_y += (std::rand() % (amp * 2 + 1)) - amp;
}
}
if (use_cake_bg_ && assets_) {
SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
SDL_RenderClear(renderer);
cake_compositor_.render(renderer, shake_x, shake_y);
} else if (bg_name_ == "black" || !assets_) {
SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
SDL_RenderClear(renderer);
} else if (bg_name_ == "room") {
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);

    // Fondo de la habitacion entre el header (y=80) y el cuadro de dialogo (y=548)
    if (!bg_path_.empty()) {
        int bg_w = 0, bg_h = 0;
        SDL_Texture* bg_tex = assets_->load_texture(bg_path_, &bg_w, &bg_h);
        if (bg_tex) {
            SDL_Rect dst{shake_x, 80 + shake_y, kLogicalW, 468};
            SDL_RenderCopy(renderer, bg_tex, nullptr, &dst);
        }
    }

    // Header superior escalado a 1280x80 (proporcion exacta de 960x60)
    int hdr_w = 0, hdr_h = 0;
    if (SDL_Texture* hdr_tex = assets_->load_texture("images/room/header.png", &hdr_w, &hdr_h)) {
        SDL_Rect hdst{0, 0, kLogicalW, 80};
        SDL_RenderCopy(renderer, hdr_tex, nullptr, &hdst);
    }

    // Capitulo / Dia a la izquierda
    const std::string chap_label = (state_.chapter <= 1 && current_script().find("day_1") != std::string::npos)
        ? "PROLOGUE"
        : ("DAY " + std::to_string(std::max(1, state_.chapter)));
    TextRenderer::draw_text(renderer, chap_label, 48, 22, 1, SDL_Color{215, 215, 220, 255});

    // Tarjetas de supervivientes presentes en el centro (iconos nativos 84x44)
    const char* kOrder[] = {"rin", "moko", "chio", "taki", "maru", "kina", "yui", "shimon", "akari", "clara", "kazu"};
    int slot_idx = 0;
    for (const char* cid : kOrder) {
        bool present = (std::string(cid) == "rin");
        auto sit = state_.survivors.find(cid);
        if (sit != state_.survivors.end()) present = sit->second;
        if (!present) continue;

        const int slot_x = 342 + slot_idx * 160;

        // Algunos personajes usan <id>_icon_0000.png y otros <id>_0000.png
        int iw = 0, ih = 0;
        const std::string icon_a = std::string("images/faces/") + cid + "/" + cid + "_icon_0000.png";
        const std::string icon_b = std::string("images/faces/") + cid + "/" + cid + "_0000.png";
        SDL_Texture* itex = nullptr;
        std::FILE* test_f = std::fopen(AssetManager::full_path(icon_a).c_str(), "rb");
        if (test_f) {
            std::fclose(test_f);
            itex = assets_->load_texture(icon_a, &iw, &ih);
        } else {
            itex = assets_->load_texture(icon_b, &iw, &ih);
        }
        if (itex) {
            SDL_Rect idst{slot_x + 36, 16, 84, 44};
            SDL_RenderCopy(renderer, itex, nullptr, &idst);
        }

        int hp = 30;
        auto hit = state_.health.find(cid);
        if (hit != state_.health.end()) hp = hit->second;

        TextRenderer::draw_text(renderer, "10", slot_x + 132, 20, 1, SDL_Color{225, 225, 180, 255});
        TextRenderer::draw_text(renderer, std::to_string(hp), slot_x + 132, 44, 1, SDL_Color{235, 150, 165, 255});

        ++slot_idx;
        if (slot_idx >= 4) break;
    }

    // Accesos rapidos a la derecha con indicador de boton DualShock 4
    TextRenderer::draw_text(renderer, "[O]" + assets_->ui_text("menu", "save", "SAVE"), 1072, 20, 1, SDL_Color{200, 200, 205, 255});
    TextRenderer::draw_text(renderer, "[L1]" + assets_->ui_text("menu", "load", "LOAD"), 1175, 20, 1, SDL_Color{200, 200, 205, 255});
    TextRenderer::draw_text(renderer, "[R1]" + assets_->ui_text("menu", "settings", "CFG"), 1072, 46, 1, SDL_Color{200, 200, 205, 255});
    TextRenderer::draw_text(renderer, "[OP]" + assets_->ui_text("menu", "exit", "EXIT"), 1175, 46, 1, SDL_Color{200, 200, 205, 255});

    // Linea divisoria entre la habitacion y el cuadro de dialogo
    SDL_SetRenderDrawColor(renderer, 140, 140, 150, 255);
    SDL_RenderDrawLine(renderer, 0, 548, kLogicalW, 548);
} else {
    SDL_SetRenderDrawColor(renderer, 12, 10, 18, 255);
    SDL_RenderClear(renderer);
    if (!bg_path_.empty()) {
        int bg_w = 0;
        int bg_h = 0;
        SDL_Texture* bg_tex = assets_->load_texture(bg_path_, &bg_w, &bg_h);
        if (bg_tex) {
            SDL_Rect dst{shake_x, shake_y, kLogicalW, kLogicalH};
            SDL_RenderCopy(renderer, bg_tex, nullptr, &dst);
        }
    }
}
const int char_bottom_y = (bg_name_ == "room") ? (548 + shake_y) : (kLogicalH + shake_y);
if (slots_[0].visible && slots_[1].visible) {
    draw_character_slot(renderer, slots_[0], kLogicalW / 3 + shake_x, char_bottom_y);
    draw_character_slot(renderer, slots_[1], (kLogicalW * 2) / 3 + shake_x, char_bottom_y);
} else if (slots_[0].visible) {
    draw_character_slot(renderer, slots_[0], kLogicalW / 2 + shake_x, char_bottom_y);
} else if (slots_[0].visible) {
draw_character_slot(renderer, slots_[0], kLogicalW / 2 + shake_x, kLogicalH + shake_y);
}
if (!cutin_path_.empty() && assets_) {
int cw = 0;
int ch = 0;
if (SDL_Texture* ctex = assets_->load_texture(cutin_path_, &cw, &ch)) {
const int draw_w = cw * 2;
const int draw_h = ch * 2;
SDL_Rect dst{(kLogicalW - draw_w) / 2, (kLogicalH - draw_h) / 2 - 60, draw_w, draw_h};
SDL_RenderCopy(renderer, ctex, nullptr, &dst);
}
}
if (bg_fade_alpha_ > 0.01f) {
SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
SDL_SetRenderDrawColor(renderer, 0, 0, 0,
static_cast<Uint8>(bg_fade_alpha_ * 255.0f));
SDL_Rect full{0, 0, kLogicalW, kLogicalH};
SDL_RenderFillRect(renderer, &full);
}
if (flash_alpha_ > 0.01f) {
SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
SDL_SetRenderDrawColor(renderer, 255, 255, 255,
static_cast<Uint8>(flash_alpha_ * 255.0f));
SDL_Rect full{0, 0, kLogicalW, kLogicalH};
SDL_RenderFillRect(renderer, &full);
}
if (mode_ == Mode::Dialogue) {
    const std::string visible_text = dlg_text_.substr(0, dlg_visible_chars_);
    const SpeakerEntry* sp = find_speaker(dlg_speaker_id_);
    SDL_Color sp_color{255, 255, 255, 255};
    if (sp) {
        sp_color = SDL_Color{sp->r, sp->g, sp->b, 255};
    }

    const bool is_closeup_cake = use_cake_bg_ &&
    (cake_compositor_.scene_id() == "desk-up" ||
     cake_compositor_.scene_id() == "shop-up" ||
     cake_compositor_.scene_id() == "shore-up");

if (dlg_speaker_id_ == "center") {
    TextRenderer::draw_text_shadow(
        renderer, visible_text, kLogicalW / 2, kLogicalH / 2 - 20, 2,
        sp_color, kLogicalW - 160, true);
} else if (is_closeup_cake) {
    // Plano cercano (desk-up, etc.): texto arriba a la izquierda sobre el fondo oscuro (como en PC)
    const int top_x = 40;
    const int top_y = 92;
    const int top_max_w = 540;

    if (high_readability_bg_) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 210);
        SDL_Rect top_bg{top_x - 16, top_y - 14, top_max_w + 32, 170};
        SDL_RenderFillRect(renderer, &top_bg);
    }

    TextRenderer::draw_text_shadow(
        renderer, visible_text, top_x, top_y, 2,
        SDL_Color{245, 245, 245, 255}, top_max_w, false);

    if (dlg_complete_) {
        SDL_SetRenderDrawColor(renderer, 220, 220, 220, 255);
        const int tri_x = top_x + 12;
        const int tri_y = top_y + 132;
        for (int row = 0; row < 8; ++row) {
            SDL_RenderDrawLine(renderer,
                               tri_x + row, tri_y + row,
                               tri_x + 15 - row, tri_y + row);
        }
    }
} else {
    const int box_y = 568;
    const Uint8 bg_alpha = high_readability_bg_ ? 245 : 185;

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, bg_alpha);
    SDL_Rect full_bottom{0, box_y - 20, kLogicalW, kLogicalH - (box_y - 20)};
    SDL_RenderFillRect(renderer, &full_bottom);

    const int name_x = 225;
    const int text_x = 340;
    const int text_max_w = kLogicalW - text_x - 160;

    if (sp && !sp->name.empty()) {
        TextRenderer::draw_text_shadow(
            renderer, sp->name, name_x, box_y, 2, sp_color);
    }

    TextRenderer::draw_text_shadow(
        renderer, visible_text, text_x, box_y, 2,
        SDL_Color{245, 245, 245, 255}, text_max_w, false);

    if (dlg_complete_) {
        SDL_SetRenderDrawColor(renderer, 220, 220, 220, 255);
        const int tri_x = 1135;
        const int tri_y = 656;
        for (int row = 0; row < 8; ++row) {
            SDL_RenderDrawLine(renderer,
                               tri_x + row, tri_y + row,
                               tri_x + 15 - row, tri_y + row);
        }
    }
}
    }
    if (mode_ == Mode::Choice && !choice_labels_.empty()) {
        const bool is_closeup_choice = use_cake_bg_ &&
            (cake_compositor_.scene_id() == "desk-up" ||
             cake_compositor_.scene_id() == "shop-up" ||
             cake_compositor_.scene_id() == "shore-up");

        if (is_closeup_choice) {
            const int cx = 315;
            const int cy = 415;
            const std::string opt_text = (choice_labels_.size() > 1)
                ? ("< " + choice_labels_.at(choice_cursor_) + " >")
                : choice_labels_.at(choice_cursor_);
            TextRenderer::draw_text_shadow(
                renderer, opt_text, cx, cy, 2,
                SDL_Color{245, 245, 250, 255}, 0, true);
        } else {
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            const int item_h = 44;
            const int total_h = static_cast<int>(choice_labels_.size()) * item_h + 24;
            const int start_y = (kLogicalH - total_h) / 2;
            for (std::size_t i = 0; i < choice_labels_.size(); ++i) {
                const bool selected = (static_cast<int>(i) == choice_cursor_);
                SDL_Rect item{kLogicalW / 2 - 260, start_y + static_cast<int>(i) * item_h, 520, 36};
                SDL_SetRenderDrawColor(renderer, selected ? 70 : 18, selected ? 40 : 18,
                                       selected ? 95 : 28, 230);
                SDL_RenderFillRect(renderer, &item);
                SDL_SetRenderDrawColor(renderer, selected ? 255 : 160,
                                       selected ? 220 : 160, selected ? 120 : 180, 255);
                SDL_RenderDrawRect(renderer, &item);
                TextRenderer::draw_text_shadow(
                    renderer, choice_labels_.at(i), item.x + item.w / 2, item.y + 10, 2,
                    SDL_Color{255, 255, 255, 255}, item.w - 24, true);
            }
        }
    }
}

}  // namespace saeko





