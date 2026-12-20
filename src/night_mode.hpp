#pragma once

// night_mode.hpp - Motor de novela visual y dialogos de SAEKO (PS4).

#include <SDL2/SDL.h>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "assets.hpp"
#include "csv_parser.hpp"
#include "day_mode.hpp"
#include "input.hpp"
#include "script_engine.hpp"

namespace saeko {

struct CharacterSlot {
    bool visible = false;
    std::string char_id;
    std::string expression;
    int start_frame = 0;
    int frame_count = 1;
    int fps = 2;
    float anim_timer = 0.0f;
    int current_offset = 0;
    float slide_x = 0.0f;
    float target_slide_x = 0.0f;
};

class NightMode {
public:
    enum class DrawerRequest : std::uint8_t {
        None = 0,
        SelectCharacter,       // 'select' -> elegir personaje con quien hablar
        PickItemAndCharacter,  // 'pick'   -> elegir objeto y personaje al cual darselo
        JudgeCharacter         // 'judge'  -> Saeko elige a quien comerse
    };

    NightMode() = default;

    bool init(AssetManager* assets,
              const std::string& language,
              const std::string& initial_script);

    bool load_script(const std::string& rel_path);

    void update(float dt, const InputManager& input);
    void render(SDL_Renderer* renderer);

    bool is_finished() const { return finished_; }
    DrawerRequest pending_drawer_request() const;
    bool pending_midnight_request() const { return pending_midnight_; }
    bool pending_endroll_request() const { return pending_endroll_; }
    std::string consume_endroll_request() { pending_endroll_ = false; std::string out = pending_endroll_variant_; pending_endroll_variant_.clear(); return out; }
    std::string consume_midnight_request() {
        pending_midnight_ = false;
        std::string out = pending_midnight_level_;
        pending_midnight_level_.clear();
        return out;
    }
    const GameState& state() const { return state_; }
    const std::string& current_script() const { return engine_.current_script_path(); }
    const std::string& current_skit() const { return engine_.current_skit(); }
    void restore_state(const GameState& saved_state) { state_ = saved_state; }

    void submit_drawer_select(const std::string& char_id);
    void submit_drawer_pick(const std::string& char_id, const std::string& item_id);
    void submit_drawer_judge(const std::string& char_id);

    void set_answer_speed(const std::string& speed);
    void set_dialogue_background(const std::string& bg);

private:
    void advance_until_blocking();
    void handle_scene_command(const ScriptCommand& cmd);
    void handle_goto(const ScriptStep& step);

    void set_character_slot(CharacterSlot& slot,
                            const std::string& char_id,
                            const std::string& expr);
    void load_counts_for_slot(CharacterSlot& slot);
    void draw_character_slot(SDL_Renderer* renderer,
                             const CharacterSlot& slot,
                             int center_x,
                             int bottom_y);

    std::string resolve_bg_path(const std::string& name) const;
    std::string resolve_cutin_path(const std::string& name) const;
    const SpeakerEntry* find_speaker(const std::string& id) const;
    std::string resolve_candidate_text(const std::string& id) const;

    AssetManager* assets_ = nullptr;
    GameState state_;
    ScriptEngine engine_;

    std::vector<SpeakerEntry> speakers_;
    std::unordered_map<std::string, std::string> candidates_;

    CakeCompositor cake_compositor_;
    bool use_cake_bg_ = false;
    std::string bg_name_ = "black";
    std::string bg_path_;
    float bg_fade_alpha_ = 0.0f;
    float bg_fade_target_ = 0.0f;
    float flash_alpha_ = 0.0f;
    float quake_timer_ = 0.0f;
    float quake_amplitude_ = 0.0f;
    int camera_offset_x_ = 0;
    int camera_offset_y_ = 0;

    CharacterSlot slots_[2];
    std::string cutin_path_;

    enum class Mode : std::uint8_t {
        Idle = 0,
        Dialogue,
        Choice,
        DrawerSelect,
        DrawerPick,
        DrawerJudge,
        Wait,
        Finished
    };
    Mode mode_ = Mode::Idle;
    bool finished_ = false;
    bool pending_midnight_ = false;
    bool pending_endroll_ = false;
    std::string pending_endroll_variant_;
    std::string pending_midnight_level_;

    std::string dlg_speaker_id_;
    std::string dlg_text_;
    std::size_t dlg_visible_chars_ = 0;
    float dlg_type_timer_ = 0.0f;
    bool dlg_complete_ = false;
    float chars_per_sec_ = 45.0f;
    bool high_readability_bg_ = false;

    std::vector<std::string> choice_ids_;
    std::vector<std::string> choice_labels_;
    int choice_cursor_ = 0;

    float wait_timer_ = 0.0f;
};

}  // namespace saeko



