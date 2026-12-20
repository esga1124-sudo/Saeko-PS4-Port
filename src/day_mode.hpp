#pragma once

// day_mode.hpp - Compositor por capas "cakes" (config.json + note.json) y
// gestion del cajon (fase de dia) de SAEKO (PS4).

#include <SDL2/SDL.h>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "assets.hpp"
#include "csv_parser.hpp"
#include "input.hpp"
#include "script_engine.hpp"

namespace saeko {

struct CakeLayerVariant {
    std::string id;
    int order = 0;
    int speed = 0;
    bool is_loop = false;
};

struct CakeLayerDef {
    std::string id;
    bool sub_timeline = false;
    std::vector<CakeLayerVariant> variants;
};

struct CakeActionDef {
    std::string id;
    std::vector<std::pair<std::string, std::string>> variants;
    std::vector<std::pair<std::string, std::string>> intro;
    bool reset_timeline = false;
    bool reset_sub_timeline = false;
};

struct CakeFrameOffset {
    int x = 0;
    int y = 0;
};

struct CakeNote {
    std::vector<std::string> frames;
    std::unordered_map<std::string, CakeFrameOffset> offsets;
};

struct CakeLayerState {
    std::string layer_id;
    std::string active_variant;
    std::string pending_variant;
    std::size_t frame_index = 0;
    float anim_timer = 0.0f;
    bool sub_timeline = false;
};

class CakeCompositor {
public:
    CakeCompositor() = default;

    bool load_scene(AssetManager* assets, const std::string& scene_id);
    bool apply_action(const std::string& action_spec);
    void reset();

    void update(float dt);
    void render(SDL_Renderer* renderer, int offset_x = 0, int offset_y = 0) const;

    bool is_loaded() const { return loaded_; }
    const std::string& scene_id() const { return scene_id_; }
    const std::vector<std::string>& action_ids() const { return action_ids_; }
    const std::string& last_action() const { return last_action_; }
    std::size_t active_layer_count() const;

private:
    const CakeLayerDef* find_layer_def(const std::string& layer_id) const;
    const CakeLayerVariant* find_variant_def(const std::string& layer_id,
                                             const std::string& variant_id) const;
    const CakeActionDef* find_action_def(const std::string& action_id) const;
    const CakeNote* get_or_load_note(const std::string& layer_id,
                                     const std::string& variant_id) const;
    CakeLayerState* find_layer_state(const std::string& layer_id);

    void apply_single_action(const std::string& action_id);
    void set_layer_variant(CakeLayerState& state,
                           const std::string& variant_id,
                           const std::string& pending_variant,
                           bool reset_frame);

    AssetManager* assets_ = nullptr;
    bool loaded_ = false;
    std::string scene_id_;
    std::string last_action_;
    int loop_scroll_ = 0;
    float pan_offset_x_ = 0.0f;

    std::vector<CakeLayerDef> layers_;
    std::vector<CakeActionDef> actions_;
    std::vector<std::string> action_ids_;
    std::vector<CakeLayerState> layer_states_;

    mutable std::unordered_map<std::string, CakeNote> note_cache_;
};

struct ItemBanterLine {
    std::string speaker_1;
    std::string statement_1;
    std::string speaker_2;
    std::string statement_2;
};

struct DrawerItem {
    std::string id;
    std::string name;
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
    bool has_shift_animation = false;
    bool is_present = false;
    int appeal = 0;
    std::string description;
    std::vector<ItemBanterLine> banter;
};

struct DrawerSurvivor {
    FaceEntry face;
    bool is_present = false;
    int appeal = 0;
    int health = 0;
};

struct DrawerSelectionResult {
    bool ready = false;
    std::string char_id;
    std::string item_id;
};

class DayMode {
public:
    enum class View : std::uint8_t {
        Cake = 0,
        Drawer
    };

    enum class DrawerTab : std::uint8_t {
        Items = 0,
        Survivors
    };

    enum class InteractionMode : std::uint8_t {
        FreeExplore = 0,
        SelectCharacter,
        PickItemAndCharacter,
        JudgeCharacter
    };

    DayMode() = default;

    bool init(AssetManager* assets, const std::string& language = "en");
    bool load_cake(const std::string& scene_id);
    bool apply_cake_action(const std::string& action_spec);
    void set_maru_variant(const std::string& variant) { maru_variant_ = variant; }

    void sync_with_game_state(const GameState& state);
    void begin_interaction(InteractionMode mode, const GameState& state);
    DrawerSelectionResult consume_selection_result();
    InteractionMode interaction_mode() const { return interaction_mode_; }

    void update(float dt, const InputManager& input);
    void render(SDL_Renderer* renderer);

    void set_view(View view) { view_ = view; }
    View view() const { return view_; }

    CakeCompositor& compositor() { return compositor_; }
    const CakeCompositor& compositor() const { return compositor_; }

private:
    bool load_items_table();
    bool load_initial_state();
    void load_speakers_and_faces();
    const SpeakerEntry* find_speaker(const std::string& id) const;
    std::vector<std::size_t> visible_item_indices() const;
    std::vector<std::size_t> visible_survivor_indices(bool exclude_rin = false) const;

    void update_cake_view(float dt, const InputManager& input);
    void update_drawer_view(float dt, const InputManager& input);

    void render_cake_view(SDL_Renderer* renderer) const;
    void render_drawer_view(SDL_Renderer* renderer) const;

    AssetManager* assets_ = nullptr;
    std::string language_ = "en";

    CakeCompositor compositor_;
    std::vector<std::string> available_cakes_;
    std::size_t cake_cursor_ = 0;
    std::size_t action_cursor_ = 0;

    View view_ = View::Cake;
    DrawerTab drawer_tab_ = DrawerTab::Items;
    InteractionMode interaction_mode_ = InteractionMode::FreeExplore;
    std::string picked_item_id_;
    DrawerSelectionResult pending_result_;

    std::size_t item_cursor_ = 0;
    std::size_t survivor_cursor_ = 0;
    std::size_t banter_cursor_ = 0;
    bool showing_banter_ = false;
    std::string status_banner_;
    float status_timer_ = 0.0f;

    std::vector<DrawerItem> items_;
    std::vector<DrawerSurvivor> survivors_;
    std::vector<SpeakerEntry> speakers_;
    std::string room_bg_path_;
    std::string room_header_path_;
    std::string maru_variant_;
};

}  // namespace saeko



