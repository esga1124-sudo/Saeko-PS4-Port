#pragma once

// script_engine.hpp - Interprete de guiones CSV y estado de partida de SAEKO (PS4).
//
// Especificacion cerrada en tools/FORMATS.md (secciones 5.1-5.6).
// Control de flujo independiente de la indentacion: usa bloques if/else/end por ID,
// skit, label y jump.

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "csv_parser.hpp"

namespace saeko {

struct GameState {
    std::string language = "en";
    std::unordered_map<std::string, int> flags;
    std::unordered_set<std::string> talked_to;
    std::unordered_set<std::string> known_characters;
    std::unordered_map<std::string, bool> survivors;
    std::unordered_map<std::string, int> health;
    std::unordered_set<std::string> inventory;
    std::unordered_set<std::string> objects;
    std::unordered_map<std::string, std::string> variants;
    std::unordered_set<std::string> achievements;
    std::unordered_set<std::string> first_time_seen;

    int chapter = 1;
    int saeko_size = 0;
    bool undead = false;

    void reset_defaults();
    bool is_survived(const std::string& id) const;
    bool has_flag(const std::string& name, int expected) const;
};

struct ScriptStep {
    enum class Kind : std::uint8_t {
        None = 0,
        Dialogue,              // <speaker> o 's'
        Choice,                // 'q' o 'allow'
        SelectCharacter,       // 'select' (hablar con un personaje en el cajon)
        PickItemAndCharacter,  // 'pick' (dar un objeto a un personaje en el cajon)
        JudgeCharacter,        // 'judge' (Saeko elige a quien comerse)
        Wait,                  // 'wait'
        GoTo,                  // 'goto'
        SceneCommand,          // show, hide, bg, flash, slide, cutin, play, dplay, fx, open, pose, etc.
        EndOfScript
    };

    Kind kind = Kind::None;
    const ScriptCommand* cmd = nullptr;

    // Para Dialogue:
    std::string speaker_id;
    std::string expression;
    std::string text;

    // Para Choice:
    std::vector<std::string> options;
    std::vector<std::string> expected;
    bool is_allow = false;

    // Para Wait:
    float wait_seconds = 0.0f;

    // Para GoTo:
    std::string goto_mode;
    std::string goto_name;
    std::string goto_variant;
};

class ScriptEngine {
public:
    ScriptEngine() = default;

    // Registra los IDs de hablantes validos (desde speakers.csv).
    void set_speakers(const std::vector<SpeakerEntry>& speakers);

    // Carga un guion relativo a /app0/assets/full_cmp/ (ej. "scripts/prod/en/day_1.csv").
    bool load_script(const std::string& rel_path, GameState& state);

    // Avanza un paso ejecutando internamente flujo/estado hasta emitir un evento
    // de escena, dialogo, eleccion, espera, goto o fin de script.
    ScriptStep step(GameState& state);

    // Tras una eleccion ('q' / 'allow' / 'select' / 'judge'), salta al 'label' correspondiente.
    bool select_choice(const std::string& choice_id);

    // Tras un 'pick' (personaje + objeto), salta a label,<skit>,<char>,<item> o fallbacks.
    bool select_pick_choice(const std::string& char_id, const std::string& item_id);

    const std::string& current_skit() const { return current_skit_; }
    const std::string& current_script_path() const { return script_path_; }
    std::size_t program_counter() const { return pc_; }
    std::size_t command_count() const { return commands_.size(); }

private:
    void build_indices();
    bool evaluate_if(const ScriptCommand& cmd, GameState& state) const;
    bool jump_to(const std::string& target);
    void apply_state_command(const ScriptCommand& cmd, GameState& state);

    std::string script_path_;
    std::vector<ScriptCommand> commands_;
    std::unordered_set<std::string> speaker_ids_;

    // Indices precalculados:
    std::vector<std::size_t> skit_positions_;
    std::unordered_map<std::string, std::size_t> skit_to_index_;
    std::unordered_map<std::size_t, std::size_t> if_else_or_end_;
    std::unordered_map<std::size_t, std::size_t> else_to_end_;

    std::size_t pc_ = 0;
    std::string current_skit_;
    std::size_t current_skit_index_ = 0;
};

}  // namespace saeko



